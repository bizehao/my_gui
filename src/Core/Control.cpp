#include "gui/Core/Control.h"

// IVector<T>::Append 的定义在 Collections.h 里；Composition 头只带了声明，
// 不显式包含会在调用处触发 C3779（auto 返回类型未定义）
#include <winrt/Windows.Foundation.Collections.h>

#include <winrt/Windows.Foundation.Numerics.h>
#include <format>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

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
		if (IsAttached())
		{
			if (const Visual parent = m_elementVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_elementVisual);
			}
		}
	}

	void Control::Attach(UiHost* host, winrt::Windows::UI::Composition::ContainerVisual visual)
	{
		if (IsAttached())
		{
			return; // 已挂载过了
		}

		m_uiHost = host;
		m_parentVisual = visual;

		//创建 visual
		auto compositor = m_parentVisual.Compositor();

		m_elementVisual = compositor.CreateShapeVisual();
		//m_elementVisual.BorderMode(winrt::Windows::UI::Composition::CompositionBorderMode::Soft);

		// 底色 + 边框共用一个圆角矩形几何：填充走 FillBrush，描边走 StrokeBrush
		m_chromeGeometry = compositor.CreateRoundedRectangleGeometry();
		m_chromeShape = compositor.CreateSpriteShape(m_chromeGeometry);
		m_backgroundBrush = compositor.CreateColorBrush();
		m_borderBrush = compositor.CreateColorBrush();
		m_chromeShape.FillBrush(m_backgroundBrush);
		m_chromeShape.StrokeBrush(m_borderBrush);
		m_chromeShape.StrokeLineJoin(winrt::Windows::UI::Composition::CompositionStrokeLineJoin::Miter);

		m_elementVisual.Shapes().Append(m_chromeShape);

		// 当前elementVisual挂在到父Visual
		m_parentVisual.Children().InsertAtTop(m_elementVisual);

		// 子视觉
		m_contentVisual = compositor.CreateSpriteVisual();

		m_elementVisual.Children().InsertAtTop(m_contentVisual);

		// 视觉 StrokeThickness 也随新值同步
		const float scale = DpiScale();
		float bt = BorderThickness() * scale;
		m_chromeShape.StrokeThickness(bt);
		if (bt >= 1)
		{
			m_chromeShape.StrokeMiterLimit(bt);
		}

		OnAttached();

		ApplyStyle();
	}

	void Control::Detach()
	{
		if (!IsAttached())
		{
			return; // 没有挂载过 直接返回
		}
		// 先让子类/容器清理（Panel 会递归摘下自己的子元素）
		OnDetached();

		if (const Visual parent = m_elementVisual.Parent())
		{
			parent.as<ContainerVisual>().Children().Remove(m_elementVisual);
		}

		m_uiHost = nullptr;
		m_elementVisual = nullptr;

		// 清空所有与宿主相关的引用，避免脱离后仍持有悬空指针
		m_contentVisual = nullptr;
		m_chromeShape = nullptr;
		m_chromeGeometry = nullptr;
		m_backgroundBrush = nullptr;
		m_borderBrush = nullptr;
		m_parentVisual = nullptr;
	}

	//====================================================================
	// 伪类与样式
	//====================================================================

	void Control::Style(ControlStyle style)
	{
		m_style = std::move(style);
		m_hasStyle = true;
		// 合成层外观在这里即时同步

		if (IsAttached())
		{
			ApplyStyle();
		}
	}

	void Control::SetPseudoClass(PseudoClass value, bool on)
	{
		const bool current = PseudoClassContains(m_pseudoClasses, value);
		if (current == on)
		{
			return;
		}

		if (on)
		{
			m_pseudoClasses |= value;
		}
		else
		{
			m_pseudoClasses &= ~value;
		}

		// 合成层外观在这里同步完成；自绘内容是否要重画由子类钩子决定。
		ApplyStyle();

		// 通知附加行为（如悬停动画）；Control 不关心谁在监听
		if (m_pseudoClassObserver)
		{
			m_pseudoClassObserver(*this, value, on);
		}
		OnPseudoClassChanged(value, on);
	}

	void Control::SetPseudoClassObserver(std::function<void(Control&, PseudoClass, bool)> observer)
	{
		m_pseudoClassObserver = std::move(observer);
	}

	const PseudoStyle& Control::ActivePseudoStyle() const noexcept
	{
		if (PseudoClassContains(m_pseudoClasses, PseudoClass::Disabled))
		{
			return m_style.disabled;
		}
		if (PseudoClassContains(m_pseudoClasses, PseudoClass::Pressed))
		{
			return m_style.pressed;
		}
		if (PseudoClassContains(m_pseudoClasses, PseudoClass::PointerOver))
		{
			return m_style.pointerOver;
		}
		return m_style.normal;
	}

	void Control::ApplyStyle()
	{
		auto scale = DpiScale();

		m_elementVisual.Opacity(ResolveStyleProperty(&PseudoStyle::opacity, DefaultOpacity));
		m_backgroundBrush.Color(ResolveStyleProperty(&PseudoStyle::background, DefaultBackgroundColor));
		m_borderBrush.Color(ResolveStyleProperty(&PseudoStyle::borderColor, DefaultBorderColor));
	}

	//====================================================================
	// 内容区视觉
	//====================================================================

	void Control::SyncClip()
	{
		if (!ClipToBounds())
		{
			m_elementVisual.Clip(nullptr);
			return;
		}

		// elementVisual.Size 已是物理像素
		const float scale = DpiScale();
		const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };
		m_elementVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(
			0.0f, 0.0f, size.Width, size.Height));
	}

	void Control::SyncCornerRadius()
	{
		const float scale = DpiScale();
		const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };

		// 圆角不能超过短边一半，否则几何会退化成异常形状
		float r = CornerRadius() * scale;
		r = std::min({ r, size.Width * 0.5f, size.Height * 0.5f });
		m_chromeGeometry.CornerRadius(float2{ std::max(0.0f, r), std::max(0.0f, r) });
	}

	//====================================================================
	// 失效
	//====================================================================

	void Control::InvalidateMeasure()
	{
		if (!IsAttached())
		{
			return;
		}

		MarkMeasureDirty(); // Measure 变了意味着 Arrange 结果也可能变
		InvalidateLayout();
	}

	void Control::InvalidateLayout()
	{
		if (!IsAttached())
		{
			return;
		}

		MarkArrangeDirty(); // Arrange 变了意味着 Render 结果也可能变
		if (m_uiHost)
		{
			m_uiHost->RequestLayout();
		}
		InvalidateRender();
	}

	void Control::InvalidateRender()
	{
		if (!IsAttached())
		{
			return;
		}

		MarkRenderDirty();
		if (m_uiHost)
		{
			m_uiHost->RequestRender();
		}
	}

	void Control::VisitTree(const std::function<void(Control&)>& visitor)
	{
		visitor(*this);
	}

	float Control::DpiScale() const noexcept
	{
		return m_uiHost ? m_uiHost->GetDpiScale() : 1.0f;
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
		m_renderDirty = true;

		auto p = m_parent;

		while (p != nullptr)
		{
			p->m_renderSubtreeDirty = true;
			p = p->m_parent;
		}
	}

	//====================================================================
	// 测量与排列
	//====================================================================

	Size Control::MeasureOverride(Size availableSize)
	{
		return availableSize;
	}


	Size Control::ArrangeOverride(Size finalSize)
	{
		return finalSize;
	}

	void Control::RenderOverride()
	{
	}

	void Control::DispatchRender()
	{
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
		const double preferredWidth = PreferredWidth();
		const double preferredHeight = PreferredHeight();
		const double minWidth = MinWidth();
		const double minHeight = MinHeight();
		const double maxWidth = MaxWidth();
		const double maxHeight = MaxHeight();

		// Margin 计入 DesiredSize（对齐 WinUI）：可用空间先扣掉 margin，
		// Preferred / Min / Max 仍作用于元素自身尺寸（不含 margin）。
		const Thickness margin = Margin();
		const float marginWidth = margin.Left + margin.Right;
		const float marginHeight = margin.Top + margin.Bottom;
		const float availableWidth = std::max(0.0f, availableSize.Width - marginWidth);
		const float availableHeight = std::max(0.0f, availableSize.Height - marginHeight);

		const float constraintWidth = preferredWidth > 0.0
			? ClampSize(static_cast<float>(preferredWidth), minWidth, maxWidth)
			: ClampSize(availableWidth, minWidth, maxWidth);
		const float constraintHeight = preferredHeight > 0.0
			? ClampSize(static_cast<float>(preferredHeight), minHeight, maxHeight)
			: ClampSize(availableHeight, minHeight, maxHeight);

		// 内容区 = 约束去掉 border + padding；子类只负责内容尺寸，
		// border/padding 由这里统一扣减和加回。
		const Thickness padding = Padding();
		const float border = BorderThickness();
		const float border2 = border * 2.0f;
		const float contentWidth = std::max(0.0f, constraintWidth - border2 - (padding.Left + padding.Right));
		const float contentHeight = std::max(0.0f, constraintHeight - border2 - (padding.Top + padding.Bottom));

		Size desired = MeasureOverride(Size{ contentWidth, contentHeight });

		// 加回 border + padding，得到整个控件的期望尺寸
		desired.Width += border2 + padding.Left + padding.Right;
		desired.Height += border2 + padding.Top + padding.Bottom;

		// 期望尺寸是硬约束，覆盖内容计算出来的值
		if (preferredWidth > 0.0)
		{
			desired.Width = ClampSize(static_cast<float>(preferredWidth), minWidth, maxWidth);
		}
		if (preferredHeight > 0.0)
		{
			desired.Height = ClampSize(static_cast<float>(preferredHeight), minHeight, maxHeight);
		}

		desired.Width = ClampSize(desired.Width, minWidth, maxWidth);
		desired.Height = ClampSize(desired.Height, minHeight, maxHeight);

		// 最后加回 margin，使 DesiredSize 成为“占位尺寸”（含 margin）
		desired.Width = std::max(0.0f, desired.Width + marginWidth);
		desired.Height = std::max(0.0f, desired.Height + marginHeight);

		m_desiredSize = desired;
		m_lastMeasureAvailable = availableSize;
		m_hasMeasured = true;

		// 本控件 Measure 完成，清除自身 dirty
		m_measureDirty = false;

		return desired;
	}

	void Control::Arrange(Rect finalRect)
	{
		// finalRect 是父容器分配的槽位（含 margin）。先扣掉 margin 得到元素可占区域，
		// 再按对齐方式在其中定位，语义对齐 WinUI FrameworkElement.ArrangeCore：
		// 布局只需给出槽位，margin 与对齐由基类统一处理。
		const Thickness margin = Margin();
		const float marginWidth = static_cast<float>(margin.Left + margin.Right);
		const float marginHeight = static_cast<float>(margin.Top + margin.Bottom);

		const float slotX = static_cast<float>(finalRect.X) + margin.Left;
		const float slotY = static_cast<float>(finalRect.Y) + margin.Top;
		const float slotWidth = std::max(0.0f, static_cast<float>(finalRect.Width) - marginWidth);
		const float slotHeight = std::max(0.0f, static_cast<float>(finalRect.Height) - marginHeight);

		// DesiredSize 含 margin，元素自身期望尺寸要扣掉
		const float desiredWidth = std::max(0.0f, m_desiredSize.Width - marginWidth);
		const float desiredHeight = std::max(0.0f, m_desiredSize.Height - marginHeight);

		// 非 Stretch 时元素采用期望尺寸（不超过槽位），Stretch 时填满槽位
		float x = slotX;
		float y = slotY;
		float width = std::min(desiredWidth, slotWidth);
		float height = std::min(desiredHeight, slotHeight);

		switch (HorizontalAlignment())
		{
		case gui::HorizontalAlignment::Stretch:
			width = slotWidth;
			break;
		case gui::HorizontalAlignment::Center:
			x = slotX + (slotWidth - width) * 0.5f;
			break;
		case gui::HorizontalAlignment::Right:
			x = slotX + (slotWidth - width);
			break;
		case gui::HorizontalAlignment::Left:
		default:
			break;
		}

		switch (VerticalAlignment())
		{
		case gui::VerticalAlignment::Stretch:
			height = slotHeight;
			break;
		case gui::VerticalAlignment::Center:
			y = slotY + (slotHeight - height) * 0.5f;
			break;
		case gui::VerticalAlignment::Bottom:
			y = slotY + (slotHeight - height);
			break;
		case gui::VerticalAlignment::Top:
		default:
			break;
		}

		ArrangeBounds(Rect{ x, y, width, height });
	}

	void Control::ArrangeBounds(Rect finalRect)
	{
		// 剪枝：Arrange 自身不做 dirty 检查。
		// 父容器 Arrange 时所有子元素都必须重排（finalRect 可能变了）。
		// 剪枝责任在父容器的 ArrangeOverride：遍历子元素时，
		//   * 父 ArrangeDirty → 所有子元素都 Arrange（哪怕子元素自己不脏）
		//   * 父不 ArrangeDirty → 只有子元素自己 ArrangeDirty 的才 Arrange
		// 这里无条件执行，父容器会控制是否调用。
		//
		// 根坐标不再缓存：命中测试时由 PointFromRoot 沿父链实时换算，
		// 所以父容器自身移动无需向下重排子元素。

		if (!m_arrangeDirty && finalRect == m_bounds)
		{
			return;
		}

		const Rect oldBounds = m_bounds;

		const double oldWidth = m_bounds.Width;
		const double oldHeight = m_bounds.Height;

		// 子元素在内容区里排列：内容区 = finalRect 去掉 border + padding
		const Thickness padding = Padding();
		const float border = BorderThickness();
		const float border2 = border * 2.0f;
		const float contentWidth = finalRect.Width - (border2 + padding.Left + padding.Right);
		const float contentHeight = finalRect.Height - (border2 + padding.Top + padding.Bottom);

		// 让容器类（Panel）在自身尺寸确定后排列子元素
		auto ss = ArrangeOverride(Size{ contentWidth, contentHeight });
		m_bounds.X = finalRect.X;
		m_bounds.Y = finalRect.Y;
		// 整个控件的实际尺寸 = 内容尺寸 + border + padding
		m_bounds.Width = ss.Width + border2 + padding.Left + padding.Right;
		m_bounds.Height = ss.Height + border2 + padding.Top + padding.Bottom;

		if (m_bounds != oldBounds)
		{
			// 布局是 DIP，视觉树一律物理像素；根视觉不缩放，避免合成器对整棵树重采样
			const float scale = DpiScale();
			const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };
			const Point pos{ DipToPx(m_bounds.X, scale), DipToPx(m_bounds.Y, scale) };
			const float3 center{ size.Width * 0.5f, size.Height * 0.5f, 0.0f };

			m_elementVisual.Size(size);
			m_elementVisual.Offset(float3{ pos.X, pos.Y, 0.0f });
			// 缩放 / 旋转以控件中心为原点（悬停弹簧依赖它）
			m_elementVisual.CenterPoint(center);

			const float insetL = DipToPx(border + padding.Left, scale);
			const float insetT = DipToPx(border + padding.Top, scale);

			m_contentVisual.Offset({ insetL, insetT, 0.0f });
			m_contentVisual.Size({ DipToPx(ss.Width, scale), DipToPx(ss.Height, scale) });

			// 描边以几何边界为中心，一半向内一半向外；把几何内缩半个线宽，
			// 让描边外沿正好落在控件边界上，不会被父容器 / Window 裁掉
			const float t = BorderThickness() * scale;
			const float inset = t * 0.5f;
			m_chromeGeometry.Offset(float2{ inset, inset });
			m_chromeGeometry.Size(float2{
				std::max(0.0f, size.Width - t),
				std::max(0.0f, size.Height - t) });

			//依赖大小的 style
			SyncClip();
			SyncCornerRadius();
			// 子类追加的合成特效（Card 的投影 / 毛玻璃）
			SyncVisualEffectsOverride(); //todo
		}

		// 物理尺寸变了 → D2D 自绘内容 需要按新尺寸重画 和 Visual需要重新设置大小
		if (oldBounds.Width != m_bounds.Width || oldBounds.Height != m_bounds.Height)
		{
			MarkRenderDirty();
		}
		// 本控件 Arrange 完成，清除自身 dirty
		m_arrangeDirty = false;
	}

	//====================================================================
	// 坐标转换（沿父链实时计算，不缓存根坐标）
	//====================================================================

	Point Control::PointToRoot(Point local) const
	{
		Point origin = local;
		for (const Control* c = this; c != nullptr; c = c->m_parent)
		{
			// 本控件相对父内容区的偏移
			origin.X += static_cast<float>(c->m_bounds.X);
			origin.Y += static_cast<float>(c->m_bounds.Y);

			// 本控件挂在父控件的内容视觉下，该视觉自身偏移了父控件的 border + padding
			if (c->m_parent)
			{
				const Thickness parentPadding = c->m_parent->Padding();
				const float parentBorder = c->m_parent->BorderThickness();
				origin.X += parentBorder + static_cast<float>(parentPadding.Left);
				origin.Y += parentBorder + static_cast<float>(parentPadding.Top);
			}
		}
		return origin;
	}

	Point Control::PointFromRoot(Point pointInRoot) const
	{
		const Point origin = PointToRoot(Point{});
		return Point{ pointInRoot.X - origin.X, pointInRoot.Y - origin.Y };
	}

	Rect Control::Bound() const
	{
		return m_bounds;
	}

	//====================================================================
	// Render
	//
	// 两个独立标记：
	//   * m_renderDirty：本控件自己的 surface 需要重画
	//   * m_renderSubtreeDirty：后代有脏，需要遍历子元素
	// 子控件脏只会让祖先的「子树脏」置位，不会把祖先自身也标成需要重画，
	// 所以容器即使自己也有 surface 绘制，也能准确判断该不该执行 RenderOverride。
	//====================================================================

	void Control::Render()
	{
		const bool drawSelf = m_renderDirty;
		const bool renderChildren = m_renderSubtreeDirty;
		if (!drawSelf && !renderChildren)
		{
			return;
		}

		m_renderDirty = false;
		m_renderSubtreeDirty = false;   // 先清：画过程中新标脏的留给下一帧

		if (drawSelf)
		{
			RenderOverride();     // 只画自己
		}
		if (renderChildren)
		{
			DispatchRender();     // 容器遍历脏子元素
		}

	}

	//====================================================================
	// 命中测试与输入
	//====================================================================

	Control* Control::HitTest(Point pointInRoot)
	{
		if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
		{
			return nullptr;
		}

		const Point local = PointFromRoot(pointInRoot);
		const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
			local.X <= m_bounds.Width && local.Y <= m_bounds.Height;
		return inside ? this : nullptr;
	}

	void Control::OnPointerMoved(PointerArgs& args)
	{
		// args.Position 已是本控件本地坐标；离开边界时由宿主补发一次 move 来清除悬停态
		const bool inside = args.Position.X >= 0.0f && args.Position.Y >= 0.0f &&
			args.Position.X <= static_cast<float>(m_bounds.Width) &&
			args.Position.Y <= static_cast<float>(m_bounds.Height);
		SetPseudoClass(PseudoClass::PointerOver, inside);
	}

	void Control::RaisePointer(PointerArgs& args, void (Control::* handler)(PointerArgs&))
	{
		if (Visibility() != gui::Visibility::Visible || !IsEnabled())
		{
			return;
		}

		PointerArgs local = args;
		local.Position = PointFromRoot(args.PositionInRoot);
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

	void Control::RaisePointerWheel(PointerWheelArgs& args)
	{
		if (Visibility() != gui::Visibility::Visible || !IsEnabled() || !IsHitTestVisible())
		{
			return;
		}

		PointerWheelArgs local = args;
		local.Position = PointFromRoot(args.PositionInRoot);
		OnPointerWheel(local);
		args.Handled = local.Handled;
	}

	//====================================================================
	// 依赖属性
	//
	// 属性描述符注册（默认值 + 变更回调）、CLR 包装 setter / getter，以及属性
	// 变化后对布局 / 合成视觉的失效处理。变更回调统一用 lambda 写在注册处
	// （lambda 处于 Control 成员函数上下文，可直接访问 protected 成员）。
	//====================================================================

	//==================== 尺寸约束 ====================

	const DependencyProperty& Control::PreferredWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"PreferredWidth",
			NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::PreferredHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"PreferredHeight",
			NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::MinWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinWidth",
			0.0, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::MinHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinHeight",
			0.0, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::MaxWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxWidth",
			PositiveInfinity, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::MaxHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxHeight",
			PositiveInfinity, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	void Control::PreferredWidth(double value) { SetValue(PreferredWidthProperty(), value); }
	double Control::PreferredWidth() const { return GetValue<double>(PreferredWidthProperty()); }

	void Control::PreferredHeight(double value) { SetValue(PreferredHeightProperty(), value); }
	double Control::PreferredHeight() const { return GetValue<double>(PreferredHeightProperty()); }

	void Control::MinWidth(double value) { SetValue(MinWidthProperty(), value); }
	double Control::MinWidth() const { return GetValue<double>(MinWidthProperty()); }

	void Control::MinHeight(double value) { SetValue(MinHeightProperty(), value); }
	double Control::MinHeight() const { return GetValue<double>(MinHeightProperty()); }

	void Control::MaxWidth(double value) { SetValue(MaxWidthProperty(), value); }
	double Control::MaxWidth() const { return GetValue<double>(MaxWidthProperty()); }

	void Control::MaxHeight(double value) { SetValue(MaxHeightProperty(), value); }
	double Control::MaxHeight() const { return GetValue<double>(MaxHeightProperty()); }

	//==================== 对齐与外边距 ====================

	const DependencyProperty& Control::HorizontalAlignmentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::HorizontalAlignment, Control>(
			L"HorizontalAlignment",
			gui::HorizontalAlignment::Stretch, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::VerticalAlignmentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::VerticalAlignment, Control>(
			L"VerticalAlignment",
			gui::VerticalAlignment::Stretch, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	const DependencyProperty& Control::MarginProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"Margin",
			Thickness{}, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
				});
		return p;
	}

	void Control::HorizontalAlignment(gui::HorizontalAlignment value) { SetValue(HorizontalAlignmentProperty(), value); }
	gui::HorizontalAlignment Control::HorizontalAlignment() const { return GetValue<gui::HorizontalAlignment>(HorizontalAlignmentProperty()); }

	void Control::VerticalAlignment(gui::VerticalAlignment value) { SetValue(VerticalAlignmentProperty(), value); }
	gui::VerticalAlignment Control::VerticalAlignment() const { return GetValue<gui::VerticalAlignment>(VerticalAlignmentProperty()); }

	void Control::Margin(Thickness value) { SetValue(MarginProperty(), value); }
	Thickness Control::Margin() const { return GetValue<Thickness>(MarginProperty()); }

	//==================== 视觉样式 ====================

	const DependencyProperty& Control::VisibilityProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Visibility, Control>(
			L"Visibility",
			gui::Visibility::Visible, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.m_elementVisual.IsVisible(control.Visibility() == gui::Visibility::Visible);
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::IsEnabledProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"IsEnabled",
			true, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				const bool enabled = control.IsEnabled();
				control.SetPseudoClass(PseudoClass::Disabled, !enabled);
				control.SetPseudoClass(PseudoClass::PointerOver, enabled);
				control.SetPseudoClass(PseudoClass::Pressed, enabled);
				});
		return p;
	}

	const DependencyProperty& Control::IsHitTestVisibleProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"IsHitTestVisible", true);
		return p;
	}

	void Control::Visibility(gui::Visibility value) { SetValue(VisibilityProperty(), value); }
	gui::Visibility Control::Visibility() const { return GetValue<gui::Visibility>(VisibilityProperty()); }

	void Control::IsEnabled(bool value) { SetValue(IsEnabledProperty(), value); }
	bool Control::IsEnabled() const { return GetValue<bool>(IsEnabledProperty()); }

	void Control::IsHitTestVisible(bool value) { SetValue(IsHitTestVisibleProperty(), value); }
	bool Control::IsHitTestVisible() const { return GetValue<bool>(IsHitTestVisibleProperty()); }

	//==================== 标识与内边距 ====================

	const DependencyProperty& Control::NameProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<std::wstring, Control>(
			L"Name");
		return p;
	}

	const DependencyProperty& Control::PaddingProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"Padding",
			Thickness{}, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::BorderThicknessProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"BorderThickness",
			0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.InvalidateMeasure();

				// 视觉 StrokeThickness 跟随 border 厚度
				const float scale = control.DpiScale();
				const float bt = control.BorderThickness() * scale;
				control.m_chromeShape.StrokeThickness(bt);
				if (bt >= 1.0f)
				{
					control.m_chromeShape.StrokeMiterLimit(bt);
				}
				});
		return p;
	}

	const DependencyProperty& Control::ClipToBoundsProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"ClipToBounds",
			false, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					// 纯视觉属性，尺寸没变，不需要重排，直接同步裁剪
					control.SyncClip();
				}
				});
		return p;
	}

	const DependencyProperty& Control::CornerRadiusProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"CornerRadius",
			0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					// 纯视觉属性，不触发重排
					control.SyncCornerRadius();
				}
				});
		return p;
	}

	void Control::Name(std::wstring value)
	{
		// 走非模板重载，把字符串移动进 any，避免多一次拷贝
		SetValue(NameProperty(), std::any(std::move(value)));
	}
	std::wstring Control::Name() const { return GetValue<std::wstring>(NameProperty()); }

	void Control::Padding(gui::Thickness value) { SetValue(PaddingProperty(), value); }
	gui::Thickness Control::Padding() const { return GetValue<Thickness>(PaddingProperty()); }

	void Control::BorderThickness(float value) { SetValue(BorderThicknessProperty(), value); }
	float Control::BorderThickness() const { return GetValue<float>(BorderThicknessProperty()); }

	void Control::ClipToBounds(bool value) { SetValue(ClipToBoundsProperty(), value); }
	bool Control::ClipToBounds() const { return GetValue<bool>(ClipToBoundsProperty()); }

	void Control::CornerRadius(float value) { SetValue(CornerRadiusProperty(), value); }
	float Control::CornerRadius() const { return GetValue<float>(CornerRadiusProperty()); }
} // namespace gui
