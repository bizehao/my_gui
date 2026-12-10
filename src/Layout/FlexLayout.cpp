#include "gui/Layout/FlexLayout.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
    using namespace gui;

    YGFlexDirection ToYogaDirection(FlexDirection value)
    {
        switch (value)
        {
        case FlexDirection::Column:        return YGFlexDirectionColumn;
        case FlexDirection::RowReverse:    return YGFlexDirectionRowReverse;
        case FlexDirection::ColumnReverse: return YGFlexDirectionColumnReverse;
        case FlexDirection::Row:
        default:                           return YGFlexDirectionRow;
        }
    }

    YGWrap ToYogaWrap(FlexWrap value)
    {
        switch (value)
        {
        case FlexWrap::Wrap:        return YGWrapWrap;
        case FlexWrap::WrapReverse: return YGWrapWrapReverse;
        case FlexWrap::NoWrap:
        default:                    return YGWrapNoWrap;
        }
    }

    YGJustify ToYogaJustify(FlexJustify value)
    {
        switch (value)
        {
        case FlexJustify::End:          return YGJustifyFlexEnd;
        case FlexJustify::Center:       return YGJustifyCenter;
        case FlexJustify::SpaceBetween: return YGJustifySpaceBetween;
        case FlexJustify::SpaceAround:  return YGJustifySpaceAround;
        case FlexJustify::SpaceEvenly:  return YGJustifySpaceEvenly;
        case FlexJustify::Start:
        default:                        return YGJustifyFlexStart;
        }
    }

    YGAlign ToYogaAlign(FlexAlign value)
    {
        switch (value)
        {
        case FlexAlign::Start:        return YGAlignFlexStart;
        case FlexAlign::End:          return YGAlignFlexEnd;
        case FlexAlign::Center:       return YGAlignCenter;
        case FlexAlign::Stretch:      return YGAlignStretch;
        case FlexAlign::Baseline:     return YGAlignBaseline;
        case FlexAlign::SpaceBetween: return YGAlignSpaceBetween;
        case FlexAlign::SpaceAround:  return YGAlignSpaceAround;
        case FlexAlign::Auto:
        default:                      return YGAlignAuto;
        }
    }

    /// 子元素自身对齐方式 → FlexAlign；crossHorizontal 表示交叉轴是水平方向
    FlexAlign AlignFromChild(const Control &child, bool crossHorizontal)
    {
        if (crossHorizontal)
        {
            switch (child.HorizontalAlignment())
            {
            case HorizontalAlignment::Left:   return FlexAlign::Start;
            case HorizontalAlignment::Center: return FlexAlign::Center;
            case HorizontalAlignment::Right:  return FlexAlign::End;
            case HorizontalAlignment::Stretch:
            default:                          return FlexAlign::Stretch;
            }
        }

        switch (child.VerticalAlignment())
        {
        case VerticalAlignment::Top:    return FlexAlign::Start;
        case VerticalAlignment::Center: return FlexAlign::Center;
        case VerticalAlignment::Bottom: return FlexAlign::End;
        case VerticalAlignment::Stretch:
        default:                        return FlexAlign::Stretch;
        }
    }

    /// 传给 Yoga 作为 owner 尺寸：非有限值 / 负数 → 未定义（由内容决定）
    float ToOwnerSize(float value)
    {
        return (std::isfinite(value) && value > 0.0f) ? value : YGUndefined;
    }

    float NonNegative(float value)
    {
        return (std::isfinite(value) && value > 0.0f) ? value : 0.0f;
    }
} // namespace

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    FlexLayout::FlexLayout()
        : m_root(YGNodeNew())
    {
    }

    FlexLayout::~FlexLayout()
    {
        Reset();
    }

    void FlexLayout::Reset()
    {
        if (m_root)
        {
            YGNodeFreeRecursive(m_root);
            m_root = nullptr;
        }
        m_children.clear();
    }

    //====================================================================
    // 容器属性
    //====================================================================

    FlexDirection FlexLayout::Direction() const noexcept { return m_direction; }
    void FlexLayout::Direction(FlexDirection value)
    {
        if (m_direction == value) return;
        m_direction = value;
        InvalidateMeasure();
    }

    FlexWrap FlexLayout::Wrap() const noexcept { return m_wrap; }
    void FlexLayout::Wrap(FlexWrap value)
    {
        if (m_wrap == value) return;
        m_wrap = value;
        InvalidateMeasure();
    }

    FlexJustify FlexLayout::JustifyContent() const noexcept { return m_justify; }
    void FlexLayout::JustifyContent(FlexJustify value)
    {
        if (m_justify == value) return;
        m_justify = value;
        InvalidateMeasure();
    }

    FlexAlign FlexLayout::AlignItems() const noexcept { return m_alignItems; }
    void FlexLayout::AlignItems(FlexAlign value)
    {
        if (m_alignItems == value) return;
        m_alignItems = value;
        InvalidateMeasure();
    }

    FlexAlign FlexLayout::AlignContent() const noexcept { return m_alignContent; }
    void FlexLayout::AlignContent(FlexAlign value)
    {
        if (m_alignContent == value) return;
        m_alignContent = value;
        InvalidateMeasure();
    }

    float FlexLayout::RowGap() const noexcept { return m_rowGap; }
    void FlexLayout::RowGap(float value)
    {
        const float clamped = std::max(0.0f, value);
        if (m_rowGap == clamped) return;
        m_rowGap = clamped;
        InvalidateMeasure();
    }

    float FlexLayout::ColumnGap() const noexcept { return m_columnGap; }
    void FlexLayout::ColumnGap(float value)
    {
        const float clamped = std::max(0.0f, value);
        if (m_columnGap == clamped) return;
        m_columnGap = clamped;
        InvalidateMeasure();
    }

    //====================================================================
    // 子元素附加属性
    //====================================================================

    void FlexLayout::SetGrow(Control &child, float value)
    {
        const float clamped = std::max(0.0f, value);
        ChildProps &props = m_childProps[&child];
        if (props.grow == clamped) return;
        props.grow = clamped;
        InvalidateMeasure();
    }

    void FlexLayout::SetShrink(Control &child, float value)
    {
        const float clamped = std::max(0.0f, value);
        ChildProps &props = m_childProps[&child];
        if (props.shrink == clamped) return;
        props.shrink = clamped;
        InvalidateMeasure();
    }

    void FlexLayout::SetBasis(Control &child, float pixels)
    {
        const float clamped = std::max(0.0f, pixels);
        ChildProps &props = m_childProps[&child];
        if (props.basis == clamped) return;
        props.basis = clamped;
        InvalidateMeasure();
    }

    void FlexLayout::SetBasisAuto(Control &child)
    {
        ChildProps &props = m_childProps[&child];
        if (props.basis < 0.0f) return;
        props.basis = -1.0f;
        InvalidateMeasure();
    }

    void FlexLayout::SetAlignSelf(Control &child, FlexAlign value)
    {
        ChildProps &props = m_childProps[&child];
        if (props.alignSelf == value) return;
        props.alignSelf = value;
        InvalidateMeasure();
    }

    //====================================================================
    // 测量
    //====================================================================

    YGSize FlexLayout::MeasureChildCallback(YGNodeConstRef node,
                                            float width, YGMeasureMode widthMode,
                                            float height, YGMeasureMode heightMode)
    {
        auto *control = static_cast<Control *>(YGNodeGetContext(node));
        if (!control)
        {
            return YGSize{ 0.0f, 0.0f };
        }

        // Exactly / AtMost 用 Yoga 给的数值；Undefined 表示不限制（max-content 探测）
        const float availWidth = (widthMode == YGMeasureModeUndefined)
                                     ? static_cast<float>(PositiveInfinity) : width;
        const float availHeight = (heightMode == YGMeasureModeUndefined)
                                      ? static_cast<float>(PositiveInfinity) : height;

        // Yoga 已把 margin 计入测量约束与排列位置；而 Control::Measure 内部也会扣减
        // margin（DesiredSize 含 margin），这里补回以避免双重扣减。
        const Thickness margin = control->Margin();
        const float marginWidth = margin.Left + margin.Right;
        const float marginHeight = margin.Top + margin.Bottom;

        control->Measure(Size{ availWidth + marginWidth, availHeight + marginHeight });

        const Size desired = control->DesiredSize();
        const float desiredWidth = desired.Width - marginWidth;
        const float desiredHeight = desired.Height - marginHeight;
        const float measuredWidth = (std::isfinite(desiredWidth) && desiredWidth >= 0.0f)
                                        ? desiredWidth
                                        : NonNegative(width);
        const float measuredHeight = (std::isfinite(desiredHeight) && desiredHeight >= 0.0f)
                                         ? desiredHeight
                                         : NonNegative(height);
        return YGSize{ measuredWidth, measuredHeight };
    }

    void FlexLayout::ApplyContainerStyle()
    {
        YGNodeStyleSetFlexDirection(m_root, ToYogaDirection(m_direction));
        YGNodeStyleSetFlexWrap(m_root, ToYogaWrap(m_wrap));
        YGNodeStyleSetJustifyContent(m_root, ToYogaJustify(m_justify));
        YGNodeStyleSetAlignItems(m_root, ToYogaAlign(m_alignItems));
        YGNodeStyleSetAlignContent(m_root, ToYogaAlign(m_alignContent));
        YGNodeStyleSetGap(m_root, YGGutterRow, m_rowGap);
        YGNodeStyleSetGap(m_root, YGGutterColumn, m_columnGap);
    }

    void FlexLayout::SyncChildren(LayoutContext &context)
    {
        std::vector<Control *> visible;
        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (child && child->Visibility() != gui::Visibility::Collapsed)
            {
                visible.push_back(child.get());
            }
        }

        bool same = visible.size() == m_children.size();
        if (same)
        {
            for (size_t i = 0; i < visible.size(); ++i)
            {
                if (m_children[i].control != visible[i])
                {
                    same = false;
                    break;
                }
            }
        }
        if (same)
        {
            return;
        }

        // 子元素数量或顺序变化：重建 Yoga 子树
        YGNodeRemoveAllChildren(m_root);
        for (ChildNode &entry : m_children)
        {
            YGNodeFree(entry.node); // 已从根摘下，单独释放
        }
        m_children.clear();

        // 清理已不在子元素集合里的附加属性
        for (auto it = m_childProps.begin(); it != m_childProps.end();)
        {
            const bool alive = std::find(visible.begin(), visible.end(), it->first) != visible.end();
            it = alive ? std::next(it) : m_childProps.erase(it);
        }

        for (size_t i = 0; i < visible.size(); ++i)
        {
            YGNodeRef node = YGNodeNew();
            YGNodeSetContext(node, visible[i]);
            YGNodeSetMeasureFunc(node, &FlexLayout::MeasureChildCallback);
            YGNodeInsertChild(m_root, node, i);
            m_children.push_back(ChildNode{ visible[i], node });
        }
    }

    void FlexLayout::ApplyChildStyle(ChildNode &entry, bool arranging)
    {
        const Control &child = *entry.control;
        YGNodeRef node = entry.node;

        ChildProps props;
        if (const auto it = m_childProps.find(entry.control); it != m_childProps.end())
        {
            props = it->second;
        }

        // 交叉轴对齐优先级：显式 AlignSelf > 子元素自身的非默认对齐 > 容器 AlignItems。
        // 子元素的 HorizontalAlignment / VerticalAlignment 默认就是 Stretch，
        // 视为「未指定」，此时留给容器 AlignItems 决定。
        const bool crossHorizontal = (m_direction == FlexDirection::Column
                                      || m_direction == FlexDirection::ColumnReverse);
        FlexAlign alignSelf = props.alignSelf;
        if (alignSelf == FlexAlign::Auto)
        {
            const FlexAlign childAlign = AlignFromChild(child, crossHorizontal);
            if (childAlign != FlexAlign::Stretch)
            {
                alignSelf = childAlign;
            }
        }
        YGNodeStyleSetAlignSelf(node, ToYogaAlign(alignSelf));

        // 交叉轴拉伸由对齐方式决定，而不是看是否设置了 PreferredWidth/Height：
        //   * 测量阶段（arranging = false）始终写入期望尺寸，为内容包围盒提供内在尺寸；
        //   * 排列阶段（arranging = true）该轴对齐为 Stretch 时放开为 auto，
        //     交给 Yoga 拉伸到行交叉轴尺寸（NoWrap 单行即容器交叉轴尺寸）。
        const bool stretchCross = (alignSelf == FlexAlign::Stretch)
            || (alignSelf == FlexAlign::Auto && m_alignItems == FlexAlign::Stretch);
        const bool stretchWidth = arranging && stretchCross && crossHorizontal;
        const bool stretchHeight = arranging && stretchCross && !crossHorizontal;

        const double preferredWidth = child.PreferredWidth();
        const double preferredHeight = child.PreferredHeight();
        if (!stretchWidth && preferredWidth > 0.0 && std::isfinite(preferredWidth))
        {
            YGNodeStyleSetWidth(node, static_cast<float>(preferredWidth));
        }
        else
        {
            YGNodeStyleSetWidthAuto(node);
        }
        if (!stretchHeight && preferredHeight > 0.0 && std::isfinite(preferredHeight))
        {
            YGNodeStyleSetHeight(node, static_cast<float>(preferredHeight));
        }
        else
        {
            YGNodeStyleSetHeightAuto(node);
        }

        YGNodeStyleSetMinWidth(node, static_cast<float>(child.MinWidth()));
        YGNodeStyleSetMinHeight(node, static_cast<float>(child.MinHeight()));
        if (std::isfinite(child.MaxWidth()))
        {
            YGNodeStyleSetMaxWidth(node, static_cast<float>(child.MaxWidth()));
        }
        if (std::isfinite(child.MaxHeight()))
        {
            YGNodeStyleSetMaxHeight(node, static_cast<float>(child.MaxHeight()));
        }

        const Thickness margin = child.Margin();
        YGNodeStyleSetMargin(node, YGEdgeLeft, margin.Left);
        YGNodeStyleSetMargin(node, YGEdgeTop, margin.Top);
        YGNodeStyleSetMargin(node, YGEdgeRight, margin.Right);
        YGNodeStyleSetMargin(node, YGEdgeBottom, margin.Bottom);

        YGNodeStyleSetFlexGrow(node, props.grow);
        YGNodeStyleSetFlexShrink(node, props.shrink);
        if (props.basis >= 0.0f)
        {
            YGNodeStyleSetFlexBasis(node, props.basis);
        }
        else
        {
            YGNodeStyleSetFlexBasisAuto(node);
        }
    }

    Size FlexLayout::MeasureOverride(LayoutContext &context, Size availableSize)
    {
        SyncChildren(context);
        ApplyContainerStyle();

        for (ChildNode &entry : m_children)
        {
            ApplyChildStyle(entry, /*arranging=*/false);
            // 子控件内容可能在两次布局之间变化（文本、尺寸），而 Yoga 的测量缓存只看
            // 输入约束，这里显式标脏，保证 measure 回调会重新执行。
            YGNodeMarkDirty(entry.node);
        }

        // 期望尺寸取「子元素内容包围盒」而不是根节点尺寸：
        //   * 分布方式临时改成 flex-start —— center / space-between 会把子元素推远，
        //     直接读根节点尺寸或子元素坐标会把包围盒撑大；
        //   * 主轴传 available 作为上限（wrap / flex-shrink 才能生效），
        //     交叉轴不设上限（否则内容会被可用高度撑高，期望尺寸失真）。
        // 实际样式会在下一次 ApplyContainerStyle（排列阶段）恢复。
        YGNodeStyleSetWidthAuto(m_root);
        YGNodeStyleSetHeightAuto(m_root);
        YGNodeStyleSetJustifyContent(m_root, YGJustifyFlexStart);
        YGNodeStyleSetAlignContent(m_root, YGAlignFlexStart);

        const bool horizontal = (m_direction == FlexDirection::Row
                                 || m_direction == FlexDirection::RowReverse);
        const float ownerWidth = horizontal ? ToOwnerSize(availableSize.Width) : YGUndefined;
        const float ownerHeight = horizontal ? YGUndefined : ToOwnerSize(availableSize.Height);
        YGNodeCalculateLayout(m_root, ownerWidth, ownerHeight, YGDirectionLTR);

        float contentWidth = 0.0f;
        float contentHeight = 0.0f;
        for (ChildNode &entry : m_children)
        {
            const Thickness margin = entry.control->Margin();
            contentWidth = std::max(contentWidth,
                                    YGNodeLayoutGetLeft(entry.node)
                                        + YGNodeLayoutGetWidth(entry.node) + margin.Right);
            contentHeight = std::max(contentHeight,
                                     YGNodeLayoutGetTop(entry.node)
                                         + YGNodeLayoutGetHeight(entry.node) + margin.Bottom);
        }

        return Size{ NonNegative(contentWidth), NonNegative(contentHeight) };
    }

    //====================================================================
    // 排列
    //====================================================================

    Size FlexLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
    {
        SyncChildren(context);
        ApplyContainerStyle();

        const float width = NonNegative(finalSize.Width);
        const float height = NonNegative(finalSize.Height);

        // 排列阶段根节点锁定为最终槽位，Yoga 据此分配剩余空间 / 拉伸
        YGNodeStyleSetWidth(m_root, width);
        YGNodeStyleSetHeight(m_root, height);
        for (ChildNode &entry : m_children)
        {
            ApplyChildStyle(entry, /*arranging=*/true);
        }
        YGNodeCalculateLayout(m_root, width, height, YGDirectionLTR);

        for (ChildNode &entry : m_children)
        {
            const float x = YGNodeLayoutGetLeft(entry.node);
            const float y = YGNodeLayoutGetTop(entry.node);
            const float w = NonNegative(YGNodeLayoutGetWidth(entry.node));
            const float h = NonNegative(YGNodeLayoutGetHeight(entry.node));
            // Yoga 已完成 margin + 对齐与最终定位，这里直接写入边框盒
            entry.control->ArrangeBounds(Rect{ x, y, w, h });
        }

        return Size{ width, height };
    }

} // namespace gui
