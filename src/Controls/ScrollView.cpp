#include "gui/Controls/ScrollView.h"

// ShapeVisual.Shapes() 是 IVector，Append 需要集合头
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

using winrt::Windows::Foundation::Numerics::float2;
using winrt::Windows::UI::Color;
using winrt::Windows::UI::Composition::Compositor;
using winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry;

namespace gui
{
namespace
{
    constexpr float kBarThicknessRest = 2.0f;  ///< 静止时的细线宽度（WinUI3 为 2px）
    constexpr float kBarThicknessHover = 6.0f; ///< 悬停 / 拖动时的宽度
    constexpr float kBarMargin = 3.0f;         ///< 滚动条与视口边缘的距离
    constexpr float kBarHitWidth = 14.0f;      ///< 滚动条的可点击宽度（比视觉更宽，方便操作）
    constexpr float kMinThumb = 24.0f;         ///< 滑块最小长度
    constexpr float kWheelStep = 48.0f;        ///< 一格滚轮滚动的像素

    /// 应用滚动条图元的几何；animate 时把粗细 / 位置 / 圆角做 120ms 的缓出过渡
    void ApplyBarGeometry(const Compositor &compositor,
                          const CompositionRoundedRectangleGeometry &geometry,
                          float2 fromSize, float2 toSize,
                          float2 fromOffset, float2 toOffset,
                          float fromRadius, float toRadius,
                          bool animate)
    {
        if (!animate)
        {
            // 直接落位前先停掉可能还在跑的过渡动画，避免旧动画覆盖新值
            geometry.StopAnimation(L"Size");
            geometry.StopAnimation(L"Offset");
            geometry.StopAnimation(L"CornerRadius");
            geometry.Size(toSize);
            geometry.Offset(toOffset);
            geometry.CornerRadius(float2{ toRadius, toRadius });
            return;
        }

        // Fluent 的 FastOutSlowIn 近似曲线
        const auto easing = compositor.CreateCubicBezierEasingFunction(
            float2{ 0.1f, 0.9f }, float2{ 0.2f, 1.0f });
        const auto duration = std::chrono::milliseconds(120);

        auto sizeAnimation = compositor.CreateVector2KeyFrameAnimation();
        sizeAnimation.InsertKeyFrame(0.0f, fromSize);
        sizeAnimation.InsertKeyFrame(1.0f, toSize, easing);
        sizeAnimation.Duration(duration);
        geometry.StartAnimation(L"Size", sizeAnimation);

        auto offsetAnimation = compositor.CreateVector2KeyFrameAnimation();
        offsetAnimation.InsertKeyFrame(0.0f, fromOffset);
        offsetAnimation.InsertKeyFrame(1.0f, toOffset, easing);
        offsetAnimation.Duration(duration);
        geometry.StartAnimation(L"Offset", offsetAnimation);

        auto radiusAnimation = compositor.CreateVector2KeyFrameAnimation();
        radiusAnimation.InsertKeyFrame(0.0f, float2{ fromRadius, fromRadius });
        radiusAnimation.InsertKeyFrame(1.0f, float2{ toRadius, toRadius }, easing);
        radiusAnimation.Duration(duration);
        geometry.StartAnimation(L"CornerRadius", radiusAnimation);
    }
} // namespace

ScrollView::ScrollView()
{
    // 内容超出视口的部分必须裁掉
    ControlStyle style;
    style.normal.ClipToBounds(true);
    Style(std::move(style));
}

ScrollView::~ScrollView()
{
    CancelBarHideTimer();
    StopScrollAnimation();
    DetachContentVisual();
}

//====================================================================
// 内容
//====================================================================

void ScrollView::Content(std::shared_ptr<Control> content)
{
    if (m_content == content)
    {
        return;
    }

    DetachContentVisual();
    m_content = std::move(content);
    AttachContentVisual();

    StopScrollAnimation();
    m_scroll = Point{};
    m_scrollTarget = Point{};
    InvalidateMeasure();
}

Control *ScrollView::Content() const noexcept
{
    return m_content.get();
}

void ScrollView::AttachContentVisual()
{
    if (!m_content || !IsAttached())
    {
        return;
    }
    // 与 Panel 一致：先建立父指针（dirty 冒泡），再把子视觉挂到本控件的视觉下
    m_content->m_parent = this;
    m_content->Attach(m_uiHost, m_visual);
}

void ScrollView::DetachContentVisual()
{
    if (!m_content)
    {
        return;
    }
    m_content->m_parent = nullptr;
    if (m_content->IsAttached())
    {
        m_content->Detach();
    }
}

//====================================================================
// 滚动方向 / 滚动条
//====================================================================

void ScrollView::HorizontalScrollMode(ScrollMode value)
{
    if (m_hMode == value)
    {
        return;
    }
    m_hMode = value;
    // 可滚动轴改成了无限约束测量，必须重跑布局
    InvalidateMeasure();
}

void ScrollView::VerticalScrollMode(ScrollMode value)
{
    if (m_vMode == value)
    {
        return;
    }
    m_vMode = value;
    InvalidateMeasure();
}

void ScrollView::HorizontalScrollBarVisibility(ScrollBarVisibility value)
{
    if (m_hBarVisibility == value)
    {
        return;
    }
    m_hBarVisibility = value;
    // Disabled 会影响可滚动性 → 重新夹紧并刷新滚动条
    InvalidateLayout();
    if (value == ScrollBarVisibility::Visible)
    {
        ShowBars();
    }
    else
    {
        ScheduleBarHide(600);
    }
}

void ScrollView::VerticalScrollBarVisibility(ScrollBarVisibility value)
{
    if (m_vBarVisibility == value)
    {
        return;
    }
    m_vBarVisibility = value;
    InvalidateLayout();
    if (value == ScrollBarVisibility::Visible)
    {
        ShowBars();
    }
    else
    {
        ScheduleBarHide(600);
    }
}

//====================================================================
// 指标
//====================================================================

bool ScrollView::CanScrollX() const noexcept
{
    return m_hMode != ScrollMode::Disabled && m_hBarVisibility != ScrollBarVisibility::Disabled;
}

bool ScrollView::CanScrollY() const noexcept
{
    return m_vMode != ScrollMode::Disabled && m_vBarVisibility != ScrollBarVisibility::Disabled;
}

float ScrollView::MaxScrollX() const noexcept
{
    return CanScrollX() ? std::max(0.0f, m_extent.Width - m_viewport.Width) : 0.0f;
}

float ScrollView::MaxScrollY() const noexcept
{
    return CanScrollY() ? std::max(0.0f, m_extent.Height - m_viewport.Height) : 0.0f;
}

double ScrollView::ScrollableWidth() const noexcept
{
    return MaxScrollX();
}

double ScrollView::ScrollableHeight() const noexcept
{
    return MaxScrollY();
}

void ScrollView::ClampOffsets()
{
    // 视口还没确定（首次布局前）时不夹紧，保留调用方设置的值，等 Arrange 再处理
    if (m_viewport.Width > 0.0f)
    {
        const float maxX = MaxScrollX();
        m_scroll.X = std::clamp(m_scroll.X, 0.0f, maxX);
        m_scrollTarget.X = std::clamp(m_scrollTarget.X, 0.0f, maxX);
    }
    if (m_viewport.Height > 0.0f)
    {
        const float maxY = MaxScrollY();
        m_scroll.Y = std::clamp(m_scroll.Y, 0.0f, maxY);
        m_scrollTarget.Y = std::clamp(m_scrollTarget.Y, 0.0f, maxY);
    }
}

//====================================================================
// 滚动操作与缓动
//====================================================================

void ScrollView::ScrollTo(double horizontalOffset, double verticalOffset)
{
    StopScrollAnimation();
    m_scroll = Point{ static_cast<float>(horizontalOffset), static_cast<float>(verticalOffset) };
    ClampOffsets();
    m_scrollTarget = m_scroll;
    ApplyScroll();
    // 程序化滚动同样短暂显示滚动条
    ShowBars();
    ScheduleBarHide(1000);
}

void ScrollView::ScrollToHorizontalOffset(double value)
{
    ScrollTo(value, m_scroll.Y);
}

void ScrollView::ScrollToVerticalOffset(double value)
{
    ScrollTo(m_scroll.X, value);
}

void ScrollView::ScrollBy(double horizontalDelta, double verticalDelta)
{
    ScrollTo(m_scroll.X + horizontalDelta, m_scroll.Y + verticalDelta);
}

winrt::event_token ScrollView::ViewChanged(winrt::delegate<double, double> e)
{
    return m_viewChanged.add(std::move(e));
}

void ScrollView::ViewChanged(winrt::event_token token)
{
    m_viewChanged.remove(token);
}

void ScrollView::RaiseViewChanged()
{
    m_viewChanged(m_scroll.X, m_scroll.Y);
}

void ScrollView::ApplyScroll()
{
    // 偏移变了 → 内容视觉位置、命中坐标、滚动条都要跟着更新
    InvalidateLayout();
    RaiseViewChanged();
}

void ScrollView::StartScrollAnimation()
{
    if (m_scrollTimer)
    {
        return;
    }

    if (!m_uiHost)
    {
        m_scroll = m_scrollTarget;
        ApplyScroll();
        return;
    }

    std::weak_ptr<ScrollView> weak =
        std::static_pointer_cast<ScrollView>(weak_from_this().lock());
    m_scrollTimer = m_uiHost->RegisterTimer(15, [weak]
    {
        if (auto self = weak.lock())
        {
            self->TickScroll();
        }
    });

    if (!m_scrollTimer)
    {
        m_scroll = m_scrollTarget;
        ApplyScroll();
    }
}

void ScrollView::StopScrollAnimation()
{
    if (m_scrollTimer && m_uiHost)
    {
        m_uiHost->UnregisterTimer(m_scrollTimer);
    }
    m_scrollTimer = 0;
}

void ScrollView::TickScroll()
{
    const float diffX = m_scrollTarget.X - m_scroll.X;
    const float diffY = m_scrollTarget.Y - m_scroll.Y;

    if (std::abs(diffX) < 0.4f && std::abs(diffY) < 0.4f)
    {
        m_scroll = m_scrollTarget;
        StopScrollAnimation();
        ApplyScroll();
        // 滚动结束：若指针不在滚动条上，稍后自动淡出
        ScheduleBarHide(1000);
        return;
    }

    // 指数缓动：15ms 一帧，约 150ms 收敛
    m_scroll.X += diffX * 0.32f;
    m_scroll.Y += diffY * 0.32f;
    ApplyScroll();
}

//====================================================================
// Measure / Arrange
//====================================================================

Size ScrollView::MeasureOverride(Size availableSize)
{
    if (!m_content)
    {
        m_extent = Size{};
        return availableSize;
    }

    // 可滚动轴用无限约束，让内容按自然尺寸展开；不可滚动轴沿用视口约束
    const float inf = std::numeric_limits<float>::infinity();
    const Size constraint{
        m_hMode == ScrollMode::Disabled ? availableSize.Width : inf,
        m_vMode == ScrollMode::Disabled ? availableSize.Height : inf };

    m_extent = m_content->Measure(constraint);

    // 视口有限时撑满视口；被外层滚动容器测量（无限）时退回内容尺寸，避免无限膨胀
    const float width = std::isfinite(availableSize.Width) ? availableSize.Width : m_extent.Width;
    const float height = std::isfinite(availableSize.Height) ? availableSize.Height : m_extent.Height;
    return Size{ width, height };
}

Size ScrollView::ArrangeOverride(Size finalSize, Point rootOrigin)
{
    m_viewport = finalSize;
    ClampOffsets();

    if (m_content)
    {
        // 不可滚动轴至少撑满视口，避免内容缩在左上角
        const float contentWidth = m_hMode == ScrollMode::Disabled
            ? std::max(finalSize.Width, m_extent.Width)
            : m_extent.Width;
        const float contentHeight = m_vMode == ScrollMode::Disabled
            ? std::max(finalSize.Height, m_extent.Height)
            : m_extent.Height;

        // 负偏移把内容整体上移 / 左移；裁剪由 ClipToBounds 负责
        m_content->Arrange(Rect{ -m_scroll.X, -m_scroll.Y, contentWidth, contentHeight }, rootOrigin);
    }

    UpdateBars();
    return finalSize;
}

Control *ScrollView::HitTest(Point pointInRoot)
{
    if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
    {
        return nullptr;
    }

    const Point local{ pointInRoot.X - m_rootOrigin.X, pointInRoot.Y - m_rootOrigin.Y };
    const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
        local.X <= static_cast<float>(m_bounds.Width) &&
        local.Y <= static_cast<float>(m_bounds.Height);
    if (!inside)
    {
        return nullptr;
    }

    // 滚动条区域优先由自身接收：否则按下事件会被下面的内容子控件抢走
    if (VerticalBarMetrics().visible &&
        local.X >= static_cast<float>(m_bounds.Width) - kBarHitWidth)
    {
        return this;
    }
    if (HorizontalBarMetrics().visible &&
        local.Y >= static_cast<float>(m_bounds.Height) - kBarHitWidth)
    {
        return this;
    }

    // 单内容子元素参与命中（滚动后坐标系已按负偏移排布）
    if (m_content)
    {
        if (Control *hit = m_content->HitTest(pointInRoot))
        {
            return hit;
        }
    }

    return Control::HitTest(pointInRoot);
}

//====================================================================
// 指针输入
//====================================================================

void ScrollView::OnPointerPressed(PointerArgs &args)
{
    const Point p = args.Position;

    const BarMetrics v = VerticalBarMetrics();
    if (v.visible && p.X >= m_viewport.Width - kBarHitWidth)
    {
        ShowBars();
        StopScrollAnimation();
        if (p.Y >= v.thumbStart && p.Y <= v.thumbStart + v.thumbLength)
        {
            m_drag = DragTarget::VerticalThumb;
            m_dragStartScroll = m_scroll.Y;
            m_dragStartPos = p.Y;
            m_dragTrackTravel = std::max(1.0f, v.trackLength - v.thumbLength);
            m_dragMaxScroll = MaxScrollY();
        }
        else
        {
            // 点轨道翻一页
            m_scrollTarget.Y += (p.Y < v.thumbStart ? -1.0f : 1.0f) * m_viewport.Height;
            ClampOffsets();
            StartScrollAnimation();
        }
        UpdateBars();
        args.Handled = true;
        return;
    }

    const BarMetrics h = HorizontalBarMetrics();
    if (h.visible && p.Y >= m_viewport.Height - kBarHitWidth)
    {
        ShowBars();
        StopScrollAnimation();
        if (p.X >= h.thumbStart && p.X <= h.thumbStart + h.thumbLength)
        {
            m_drag = DragTarget::HorizontalThumb;
            m_dragStartScroll = m_scroll.X;
            m_dragStartPos = p.X;
            m_dragTrackTravel = std::max(1.0f, h.trackLength - h.thumbLength);
            m_dragMaxScroll = MaxScrollX();
        }
        else
        {
            m_scrollTarget.X += (p.X < h.thumbStart ? -1.0f : 1.0f) * m_viewport.Width;
            ClampOffsets();
            StartScrollAnimation();
        }
        UpdateBars();
        args.Handled = true;
    }
}

void ScrollView::OnPointerMoved(PointerArgs &args)
{
    Control::OnPointerMoved(args);

    // 悬停在滚动条命中带内时切到“变粗变深”的悬停态；
    // 指针移到内容上时宿主会再给旧悬停目标补发一次 move，这里即可复位
    if (m_drag == DragTarget::None)
    {
        UpdateBarHover(args.Position);
    }

    if (m_drag == DragTarget::VerticalThumb)
    {
        const float delta = args.Position.Y - m_dragStartPos;
        const float maxScroll = MaxScrollY();
        m_scroll.Y = std::clamp(
            m_dragStartScroll + delta / m_dragTrackTravel * m_dragMaxScroll, 0.0f, maxScroll);
        m_scrollTarget.Y = m_scroll.Y;
        InvalidateLayout();
        RaiseViewChanged();
        args.Handled = true;
        return;
    }

    if (m_drag == DragTarget::HorizontalThumb)
    {
        const float delta = args.Position.X - m_dragStartPos;
        const float maxScroll = MaxScrollX();
        m_scroll.X = std::clamp(
            m_dragStartScroll + delta / m_dragTrackTravel * m_dragMaxScroll, 0.0f, maxScroll);
        m_scrollTarget.X = m_scroll.X;
        InvalidateLayout();
        RaiseViewChanged();
        args.Handled = true;
    }
}

void ScrollView::OnPointerReleased(PointerArgs &args)
{
    m_drag = DragTarget::None;
    // 按松手位置重算悬停：拖到窗口外松手时这里会复位悬停，滚动条随后变细并淡出
    UpdateBarHover(args.Position);
    UpdateBars();
    ScheduleBarHide(1000);
}

void ScrollView::UpdateBarHover(const Point &position)
{
    // 必须先限定在视口内：拖动捕获时窗口外的 move 坐标会很大（正方向），
    // 只判断下界会把“窗口右侧外”也误判成悬停在滚动条上
    const bool insideViewport =
        position.X >= 0.0f && position.X <= m_viewport.Width &&
        position.Y >= 0.0f && position.Y <= m_viewport.Height;

    const bool hovered = insideViewport &&
        ((VerticalBarMetrics().visible &&
          position.X >= m_viewport.Width - kBarHitWidth) ||
         (HorizontalBarMetrics().visible &&
          position.Y >= m_viewport.Height - kBarHitWidth));

    if (hovered == m_barHovered)
    {
        return;
    }

    m_barHovered = hovered;
    if (hovered)
    {
        ShowBars();
    }
    else
    {
        ScheduleBarHide(600);
    }
    UpdateBars();
}

void ScrollView::OnPointerWheel(PointerWheelArgs &args)
{
    const float notches = -static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA);
    if (notches == 0.0f)
    {
        return;
    }

    // 只有横向能滚时，滚轮直接控制横向；否则走竖向
    if (CanScrollX() && !CanScrollY())
    {
        m_scrollTarget.X += notches * kWheelStep;
    }
    else if (CanScrollY())
    {
        m_scrollTarget.Y += notches * kWheelStep;
    }
    else
    {
        return;
    }

    ClampOffsets();
    ShowBars();
    StartScrollAnimation();
    args.Handled = true;
}

//====================================================================
// 滚动条
//====================================================================

bool ScrollView::IsBarVisible(bool vertical) const noexcept
{
    const ScrollBarVisibility visibility = vertical ? m_vBarVisibility : m_hBarVisibility;
    if (vertical ? !CanScrollY() : !CanScrollX())
    {
        return false;
    }

    const float extent = vertical ? m_extent.Height : m_extent.Width;
    const float viewport = vertical ? m_viewport.Height : m_viewport.Width;
    if (viewport <= 0.0f)
    {
        return false;
    }

    switch (visibility)
    {
    case ScrollBarVisibility::Visible:
        return true;
    case ScrollBarVisibility::Auto:
        return extent > viewport;
    case ScrollBarVisibility::Hidden:
    case ScrollBarVisibility::Disabled:
    default:
        return false;
    }
}

ScrollView::BarMetrics ScrollView::VerticalBarMetrics() const
{
    BarMetrics metrics;
    if (!IsBarVisible(true))
    {
        return metrics;
    }

    metrics.visible = true;
    metrics.trackStart = kBarMargin;
    metrics.trackLength = std::max(0.0f, m_viewport.Height - kBarMargin * 2.0f);

    // 横向滚动条可见时，给右下角让出空间
    if (IsBarVisible(false))
    {
        metrics.trackLength =
            std::max(0.0f, metrics.trackLength - (kBarThicknessHover + kBarMargin));
    }

    const float ratio = m_extent.Height > 0.0f ? m_viewport.Height / m_extent.Height : 1.0f;
    metrics.thumbLength = std::clamp(metrics.trackLength * ratio,
                                     std::min(kMinThumb, metrics.trackLength),
                                     metrics.trackLength);

    const float maxScroll = MaxScrollY();
    const float t = maxScroll > 0.0f ? m_scroll.Y / maxScroll : 0.0f;
    metrics.thumbStart =
        metrics.trackStart + (metrics.trackLength - metrics.thumbLength) * t;
    return metrics;
}

ScrollView::BarMetrics ScrollView::HorizontalBarMetrics() const
{
    BarMetrics metrics;
    if (!IsBarVisible(false))
    {
        return metrics;
    }

    metrics.visible = true;
    metrics.trackStart = kBarMargin;
    metrics.trackLength = std::max(0.0f, m_viewport.Width - kBarMargin * 2.0f);

    if (IsBarVisible(true))
    {
        metrics.trackLength =
            std::max(0.0f, metrics.trackLength - (kBarThicknessHover + kBarMargin));
    }

    const float ratio = m_extent.Width > 0.0f ? m_viewport.Width / m_extent.Width : 1.0f;
    metrics.thumbLength = std::clamp(metrics.trackLength * ratio,
                                     std::min(kMinThumb, metrics.trackLength),
                                     metrics.trackLength);

    const float maxScroll = MaxScrollX();
    const float t = maxScroll > 0.0f ? m_scroll.X / maxScroll : 0.0f;
    metrics.thumbStart =
        metrics.trackStart + (metrics.trackLength - metrics.thumbLength) * t;
    return metrics;
}

void ScrollView::EnsureBarVisuals()
{
    if (m_vBarVisual || !m_shapeVisual)
    {
        return;
    }

    auto compositor = m_shapeVisual.Compositor();
    // WinUI3 亮色主题：半透明黑滑块，静止细线、悬停变粗变深
    const Color thumbColor{ 0x73, 0x00, 0x00, 0x00 };

    m_vBarVisual = compositor.CreateShapeVisual();
    m_vBarGeometry = compositor.CreateRoundedRectangleGeometry();
    m_vBarBrush = compositor.CreateColorBrush(thumbColor);
    {
        auto shape = compositor.CreateSpriteShape(m_vBarGeometry);
        shape.FillBrush(m_vBarBrush);
        m_vBarVisual.Shapes().Append(shape);
    }

    m_hBarVisual = compositor.CreateShapeVisual();
    m_hBarGeometry = compositor.CreateRoundedRectangleGeometry();
    m_hBarBrush = compositor.CreateColorBrush(thumbColor);
    {
        auto shape = compositor.CreateSpriteShape(m_hBarGeometry);
        shape.FillBrush(m_hBarBrush);
        m_hBarVisual.Shapes().Append(shape);
    }

    // 滚动条必须盖在内容之上：内容是 m_visual 的子视觉，这里插入到 m_shapeVisual 顶层
    m_shapeVisual.Children().InsertAtTop(m_vBarVisual);
    m_shapeVisual.Children().InsertAtTop(m_hBarVisual);

    // WinUI3 默认不显示滚动条：滚动 / 悬停时才淡入；显式 Visible 模式常驻
    m_vBarVisual.Opacity(
        (m_barsVisible || m_vBarVisibility == ScrollBarVisibility::Visible) ? 1.0f : 0.0f);
    m_hBarVisual.Opacity(
        (m_barsVisible || m_hBarVisibility == ScrollBarVisibility::Visible) ? 1.0f : 0.0f);
}

float ScrollView::BarThickness() const noexcept
{
    // WinUI3：静止时是一条细线，悬停 / 拖动时变粗
    return (m_barHovered || m_drag != DragTarget::None) ? kBarThicknessHover
                                                        : kBarThicknessRest;
}

void ScrollView::UpdateBars()
{
    if (!m_vBarVisual)
    {
        return;
    }

    const float2 size{ m_viewport.Width, m_viewport.Height };
    m_vBarVisual.Size(size);
    m_hBarVisual.Size(size);

    const float thickness = BarThickness();
    const Color color = (m_drag != DragTarget::None)
        ? Color{ 0xB3, 0x00, 0x00, 0x00 }
        : (m_barHovered ? Color{ 0x8C, 0x00, 0x00, 0x00 }
                        : Color{ 0x73, 0x00, 0x00, 0x00 });
    if (m_vBarBrush)
    {
        m_vBarBrush.Color(color);
    }
    if (m_hBarBrush)
    {
        m_hBarBrush.Color(color);
    }

    // 粗细变化时做过渡动画：从上一状态的实际粗细出发
    const float fromThickness =
        m_appliedBarThickness > 0.0f ? m_appliedBarThickness : thickness;
    const bool animate = std::abs(fromThickness - thickness) > 0.01f;
    m_appliedBarThickness = thickness;
    const Compositor compositor = m_shapeVisual.Compositor();

    const BarMetrics v = VerticalBarMetrics();
    m_vBarVisual.IsVisible(v.visible);
    if (v.visible)
    {
        const float toX = m_viewport.Width - kBarMargin - thickness;
        const float fromX = m_viewport.Width - kBarMargin - fromThickness;
        ApplyBarGeometry(compositor, m_vBarGeometry,
                         float2{ fromThickness, v.thumbLength },
                         float2{ thickness, v.thumbLength },
                         float2{ fromX, v.thumbStart },
                         float2{ toX, v.thumbStart },
                         fromThickness * 0.5f, thickness * 0.5f,
                         animate);
    }

    const BarMetrics h = HorizontalBarMetrics();
    m_hBarVisual.IsVisible(h.visible);
    if (h.visible)
    {
        const float toY = m_viewport.Height - kBarMargin - thickness;
        const float fromY = m_viewport.Height - kBarMargin - fromThickness;
        ApplyBarGeometry(compositor, m_hBarGeometry,
                         float2{ h.thumbLength, fromThickness },
                         float2{ h.thumbLength, thickness },
                         float2{ h.thumbStart, fromY },
                         float2{ h.thumbStart, toY },
                         fromThickness * 0.5f, thickness * 0.5f,
                         animate);
    }
}

//====================================================================
// 挂载
//====================================================================

void ScrollView::ShowBars()
{
    CancelBarHideTimer();
    SetBarsVisible(true);
}

void ScrollView::ScheduleBarHide(uint32_t delayMs)
{
    if (!m_uiHost || !m_barsVisible)
    {
        return;
    }
    CancelBarHideTimer();

    std::weak_ptr<ScrollView> weak =
        std::static_pointer_cast<ScrollView>(weak_from_this().lock());
    m_barHideTimer = m_uiHost->RegisterTimer(delayMs, [weak]
    {
        if (auto self = weak.lock())
        {
            self->OnBarHideTimer();
        }
    });
}

void ScrollView::CancelBarHideTimer()
{
    if (m_barHideTimer && m_uiHost)
    {
        m_uiHost->UnregisterTimer(m_barHideTimer);
    }
    m_barHideTimer = 0;
}

void ScrollView::OnBarHideTimer()
{
    // RegisterTimer 是周期定时器：这是单次用途，先把自己注销
    if (m_barHideTimer && m_uiHost)
    {
        m_uiHost->UnregisterTimer(m_barHideTimer);
    }
    m_barHideTimer = 0;

    // 还有悬停 / 拖动 / 滚动动画时不隐藏，等下一次活动结束再排
    if (m_barHovered || m_drag != DragTarget::None || m_scrollTimer)
    {
        return;
    }
    SetBarsVisible(false);
}

void ScrollView::SetBarsVisible(bool visible)
{
    m_barsVisible = visible;
    if (!m_vBarVisual)
    {
        return;
    }

    const float target = visible ? 1.0f : 0.0f;
    const Compositor compositor = m_shapeVisual.Compositor();
    auto fade = [&compositor, visible](const auto &visual, bool alwaysVisible)
    {
        if (!visual)
        {
            return;
        }
        const float to = (visible || alwaysVisible) ? 1.0f : 0.0f;
        const float from = visual.Opacity();
        visual.Opacity(to); // 更新基础值，供下次过渡起点使用
        if (std::abs(from - to) < 0.01f)
        {
            return;
        }
        auto animation = compositor.CreateScalarKeyFrameAnimation();
        animation.InsertKeyFrame(0.0f, from);
        animation.InsertKeyFrame(1.0f, to);
        animation.Duration(std::chrono::milliseconds(visible ? 150 : 250));
        visual.StartAnimation(L"Opacity", animation);
    };

    fade(m_vBarVisual, m_vBarVisibility == ScrollBarVisibility::Visible);
    fade(m_hBarVisual, m_hBarVisibility == ScrollBarVisibility::Visible);
}

void ScrollView::RenderOverride()
{
    if (m_content)
    {
        m_content->Render();
    }
}

void ScrollView::VisitChildren(const std::function<void(Control &)> &visitor)
{
    if (m_content)
    {
        visitor(*m_content);
    }
}

void ScrollView::OnAttached()
{
    AttachContentVisual();
    EnsureBarVisuals();
    UpdateBars();
}

void ScrollView::OnDetached()
{
    CancelBarHideTimer();
    StopScrollAnimation();
    m_drag = DragTarget::None;
    m_barHovered = false;
    m_barsVisible = false;
    m_appliedBarThickness = 0.0f;

    // 滚动条图元随 m_shapeVisual 一起销毁，这里清引用以便换宿主后重建
    m_vBarVisual = nullptr;
    m_hBarVisual = nullptr;
    m_vBarGeometry = nullptr;
    m_hBarGeometry = nullptr;
    m_vBarBrush = nullptr;
    m_hBarBrush = nullptr;

    DetachContentVisual();
}

} // namespace gui
