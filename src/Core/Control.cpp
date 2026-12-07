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

		// 绑定 Size：父尺寸减去四边的「border + padding」内缩量（物理像素）。
		// insetX / insetY 由 SyncContentInsets 写入，已含两倍 border。
		auto sizeExpr = compositor.CreateExpressionAnimation(
			L"parentVisual.Size - Vector2(insetX, insetY)");
		sizeExpr.SetReferenceParameter(L"parentVisual", m_elementVisual);
		m_contentSizeExpr = sizeExpr;

		// 绑定 Offset：左上角的「border + padding」内缩量（物理像素）
		auto offsetExpr = compositor.CreateExpressionAnimation(L"Vector3(insetL, insetT, 0.0)");
		m_contentOffsetExpr = offsetExpr;

		// 先写好标量参数再启动动画，避免求值时参数尚未定义
		SyncContentInsets();
		m_contentVisual.StartAnimation(L"Size", sizeExpr);
		m_contentVisual.StartAnimation(L"Offset", offsetExpr);

		m_elementVisual.Children().InsertAtTop(m_contentVisual);

		// 视觉 StrokeThickness 也随新值同步
		const float scale = DpiScale();
		float bt = m_borderThickness * scale;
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

	void Control::SyncContentInsets()
	{
		// contentVisual 起始于 border 内边缘，再扣 padding。
		// 所以内缩量 = border + padding，Size 表达式减去的是左右/上下两边的和。
		const float scale = DpiScale();
		const float insetL = DipToPx(m_borderThickness + static_cast<float>(m_padding.Left), scale);
		const float insetT = DipToPx(m_borderThickness + static_cast<float>(m_padding.Top), scale);
		const float insetR = DipToPx(m_borderThickness + static_cast<float>(m_padding.Right), scale);
		const float insetB = DipToPx(m_borderThickness + static_cast<float>(m_padding.Bottom), scale);
		m_contentSizeExpr.SetScalarParameter(L"insetX", insetL + insetR);
		m_contentSizeExpr.SetScalarParameter(L"insetY", insetT + insetB);
		m_contentOffsetExpr.SetScalarParameter(L"insetL", insetL);
		m_contentOffsetExpr.SetScalarParameter(L"insetT", insetT);
	}

	//====================================================================
	// 尺寸约束
	//====================================================================

	void Control::PreferredWidth(double value)
	{
		m_preferredWidth = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}

	}

	void Control::PreferredHeight(double value)
	{
		m_preferredHeight = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}

	}

	void Control::MinWidth(double value)
	{
		m_minWidth = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	void Control::MinHeight(double value)
	{
		m_minHeight = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	void Control::MaxWidth(double value)
	{
		m_maxWidth = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	void Control::MaxHeight(double value)
	{
		m_maxHeight = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	//====================================================================
	// 对齐与外边距
	//====================================================================

	void Control::HorizontalAlignment(gui::HorizontalAlignment value)
	{
		m_horizontalAlignment = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	void Control::VerticalAlignment(gui::VerticalAlignment value)
	{
		m_verticalAlignment = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
	}

	void Control::Margin(Thickness value)
	{
		m_margin = value;
		if (IsAttached())
		{
			InvalidateMeasure();
		}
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

		if (IsAttached())
		{
			m_elementVisual.IsVisible(value == gui::Visibility::Visible);
			InvalidateMeasure();
		}
	}

	void Control::IsEnabled(bool value)
	{
		if (m_enabled == value)
		{
			return;
		}

		m_enabled = value;

		if (IsAttached())
		{
			SetPseudoClass(PseudoClass::Disabled, !value);
			SetPseudoClass(PseudoClass::PointerOver, value);
			SetPseudoClass(PseudoClass::Pressed, value);
		}
	}

	void Control::IsHitTestVisible(bool value)
	{
		m_hitTestVisible = value;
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
	// 标识与内边距
	//====================================================================

	void Control::Name(std::wstring value)
	{
		m_name = std::move(value);
	}

	void Control::Padding(gui::Thickness value)
	{
		if (m_padding == value)
		{
			return;
		}

		m_padding = value;

		if (IsAttached())
		{
			SyncContentInsets();
			InvalidateMeasure();
		}

	}

	void Control::BorderThickness(float value)
	{
		if (m_borderThickness == value)
		{
			return;
		}
		m_borderThickness = value;

		if (IsAttached())
		{
			SyncContentInsets();
			InvalidateMeasure();
			// 视觉 StrokeThickness 也随新值同步
			const float scale = DpiScale();
			float bt = m_borderThickness * scale;
			m_chromeShape.StrokeThickness(bt);
			if (bt >= 1)
			{
				m_chromeShape.StrokeMiterLimit(bt);
			}
		}
	}

	void Control::ClipToBounds(bool value)
	{
		if (m_clipToBounds == value)
		{
			return;
		}
		m_clipToBounds = value;

		// 纯视觉属性，尺寸没变，不需要重排，直接同步裁剪
		if (IsAttached())
		{
			SyncClip();
		}
	}

	void Control::SyncClip()
	{
		if (!m_clipToBounds)
		{
			m_elementVisual.Clip(nullptr);
			return;
		}

		// elementVisual.Size 已是物理像素
		const float scale = DpiScale();
		const Size size{DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale)};
		m_elementVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(
			0.0f, 0.0f, size.Width, size.Height));
	}

	void Control::CornerRadius(float value)
	{
		if (m_cornerRadius == value)
		{
			return;
		}
		m_cornerRadius = value;

		// 纯视觉属性，不触发重排；已挂载时立即同步圆角与依赖它的合成特效
		if (IsAttached())
		{
			SyncCornerRadius();
		}
	}

	void Control::SyncCornerRadius()
	{
		const float scale = DpiScale();
		const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };

		// 圆角不能超过短边一半，否则几何会退化成异常形状
		float r = m_cornerRadius * scale;
		r = std::min({ r, size.Width * 0.5f, size.Height * 0.5f });
		m_chromeGeometry.CornerRadius(float2{ std::max(0.0f, r), std::max(0.0f, r) });
	}

	//====================================================================
	// 失效
	//====================================================================

	void Control::InvalidateMeasure()
	{
		MarkMeasureDirty(); // Measure 变了意味着 Arrange 结果也可能变
		InvalidateLayout();
	}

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
		const float constraintWidth = m_preferredWidth > 0.0
			? ClampSize(static_cast<float>(m_preferredWidth), m_minWidth, m_maxWidth)
			: ClampSize(availableSize.Width, m_minWidth, m_maxWidth);
		const float constraintHeight = m_preferredHeight > 0.0
			? ClampSize(static_cast<float>(m_preferredHeight), m_minHeight, m_maxHeight)
			: ClampSize(availableSize.Height, m_minHeight, m_maxHeight);

		// 内容区 = 约束去掉 border + padding；子类只负责内容尺寸，
		// border/padding 由这里统一扣减和加回。
		const float border = m_borderThickness;
		const float border2 = border * 2.0f;
		const float contentWidth = std::max(0.0f, constraintWidth - border2 - (m_padding.Left + m_padding.Right));
		const float contentHeight = std::max(0.0f, constraintHeight - border2 - (m_padding.Top + m_padding.Bottom));

		Size desired = MeasureOverride(Size{ contentWidth, contentHeight });

		// 加回 border + padding，得到整个控件的期望尺寸
		desired.Width += border2 + m_padding.Left + m_padding.Right;
		desired.Height += border2 + m_padding.Top + m_padding.Bottom;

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
		m_measureDirty = false;

		return desired;
	}

	void Control::Arrange(Rect finalRect)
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
		const float border = m_borderThickness;
		const float border2 = border * 2.0f;
		const float contentWidth = std::max(0.0f, finalRect.Width - border2 - (m_padding.Left + m_padding.Right));
		const float contentHeight = std::max(0.0f, finalRect.Height - border2 - (m_padding.Top + m_padding.Bottom));

		// 让容器类（Panel）在自身尺寸确定后排列子元素
		auto ss = ArrangeOverride(Size{ contentWidth, contentHeight });
		m_bounds.X = finalRect.X;
		m_bounds.Y = finalRect.Y;
		// 整个控件的实际尺寸 = 内容尺寸 + border + padding
		m_bounds.Width = ss.Width + border2 + m_padding.Left + m_padding.Right;
		m_bounds.Height = ss.Height + border2 + m_padding.Top + m_padding.Bottom;

		if (m_bounds != oldBounds)
		{
			// 布局是 DIP，视觉树一律物理像素；根视觉不缩放，避免合成器对整棵树重采样
			const float scale = DpiScale();
			const Size size{
				std::max(0.0f, DipToPx(m_bounds.Width, scale)),
				std::max(0.0f, DipToPx(m_bounds.Height, scale)) };
			const Point pos{ DipToPx(m_bounds.X, scale), DipToPx(m_bounds.Y, scale) };
			const float3 center{ size.Width * 0.5f, size.Height * 0.5f, 0.0f };

			m_elementVisual.Size(size);
			m_elementVisual.Offset(float3{ pos.X, pos.Y, 0.0f });
			// 缩放 / 旋转以控件中心为原点（悬停弹簧依赖它）
			m_elementVisual.CenterPoint(center);

			// 描边以几何边界为中心，一半向内一半向外；把几何内缩半个线宽，
			// 让描边外沿正好落在控件边界上，不会被父容器 / Window 裁掉
			const float t = m_borderThickness * scale;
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
				origin.X += c->m_parent->m_borderThickness + static_cast<float>(c->m_parent->m_padding.Left);
				origin.Y += c->m_parent->m_borderThickness + static_cast<float>(c->m_parent->m_padding.Top);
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
		if (m_visibility != gui::Visibility::Visible || !m_hitTestVisible)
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
		if (m_visibility != gui::Visibility::Visible || !m_enabled)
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
		if (m_visibility != gui::Visibility::Visible || !m_enabled || !m_hitTestVisible)
		{
			return;
		}

		PointerWheelArgs local = args;
		local.Position = PointFromRoot(args.PositionInRoot);
		OnPointerWheel(local);
		args.Handled = local.Handled;
	}
} // namespace gui
