#include "gui/Controls/ScrollView.h"

#include "gui/Theme/Fluent.h"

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
	RegisterControl(ScrollView)
	namespace
	{
		/// 滚动条圆角：常态细条用半径 1，悬停 / 拖动（6px）用半径 4（见 Fluent.h）
		float BarCornerRadius(float thickness) noexcept
		{
			return thickness > fluent::ScrollBarThumbThickness
				? fluent::ScrollBarThumbCornerRadius
				: fluent::ScrollBarThumbCornerRadiusThin;
		}

		/// 应用滚动条图元的几何；animate 时把粗细 / 位置 / 圆角做 120ms 的缓出过渡
		void ApplyBarGeometry(const Compositor& compositor,
			const CompositionRoundedRectangleGeometry& geometry,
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
		SyncLayoutStyle();
	}

	ScrollView::~ScrollView()
	{
		CancelBarHideTimer();
		StopScrollAnimation();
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

		if (m_content)
		{
			UnlinkChild(*m_content);
		}

		m_content = std::move(content);
		if (m_content)
		{
			LinkChild(*m_content);
		}

		StopScrollAnimation();
		m_scroll = Point{};
		m_scrollTarget = Point{};
		InvalidateLayout();
	}

	bool ScrollView::TryAddChild(std::shared_ptr<Control> child)
	{
		if (!child || m_content) return false;
		Content(std::move(child));
		return true;
	}

	std::shared_ptr<Control> ScrollView::Content() const noexcept
	{
		return m_content;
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
		SyncLayoutStyle();
		InvalidateLayout();
	}

	void ScrollView::VerticalScrollMode(ScrollMode value)
	{
		if (m_vMode == value)
		{
			return;
		}
		m_vMode = value;
		SyncLayoutStyle();
		InvalidateLayout();
	}

	void ScrollView::HorizontalScrollBarVisibility(ScrollBarVisibility value)
	{
		if (m_hBarVisibility == value)
		{
			return;
		}
		m_hBarVisibility = value;
		SyncLayoutStyle();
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
		SyncLayoutStyle();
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
		// 偏移只做视觉平移（不触发 Yoga 重排），命中坐标由 PointToRoot 自动换算
		if (m_content)
		{
			m_content->Scroll(Point{ -m_scroll.X, -m_scroll.Y });
		}
		UpdateBars();
		RaiseViewChanged();
	}

	void ScrollView::StartScrollAnimation()
	{
		if (m_scrollTimer)
		{
			return;
		}

		std::weak_ptr<ScrollView> weak =
			std::static_pointer_cast<ScrollView>(weak_from_this().lock());
		const bool started = m_scrollTimer.Start(15, [weak]
			{
				if (auto self = weak.lock())
				{
					self->TickScroll();
				}
			});

		if (!started)
		{
			// 没有可用定时器（无 DispatcherQueue）：直接落到目标位置，避免卡在半路
			m_scroll = m_scrollTarget;
			ApplyScroll();
		}
	}

	void ScrollView::StopScrollAnimation()
	{
		m_scrollTimer.Stop();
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
	// 布局
	//====================================================================

	void ScrollView::SyncLayoutStyle()
	{
		const YGNodeRef node = YogaNode();
		const bool horizontal = CanScrollX();
		const bool vertical = CanScrollY();

		YGNodeStyleSetOverflow(node, horizontal || vertical ? YGOverflowScroll : YGOverflowHidden);
		YGNodeStyleSetFlexDirection(node, horizontal && !vertical ? YGFlexDirectionRow : YGFlexDirectionColumn);
		YGNodeStyleSetAlignItems(node, horizontal && vertical ? YGAlignFlexStart : YGAlignStretch);
	}

	void ScrollView::OnLayoutApplied()
	{
		m_viewport = ContentSize();
		m_extent = m_content ? m_content->LayoutSlotSize() : Size{};

		ClampOffsets();

		// 滚动偏移只做视觉平移，Yoga 布局结果保持不动（RN 的 getContentOriginOffset）
		if (m_content)
		{
			m_content->Scroll(Point{ -m_scroll.X, -m_scroll.Y });
		}
		UpdateBars();
	}

	Control* ScrollView::HitTest(Point pointInRoot)
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsHitTestVisible())
		{
			return nullptr;
		}

		const Point local = PointFromRoot(pointInRoot);
		const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
			local.X <= static_cast<float>(m_bounds.Width) &&
			local.Y <= static_cast<float>(m_bounds.Height);
		if (!inside)
		{
			return nullptr;
		}

		// 滚动条区域优先由自身接收：否则按下事件会被下面的内容子控件抢走
		if (VerticalBarMetrics().visible &&
			local.X >= static_cast<float>(m_bounds.Width) - fluent::ScrollBarHitWidth)
		{
			return this;
		}
		if (HorizontalBarMetrics().visible &&
			local.Y >= static_cast<float>(m_bounds.Height) - fluent::ScrollBarHitWidth)
		{
			return this;
		}

		// 单内容子元素参与命中（滚动后坐标系已按负偏移排布）
		if (m_content)
		{
			if (Control* hit = m_content->HitTest(pointInRoot))
			{
				return hit;
			}
		}

		return Control::HitTest(pointInRoot);
	}

	//====================================================================
	// 指针输入
	//====================================================================

	void ScrollView::OnPointerPressed(PointerArgs& args)
	{
		const Point p = args.Position;

		const BarMetrics v = VerticalBarMetrics();
		if (v.visible && p.X >= m_viewport.Width - fluent::ScrollBarHitWidth)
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
		if (h.visible && p.Y >= m_viewport.Height - fluent::ScrollBarHitWidth)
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

	void ScrollView::OnPointerMoved(PointerArgs& args)
	{
		Control::OnPointerMoved(args);

		// 框内移动时按位置重算滚动条 hover；离开本控件由 OnPointerExited 复位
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
			// 拖拽只做视觉平移，必须立即落地：走布局会在下一次 WM_PAINT 才生效，
			// 且每次拖动都触发整树重排，表现为内容跟不上指针的“不流畅”
			ApplyScroll();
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
			ApplyScroll();
			args.Handled = true;
		}
	}

	void ScrollView::OnPointerExited()
	{
		Control::OnPointerExited();

		// 指针离开本控件（例如移到内容子控件上）：滚动条 hover 复位并开始淡出
		if (m_drag == DragTarget::None && m_barHovered)
		{
			m_barHovered = false;
			ScheduleBarHide(600);
			UpdateBars();
		}
	}

	void ScrollView::OnPointerReleased(PointerArgs& args)
	{
		m_drag = DragTarget::None;
		// 按松手位置重算悬停：拖到窗口外松手时这里会复位悬停，滚动条随后变细并淡出
		UpdateBarHover(args.Position);
		UpdateBars();
		ScheduleBarHide(1000);
	}

	void ScrollView::UpdateBarHover(const Point& position)
	{
		// 必须先限定在视口内：拖动捕获时窗口外的 move 坐标会很大（正方向），
		// 只判断下界会把“窗口右侧外”也误判成悬停在滚动条上
		const bool insideViewport =
			position.X >= 0.0f && position.X <= m_viewport.Width &&
			position.Y >= 0.0f && position.Y <= m_viewport.Height;

		const bool hovered = insideViewport &&
			((VerticalBarMetrics().visible &&
				position.X >= m_viewport.Width - fluent::ScrollBarHitWidth) ||
				(HorizontalBarMetrics().visible &&
					position.Y >= m_viewport.Height - fluent::ScrollBarHitWidth));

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

	void ScrollView::OnPointerWheel(PointerWheelArgs& args)
	{
		const float notches = -static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA);
		if (notches == 0.0f)
		{
			return;
		}

		// 只有横向能滚时，滚轮直接控制横向；否则走竖向
		if (CanScrollX() && !CanScrollY())
		{
			m_scrollTarget.X += notches * fluent::ScrollViewWheelStep;
		}
		else if (CanScrollY())
		{
			m_scrollTarget.Y += notches * fluent::ScrollViewWheelStep;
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
		metrics.trackStart = fluent::ScrollBarEdgeMargin;
		metrics.trackLength = std::max(0.0f, m_viewport.Height - fluent::ScrollBarEdgeMargin * 2.0f);

		// 横向滚动条可见时，给右下角让出空间
		if (IsBarVisible(false))
		{
			metrics.trackLength =
				std::max(0.0f, metrics.trackLength -
					(fluent::ScrollBarThumbThicknessPointerOver + fluent::ScrollBarEdgeMargin));
		}

		const float ratio = m_extent.Height > 0.0f ? m_viewport.Height / m_extent.Height : 1.0f;
		metrics.thumbLength = std::clamp(metrics.trackLength * ratio,
			std::min(fluent::ScrollBarMinThumbLength, metrics.trackLength),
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
		metrics.trackStart = fluent::ScrollBarEdgeMargin;
		metrics.trackLength = std::max(0.0f, m_viewport.Width - fluent::ScrollBarEdgeMargin * 2.0f);

		if (IsBarVisible(true))
		{
			metrics.trackLength =
				std::max(0.0f, metrics.trackLength -
					(fluent::ScrollBarThumbThicknessPointerOver + fluent::ScrollBarEdgeMargin));
		}

		const float ratio = m_extent.Width > 0.0f ? m_viewport.Width / m_extent.Width : 1.0f;
		metrics.thumbLength = std::clamp(metrics.trackLength * ratio,
			std::min(fluent::ScrollBarMinThumbLength, metrics.trackLength),
			metrics.trackLength);

		const float maxScroll = MaxScrollX();
		const float t = maxScroll > 0.0f ? m_scroll.X / maxScroll : 0.0f;
		metrics.thumbStart =
			metrics.trackStart + (metrics.trackLength - metrics.thumbLength) * t;
		return metrics;
	}

	void ScrollView::EnsureBarVisuals()
	{
		if (m_vBarVisual || !m_elementVisual)
		{
			return;
		}

		auto compositor = m_elementVisual.Compositor();
		// WinUI 3 亮色主题：ControlStrongFillColorDefault 的中性滑块，静止细线、悬停变粗
		const Color thumbColor = fluent::ScrollBarThumbFill;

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

		// 滚动条必须盖在内容之上：内容是 m_contentVisual 的子视觉，这里插入到 m_elementVisual 顶层
		m_elementVisual.Children().InsertAtTop(m_vBarVisual);
		m_elementVisual.Children().InsertAtTop(m_hBarVisual);

		// WinUI3 默认不显示滚动条：滚动 / 悬停时才淡入；显式 Visible 模式常驻
		m_vBarVisual.Opacity(
			(m_barsVisible || m_vBarVisibility == ScrollBarVisibility::Visible) ? 1.0f : 0.0f);
		m_hBarVisual.Opacity(
			(m_barsVisible || m_hBarVisibility == ScrollBarVisibility::Visible) ? 1.0f : 0.0f);
	}

	float ScrollView::BarThickness() const noexcept
	{
		// WinUI3：静止时是一条细线，悬停 / 拖动时变粗
		return (m_barHovered || m_drag != DragTarget::None) ? fluent::ScrollBarThumbThicknessPointerOver
			: fluent::ScrollBarThumbThickness;
	}

	void ScrollView::UpdateBars()
	{
		if (!m_vBarVisual)
		{
			return;
		}

		// 布局是 DIP，视觉树是物理像素 → 所有几何量都要乘 DPI 缩放
		const float scale = DpiScale();
		const float2 size{ m_viewport.Width * scale, m_viewport.Height * scale };
		m_vBarVisual.Size(size);
		m_hBarVisual.Size(size);

		const float thickness = BarThickness();
		// 滑块各状态同色（ControlStrongFillColorDefault），只有粗细 / 圆角变化
		const Color color = fluent::ScrollBarThumbFill;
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
		const Compositor compositor = m_elementVisual.Compositor();

		const BarMetrics v = VerticalBarMetrics();
		m_vBarVisual.IsVisible(v.visible);
		if (v.visible)
		{
			const float toX = (m_viewport.Width - fluent::ScrollBarEdgeMargin - thickness) * scale;
			const float fromX = (m_viewport.Width - fluent::ScrollBarEdgeMargin - fromThickness) * scale;
			ApplyBarGeometry(compositor, m_vBarGeometry,
				float2{ fromThickness * scale, v.thumbLength * scale },
				float2{ thickness * scale, v.thumbLength * scale },
				float2{ fromX, v.thumbStart * scale },
				float2{ toX, v.thumbStart * scale },
				BarCornerRadius(fromThickness) * scale, BarCornerRadius(thickness) * scale,
				animate);
		}

		const BarMetrics h = HorizontalBarMetrics();
		m_hBarVisual.IsVisible(h.visible);
		if (h.visible)
		{
			const float toY = (m_viewport.Height - fluent::ScrollBarEdgeMargin - thickness) * scale;
			const float fromY = (m_viewport.Height - fluent::ScrollBarEdgeMargin - fromThickness) * scale;
			ApplyBarGeometry(compositor, m_hBarGeometry,
				float2{ h.thumbLength * scale, fromThickness * scale },
				float2{ h.thumbLength * scale, thickness * scale },
				float2{ h.thumbStart * scale, fromY },
				float2{ h.thumbStart * scale, toY },
				BarCornerRadius(fromThickness) * scale, BarCornerRadius(thickness) * scale,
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
		if (!m_barsVisible)
		{
			return;
		}
		CancelBarHideTimer();

		std::weak_ptr<ScrollView> weak =
			std::static_pointer_cast<ScrollView>(weak_from_this().lock());
		m_barHideTimer.Start(delayMs, [weak]
			{
				if (auto self = weak.lock())
				{
					self->OnBarHideTimer();
				}
			}, false);
	}

	void ScrollView::CancelBarHideTimer()
	{
		m_barHideTimer.Stop();
	}

	void ScrollView::OnBarHideTimer()
	{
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
		const Compositor compositor = m_elementVisual.Compositor();
		auto fade = [&compositor, visible](const auto& visual, bool alwaysVisible)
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

	void ScrollView::OnAttached()
	{
		ContentControl::OnAttached();
		EnsureBarVisuals();
		UpdateBars();
	}

	void ScrollView::OnDetached()
	{
		ContentControl::OnDetached();

		CancelBarHideTimer();
		StopScrollAnimation();
		m_drag = DragTarget::None;
		m_barHovered = false;
		m_barsVisible = false;
		m_appliedBarThickness = 0.0f;

		// 滚动条图元随 m_elementVisual 一起销毁，这里清引用以便换宿主后重建
		m_vBarVisual = nullptr;
		m_hBarVisual = nullptr;
		m_vBarGeometry = nullptr;
		m_hBarGeometry = nullptr;
		m_vBarBrush = nullptr;
		m_hBarBrush = nullptr;

		m_content = nullptr;
	}

} // namespace gui
