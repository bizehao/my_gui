#include "gui/Core/Control.h"

// IVector<T>::Append 的定义在 Collections.h 里；Composition 头只带了声明，
// 不显式包含会在调用处触发 C3779（auto 返回类型未定义）
#include <winrt/Windows.Foundation.Collections.h>

#include <winrt/Windows.Foundation.Numerics.h>
#include <format>
#include <algorithm>
#include <cmath>

using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;
using winrt::Windows::Foundation::Numerics::float2;
using winrt::Windows::Foundation::Numerics::float3;
using winrt::Windows::Foundation::Point;
using winrt::Windows::Foundation::Rect;
using winrt::Windows::Foundation::Size;
using winrt::Windows::UI::Color;

namespace gui
{
namespace
{
/// 在 [min, max] 内取值；min > max 时以 min 为准
float ClampSize(float value, double min, double max) noexcept
{
    const double lo = std::max(0.0, min);
    const double hi = std::max(lo, max);
    return static_cast<float>(std::clamp(static_cast<double>(value), lo, hi));
}
} // namespace

//====================================================================
// 生命周期
//====================================================================

Control::Control() = default;

Control::~Control()
{
    // 这里不走 Detach()，避免在析构期调用虚函数
    if (m_shapeVisual)
    {
        if (const Visual parent = m_shapeVisual.Parent())
        {
            parent.as<ContainerVisual>().Children().Remove(m_shapeVisual);
        }
        m_shapeVisual = nullptr;
    }
}

void Control::Attach(UiHost* host, winrt::Windows::UI::Composition::ContainerVisual visual)
{
	m_uiHost = host;
	m_parentVisual = visual;
    EnsureVisual();

    OnAttached();
    InvalidateMeasure();
    InvalidateRender();
}

void Control::Detach()
{
    // 先让子类/容器清理（Panel 会递归摘下自己的子元素）
    OnDetached();

    if (m_shapeVisual)
    {
        if (const Visual parent = m_shapeVisual.Parent())
        {
            parent.as<ContainerVisual>().Children().Remove(m_shapeVisual);
        }
        m_shapeVisual = nullptr;
    }

    // 清空所有与宿主相关的引用，避免脱离后仍持有悬空指针
    m_visual = nullptr;
    m_chromeShape = nullptr;
    m_chromeGeometry = nullptr;
    m_backgroundBrush = nullptr;
    m_borderBrush = nullptr;
    m_uiHost = nullptr;
    m_parentVisual = nullptr;
}

void Control::EnsureVisual()
{
    if (m_shapeVisual)
    {
        return;
    }

    auto compositor = m_parentVisual.Compositor();

    m_shapeVisual = compositor.CreateShapeVisual();
    m_shapeVisual.Offset(float3{ m_bounds.X, m_bounds.Y, 0.0f });
    m_shapeVisual.Size(float2{ m_bounds.Width, m_bounds.Height });
    m_shapeVisual.IsVisible(m_visibility == gui::Visibility::Visible);
    m_shapeVisual.Opacity(m_opacity);

    // 底色 + 边框共用一个圆角矩形几何：填充走 FillBrush，描边走 StrokeBrush
    m_chromeGeometry = compositor.CreateRoundedRectangleGeometry();
    m_chromeShape = compositor.CreateSpriteShape(m_chromeGeometry);
    m_backgroundBrush = compositor.CreateColorBrush(m_background);
    m_borderBrush = compositor.CreateColorBrush(m_borderColor);
    m_chromeShape.FillBrush(m_backgroundBrush);
    m_chromeShape.StrokeBrush(m_borderBrush);
    auto shapes = m_shapeVisual.Shapes();
    shapes.Append(m_chromeShape);

    // 当前没有父容器概念，顶层控件直接挂到宿主根视觉
	m_parentVisual.Children().InsertAtTop(m_shapeVisual);


    // 子视觉
	m_visual = compositor.CreateSpriteVisual();

    // 绑定 Size：父尺寸减去四边padding
    auto sizeExpr = compositor.CreateExpressionAnimation(std::format(
        L"parentVisual.Size - Vector2({}, {})",
        m_padding.Left + m_padding.Right,
        m_padding.Top + m_padding.Bottom
    ));
    sizeExpr.SetReferenceParameter(L"parentVisual", m_shapeVisual);
    m_visual.StartAnimation(L"Size", sizeExpr);

    // 绑定 Offset：左上角padding
    auto offsetExpr = compositor.CreateExpressionAnimation(std::format(
        L"Vector3({}, {}, 0.0f)", m_padding.Left, m_padding.Top
    ));
    m_visual.StartAnimation(L"Offset", offsetExpr);

	m_shapeVisual.Children().InsertAtTop(m_visual);


    SyncChrome();
}

void Control::SyncVisual()
{
    if (!m_shapeVisual)
    {
        return;
    }

    m_shapeVisual.Offset(float3{ m_bounds.X, m_bounds.Y, 0.0f });
    m_shapeVisual.Size(float2{ std::max(0.0f, m_bounds.Width), std::max(0.0f, m_bounds.Height) });
    m_shapeVisual.IsVisible(m_visibility == gui::Visibility::Visible);

    if (m_clipToBounds)
    {
        m_shapeVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(0.0f, 0.0f, std::max(0.0f, m_bounds.Width), std::max(0.0f, m_bounds.Height)));
    }
    else
    {
        m_shapeVisual.Clip(nullptr);
    }

    SyncChrome();
}

void Control::SyncChrome()
{
    if (!m_chromeGeometry || !m_chromeShape)
    {
        return;
    }

    const float w = std::max(0.0f, static_cast<float>(m_bounds.Width));
    const float h = std::max(0.0f, static_cast<float>(m_bounds.Height));

    // 合成层的描边是等宽的，四边不同厚度时取最大值
    const float t = std::max({ static_cast<float>(m_borderThickness.Top),
                               static_cast<float>(m_borderThickness.Left),
                               static_cast<float>(m_borderThickness.Bottom),
                               static_cast<float>(m_borderThickness.Right) });

    // 描边以几何边界为中心，所以几何内缩半个线宽，让外沿正好落在控件边界上，避免被裁掉
    const float inset = t * 0.5f;
    m_chromeGeometry.Offset(float2{ inset, inset });
    m_chromeGeometry.Size(float2{ std::max(0.0f, w - t), std::max(0.0f, h - t) });

    // 圆角不能超过短边一半，否则几何会退化成异常形状
    const float r = std::min(static_cast<float>(m_cornerRadius), std::min(w, h) * 0.5f);
    m_chromeGeometry.CornerRadius(float2{ std::max(0.0f, r), std::max(0.0f, r) });

    m_chromeShape.StrokeThickness(t);
    m_backgroundBrush.Color(m_background);
    m_borderBrush.Color(m_borderColor);
}

//====================================================================
// 尺寸约束
//====================================================================

void Control::PreferredWidth(double value)
{
    m_preferredWidth = value;
    InvalidateMeasure();
}

void Control::PreferredHeight(double value)
{
    m_preferredHeight = value;
    InvalidateMeasure();
}

void Control::MinWidth(double value)
{
    m_minWidth = value;
    InvalidateMeasure();
}

void Control::MinHeight(double value)
{
    m_minHeight = value;
    InvalidateMeasure();
}

void Control::MaxWidth(double value)
{
    m_maxWidth = value;
    InvalidateMeasure();
}

void Control::MaxHeight(double value)
{
    m_maxHeight = value;
    InvalidateMeasure();
}

//====================================================================
// 对齐与外边距
//====================================================================

void Control::HorizontalAlignment(gui::HorizontalAlignment value)
{
    m_horizontalAlignment = value;
    InvalidateMeasure();
}

void Control::VerticalAlignment(gui::VerticalAlignment value)
{
    m_verticalAlignment = value;
    InvalidateMeasure();
}

void Control::Margin(Thickness value)
{
    m_margin = value;
    InvalidateMeasure();
}

//====================================================================
// 视觉样式
//====================================================================

void Control::Visibility(gui::Visibility value)
{
    if (m_visibility == value)
    {
        return;
    }

    m_visibility = value;

    if (m_shapeVisual)
    {
        m_shapeVisual.IsVisible(value == gui::Visibility::Visible);
    }

    InvalidateMeasure();
    InvalidateRender();
}

void Control::Background(Color value)
{
    m_background = value;
    // 直接改画刷颜色：合成层属性，不需要重绘位图
    if (m_backgroundBrush)
    {
        m_backgroundBrush.Color(value);
    }
    InvalidateRender();
}

void Control::BorderColor(Color value)
{
    m_borderColor = value;
    if (m_borderBrush)
    {
        m_borderBrush.Color(value);
    }
    InvalidateRender();
}

void Control::BorderThickness(Thickness value)
{
    m_borderThickness = value;
    SyncChrome();
    InvalidateRender();
}

void Control::CornerRadius(float value)
{
    m_cornerRadius = std::max(0.0f, value);
    SyncChrome();
    InvalidateRender();
}

void Control::Opacity(float value)
{
    m_opacity = std::clamp(value, 0.0f, 1.0f);
    // 不透明度是合成层属性，直接改视觉，不用重绘位图
    if (m_shapeVisual)
    {
        m_shapeVisual.Opacity(m_opacity);
    }
    InvalidateRender();
}

void Control::ClipToBounds(bool value)
{
    if (m_clipToBounds == value)
    {
        return;
    }
    m_clipToBounds = value;
    SyncVisual();
    InvalidateRender();
}

void Control::IsEnabled(bool value)
{
    m_enabled = value;
    InvalidateRender();
}

void Control::IsHitTestVisible(bool value)
{
    m_hitTestVisible = value;
}

//====================================================================
// 标识与内边距
//====================================================================

void Control::Name(std::wstring value)
{
    m_name = std::move(value);
}

void Control::Padding(gui::Thickness value)
{
    m_padding = value;
    InvalidateMeasure();
}

//====================================================================
// 失效
//====================================================================

void Control::InvalidateLayout()
{
    MarkArrangeDirty(); // Arrange 变了意味着 Render 结果也可能变
    if (m_uiHost)
    {
        m_uiHost->RequestLayout();
    }
    InvalidateRender();
}

void Control::InvalidateRender()
{
    MarkRenderDirty();
    if (m_uiHost)
    {
        m_uiHost->RequestRender();
    }
}

void Control::InvalidateMeasure()
{
    MarkMeasureDirty();
    MarkArrangeDirty();  // Measure 变了意味着 Arrange 结果也可能变
    InvalidateLayout();  
}

//====================================================================
// Dirty 标记（冒泡到父容器）
//
// 传播规则：
//   * 子控件 MeasureDirty → 父容器也必须 MeasureDirty（因为父 MeasureOverride 依赖子 DesiredSize）
//   * 子控件 ArrangeDirty → 父容器也 ArrangeDirty（冒泡但不影响父的 Measure）
//   * 反向不成立：父容器脏了，子元素不自动脏
//
// 父容器的 MeasureDirty 只会在 RunFrame 里被消费一次；
// 子元素新置的 dirty 会在下一帧生效，天然避免循环。
//====================================================================

void Control::MarkMeasureDirty()
{
    if (m_measureDirty)
    {
        return;  // 已经脏了，父容器也应该已经被标记过，不再重复冒泡
    }
    m_measureDirty = true;
    if (m_parent)
    {
        m_parent->MarkMeasureDirty();
    }
}

void Control::MarkArrangeDirty()
{
    if (m_arrangeDirty)
    {
        return;
    }
    m_arrangeDirty = true;
    if (m_parent)
    {
        m_parent->MarkArrangeDirty();
    }
}

void Control::MarkRenderDirty()
{
    if (m_renderDirty)
    {
        return;  // 已脏，祖先也已被标记过，避免重复冒泡
    }
    m_renderDirty = true;
    // 必须向父容器冒泡：Control::Render 只在自身 dirty 时才调 RenderOverride，
    // 而 Panel::RenderOverride 正是靠递归子元素触达叶子。若不冒泡，祖先 Panel 保持
    // clean，子控件（如定时刷新的 Clock）的 RenderOverride 永远不会再执行。
    // 父脏不反向让子脏——子控件仍只在自身 dirty 时才真正重画 surface。
    if (m_parent)
    {
        m_parent->MarkRenderDirty();
    }
}

//====================================================================
// 测量与排列
//====================================================================

Size Control::MeasureOverride(Size availableSize)
{
    return availableSize;
}

Size Control::Measure(Size availableSize)
{
    // 剪枝：结果同时取决于 dirty 与本次可用空间。
    // 约束没变且不脏 → 直接用缓存；约束变了（Grid / Flex 的多趟测量）必须重跑
    // MeasureOverride —— 否则会拿按旧约束算出的 DesiredSize，auto 轨道 / flex-basis 全错。
    const bool sameConstraint = m_hasMeasured
        && m_lastMeasureAvailable.Width == availableSize.Width
        && m_lastMeasureAvailable.Height == availableSize.Height;
    if (!m_measureDirty && sameConstraint)
    {
        return m_desiredSize;
    }

    // 期望尺寸优先，其次使用父容器给的可用空间；两者都受 min/max 约束（约束指整个控件）
    const float constraintWidth = m_preferredWidth > 0.0
        ? ClampSize(static_cast<float>(m_preferredWidth), m_minWidth, m_maxWidth)
        : ClampSize(availableSize.Width, m_minWidth, m_maxWidth);
    const float constraintHeight = m_preferredHeight > 0.0
        ? ClampSize(static_cast<float>(m_preferredHeight), m_minHeight, m_maxHeight)
        : ClampSize(availableSize.Height, m_minHeight, m_maxHeight);

    // 内容区 = 约束去掉 padding；子类只负责内容尺寸，padding 由这里统一加回
    const float contentWidth = std::max(0.0f, constraintWidth - (m_padding.Left + m_padding.Right));
    const float contentHeight = std::max(0.0f, constraintHeight - (m_padding.Top + m_padding.Bottom));

    Size desired = MeasureOverride(Size{ contentWidth, contentHeight });

    // 加回 padding，得到整个控件的期望尺寸
    desired.Width += m_padding.Left + m_padding.Right;
    desired.Height += m_padding.Top + m_padding.Bottom;

    // 期望尺寸是硬约束，覆盖内容计算出来的值
    if (m_preferredWidth > 0.0)
    {
        desired.Width = ClampSize(static_cast<float>(m_preferredWidth), m_minWidth, m_maxWidth);
    }
    if (m_preferredHeight > 0.0)
    {
        desired.Height = ClampSize(static_cast<float>(m_preferredHeight), m_minHeight, m_maxHeight);
    }

    desired.Width = ClampSize(desired.Width, m_minWidth, m_maxWidth);
    desired.Height = ClampSize(desired.Height, m_minHeight, m_maxHeight);

    m_desiredSize = desired;
    m_lastMeasureAvailable = availableSize;
    m_hasMeasured = true;

    // 本控件 Measure 完成，清除自身 dirty
    ClearMeasureDirty();

    return desired;
}

void Control::Arrange(Rect finalRect, Point parentOrigin)
{
    // 剪枝：Arrange 自身不做 dirty 检查。
    // 父容器 Arrange 时所有子元素都必须重排（finalRect 可能变了）。
    // 剪枝责任在父容器的 ArrangeOverride：遍历子元素时，
    //   * 父 ArrangeDirty → 所有子元素都 Arrange（哪怕子元素自己不脏）
    //   * 父不 ArrangeDirty → 只有子元素自己 ArrangeDirty 的才 Arrange
    // 这里无条件执行，父容器会控制是否调用。

    // 即便相对父容器的位置尺寸都没变，父容器自身移动也会让本控件的根坐标变化。
    // m_rootOrigin 是命中测试用的绝对坐标，必须随之更新，且子元素（孙元素）也要
    // 继续重跑才能同步它们各自的根坐标——因此不能只看 finalRect == m_bounds。
    const Point newRootOrigin{ parentOrigin.X + finalRect.X, parentOrigin.Y + finalRect.Y };

    if (!m_arrangeDirty && finalRect == m_bounds && newRootOrigin == m_rootOrigin)
    {
        // 位置尺寸与根坐标都没变，跳过 ArrangeOverride 递归（但 SyncVisual 仍要跑，
        // 因为可能有视觉属性变化未同步到 Composition）
        SyncVisual();
        return;
    }

    m_rootOrigin = newRootOrigin;

    const double oldWidth = m_bounds.Width;
    const double oldHeight = m_bounds.Height;

    // 子元素在内容区里排列：内容区 = 槽位去掉 padding，
    // 原点是内容区左上角在根坐标系中的绝对坐标（与 m_visual 的 padding 内缩一致）
    const float contentWidth = std::max(0.0f, finalRect.Width - (m_padding.Left + m_padding.Right));
    const float contentHeight = std::max(0.0f, finalRect.Height - (m_padding.Top + m_padding.Bottom));
    const Point contentOrigin{ m_rootOrigin.X + m_padding.Left, m_rootOrigin.Y + m_padding.Top };

    // 让容器类（Panel）在自身尺寸确定后排列子元素
    auto ss = ArrangeOverride(Size{ contentWidth, contentHeight }, contentOrigin);
	m_bounds.X = finalRect.X;
	m_bounds.Y = finalRect.Y;
    //整个控件的实际尺寸 = 内容尺寸 + padding
    m_bounds.Width = ss.Width + m_padding.Left + m_padding.Right;
    m_bounds.Height = ss.Height + m_padding.Top + m_padding.Bottom;

    // 尺寸变了 → D2D 自绘内容（如 TextBlock 的 surface）需要按新尺寸重画
    if (oldWidth != m_bounds.Width || oldHeight != m_bounds.Height)
    {
        MarkRenderDirty();
    }

    SyncVisual();

    // 本控件 Arrange 完成，清除自身 dirty
    ClearArrangeDirty();
}

Rect Control::Bound() const
{
    Point origin = m_rootOrigin;
    // 已挂到窗口宿主时换算成屏幕坐标；无窗口（测试）时保留根坐标
    if (m_uiHost)
    {
        origin = m_uiHost->ClientToScreen(origin);
    }
    return Rect{ origin.X, origin.Y, m_bounds.Width, m_bounds.Height };
}

//====================================================================
// Render
//
// 剪枝策略：
//   * Render 不冒泡——父脏不等于子脏（每个控件独立追踪自己的 D2D surface）
//   * RenderOverride 一把梭：叶子控件画自己 + Panel 遍历子元素
//====================================================================

void Control::Render()
{
    if (m_renderDirty)
    {
        RenderOverride();     // 子类 override：叶子画自己 / Panel 遍历子元素
        ClearRenderDirty();
    }
}

Size Control::ArrangeOverride(Size finalSize, Point rootOrigin)
{
    (void)rootOrigin;
    return finalSize;
}

//====================================================================
// 命中测试与输入
//====================================================================

Control* Control::HitTest(Point pointInRoot)
{
    if (m_visibility != gui::Visibility::Visible || !m_hitTestVisible)
    {
        return nullptr;
    }

    const Point local{ pointInRoot.X - m_rootOrigin.X, pointInRoot.Y - m_rootOrigin.Y };
    const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
                        local.X <= m_bounds.Width && local.Y <= m_bounds.Height;
    return inside ? this : nullptr;
}

void Control::RaisePointer(PointerArgs& args, void (Control::*handler)(PointerArgs&))
{
    if (m_visibility != gui::Visibility::Visible || !m_enabled)
    {
        return;
    }

    PointerArgs local = args;
    local.Position = Point{ args.PositionInRoot.X - m_rootOrigin.X,
                           args.PositionInRoot.Y - m_rootOrigin.Y };
    (this->*handler)(local);
    args.Handled = local.Handled;
}

void Control::RaisePointerPressed(PointerArgs& args)
{
    RaisePointer(args, &Control::OnPointerPressed);
}

void Control::RaisePointerMoved(PointerArgs& args)
{
    RaisePointer(args, &Control::OnPointerMoved);
}

void Control::RaisePointerReleased(PointerArgs& args)
{
    RaisePointer(args, &Control::OnPointerReleased);
}
} // namespace gui
