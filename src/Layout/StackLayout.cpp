#include "gui/Layout/StackLayout.h"

#include <algorithm>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    StackLayout::StackLayout()
    {
        // 默认主轴方向同步到基类的 IndexBasedLayoutOrientation
        IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation::Vertical);
    }

    StackLayout::~StackLayout() = default;

    //====================================================================
    // 属性
    //====================================================================

    gui::Orientation StackLayout::Orientation() const noexcept
    {
        return m_orientation;
    }

    void StackLayout::Orientation(gui::Orientation value)
    {
        if (m_orientation == value)
        {
            return;
        }
        m_orientation = value;
        IndexBasedLayoutOrientation(value == gui::Orientation::Horizontal
                                        ? gui::IndexBasedLayoutOrientation::Horizontal
                                        : gui::IndexBasedLayoutOrientation::Vertical);
        InvalidateMeasure();
    }

    float StackLayout::Spacing() const noexcept
    {
        return m_spacing;
    }

    void StackLayout::Spacing(float value)
    {
        const float clamped = (value < 0.0f) ? 0.0f : value;
        if (m_spacing == clamped)
        {
            return;
        }
        m_spacing = clamped;
        InvalidateMeasure();
    }

    //====================================================================
    // 测量
    //
    // 主轴：累加每个可见子元素的（期望尺寸 + margin），子元素之间加 spacing；
    // 交叉轴：取所有可见子元素（期望尺寸 + margin）的最大值。
    //====================================================================

    Size StackLayout::MeasureOverride(LayoutContext &context, Size availableSize)
    {
        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);

        const float availSizeMain = horizontal ? availableSize.Width : availableSize.Height;
        const float availSizeCross = horizontal ? availableSize.Height : availableSize.Width;

        float mainUsed = 0.0f; // 主轴已用（含之前子元素的 margin 与 spacing）
        float crossMax = 0.0f; // 交叉轴最大（含 margin）
        int visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            // 子元素之间的间距（第一个前面不加）：计入本元素之前的已用主轴空间
            if (visibleCount > 0)
            {
                mainUsed += m_spacing;
            }

            const Thickness margin = child->Margin();
            const float marginMain = horizontal ? (margin.Left + margin.Right) : (margin.Top + margin.Bottom);
            const float marginCross = horizontal ? (margin.Top + margin.Bottom) : (margin.Left + margin.Right);

            // 剩余主轴空间（扣已用与本元素 margin），交叉轴空间（扣本元素 margin）
            const float availMain = std::max(0.0f, availSizeMain - mainUsed - marginMain);
            const float availCross = std::max(0.0f, availSizeCross - marginCross);

            const Size childAvail = horizontal ? Size{ availMain, availCross } : Size{ availCross, availMain };
            child->Measure(childAvail);

            const Size desired = child->DesiredSize();
            const float childMain = (horizontal ? desired.Width : desired.Height) + marginMain;
            const float childCross = (horizontal ? desired.Height : desired.Width) + marginCross;

            mainUsed += childMain;
            crossMax = std::max(crossMax, childCross);
            ++visibleCount;
        }

        return horizontal ? Size{ mainUsed, crossMax } : Size{ crossMax, mainUsed };
    }

    //====================================================================
    // 排列
    //
    // 排列范围取"所有可见子元素的包围盒"，而不是父容器给的 finalSize：
    // 否则交叉轴上的 Stretch 会把子元素撑到整个容器大小。
    // 主轴：从起点开始依次放置，每个子元素占（实际尺寸 + margin），之间加 spacing；
    // 交叉轴：按子元素的对齐方式（Stretch 填满内容区，其余按 desired 定位）+ margin 放置。
    //====================================================================

    Size StackLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
    {
        (void)finalSize;

        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);
        const Point origin = context.LayoutOrigin();

        // 第一遍：按 DesiredSize 累加出内容整体的主轴长度与交叉轴最大值
        float contentMain = 0.0f;
        float contentCross = 0.0f;
        int visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            if (visibleCount > 0)
            {
                contentMain += m_spacing;
            }

            const Thickness margin = child->Margin();
            const Size desired = child->DesiredSize();
            const float marginMain = horizontal ? (margin.Left + margin.Right) : (margin.Top + margin.Bottom);
            const float marginCross = horizontal ? (margin.Top + margin.Bottom) : (margin.Left + margin.Right);

            contentMain += (horizontal ? desired.Width : desired.Height) + marginMain;
            contentCross = std::max(contentCross, (horizontal ? desired.Height : desired.Width) + marginCross);
            ++visibleCount;
        }

        // 排列范围 = 内容包围盒
        const float finalMain = contentMain;
        const float finalCross = contentCross;

        float mainPos = 0.0f; // 当前主轴位置（相对容器内容区左上角）
        visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            // 子元素之间的间距（第一个前面不加）：本元素之前推进的主轴位置
            if (visibleCount > 0)
            {
                mainPos += m_spacing;
            }

            const Thickness margin = child->Margin();
            const Size desired = child->DesiredSize();

            float x = 0.0f;
            float y = 0.0f;
            float width = 0.0f;
            float height = 0.0f;

            if (horizontal)
            {
                // 主轴 = 水平，交叉轴 = 垂直
                const float crossSlot = std::max(0.0f, finalCross - margin.Top - margin.Bottom);

                x = mainPos + margin.Left;
                width = desired.Width;

                y = margin.Top;
                height = desired.Height;
                switch (child->VerticalAlignment())
                {
                case gui::VerticalAlignment::Stretch:
                    height = crossSlot;
                    break;
                case gui::VerticalAlignment::Center:
                    y = margin.Top + (crossSlot - desired.Height) * 0.5f;
                    break;
                case gui::VerticalAlignment::Bottom:
                    y = margin.Top + (crossSlot - desired.Height);
                    break;
                case gui::VerticalAlignment::Top:
                default:
                    break;
                }

                // 不超出剩余主轴空间与交叉轴槽
                width = std::min(width, std::max(0.0f, finalMain - mainPos - margin.Left - margin.Right));
                height = std::min(height, crossSlot);
            }
            else
            {
                // 主轴 = 垂直，交叉轴 = 水平
                const float crossSlot = std::max(0.0f, finalCross - margin.Left - margin.Right);

                y = mainPos + margin.Top;
                height = desired.Height;

                x = margin.Left;
                width = desired.Width;
                switch (child->HorizontalAlignment())
                {
                case gui::HorizontalAlignment::Stretch:
                    width = crossSlot;
                    break;
                case gui::HorizontalAlignment::Center:
                    x = margin.Left + (crossSlot - desired.Width) * 0.5f;
                    break;
                case gui::HorizontalAlignment::Right:
                    x = margin.Left + (crossSlot - desired.Width);
                    break;
                case gui::HorizontalAlignment::Left:
                default:
                    break;
                }

                height = std::min(height, std::max(0.0f, finalMain - mainPos - margin.Top - margin.Bottom));
                width = std::min(width, crossSlot);
            }

            child->Arrange(Rect{ x, y, width, height }, origin);

            // 推进主轴位置：本元素占（margin + 实际尺寸 + margin）
            mainPos += horizontal ? (margin.Left + width + margin.Right)
                                  : (margin.Top + height + margin.Bottom);
            ++visibleCount;
        }

        // 返回内容包围盒，而不是父容器给的 finalSize
        return horizontal ? Size{ contentMain, contentCross } : Size{ contentCross, contentMain };
    }

} // namespace gui
