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
		/// DIP → 物理像素。视觉树统一使用物理像素、根视觉不做缩放，
		/// 取整让视觉落在整数像素上，合成器对 surface 才是 1:1 采样，文字不会被二次插值。
		float Px(double dip, float scale) noexcept
		{
			return static_cast<float>(std::round(dip * static_cast<double>(scale)));
		}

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
		if (m_shadowVisual)
		{
			if (const Visual parent = m_shadowVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_shadowVisual);
			}
			m_shadowVisual = nullptr;
		}
		m_dropShadow = nullptr;
		m_shadowMaskBrush = nullptr;
		m_shadowMaskSurface = nullptr;
		m_shadowMaskVisual = nullptr;
		m_shadowMaskShape = nullptr;
		m_shadowMaskGeometry = nullptr;
		if (m_glassVisual)
		{
			if (const Visual parent = m_glassVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_glassVisual);
			}
			m_glassVisual = nullptr;
		}
		m_glassBrush = nullptr;
		m_glassClip = nullptr;
		m_glassClipGeometry = nullptr;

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

		// 投影视觉（若启用）也要从父视觉上摘下
		if (m_shadowVisual)
		{
			if (const Visual parent = m_shadowVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_shadowVisual);
			}
			m_shadowVisual = nullptr;
		}
		m_shadowMaskBrush = nullptr;
		m_shadowMaskSurface = nullptr;
		m_shadowMaskVisual = nullptr;
		m_shadowMaskShape = nullptr;
		m_shadowMaskGeometry = nullptr;
		m_shadowMaskWidth = 0;
		m_shadowMaskHeight = 0;
		if (m_glassVisual)
		{
			if (const Visual parent = m_glassVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_glassVisual);
			}
			m_glassVisual = nullptr;
		}
		m_glassBrush = nullptr;
		m_glassClip = nullptr;
		m_glassClipGeometry = nullptr;

		// 清空所有与宿主相关的引用，避免脱离后仍持有悬空指针
		m_visual = nullptr;
		m_chromeShape = nullptr;
		m_chromeGeometry = nullptr;
		m_backgroundBrush = nullptr;
		m_borderBrush = nullptr;
		m_dropShadow = nullptr;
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
		const float scale = DpiScale();

		m_shapeVisual = compositor.CreateShapeVisual();
		m_shapeVisual.Offset(float3{ Px(m_bounds.X, scale), Px(m_bounds.Y, scale), 0.0f });
		m_shapeVisual.Size(float2{ Px(m_bounds.Width, scale), Px(m_bounds.Height, scale) });
		m_shapeVisual.IsVisible(m_visibility == gui::Visibility::Visible);
		m_shapeVisual.Opacity(ResolvedOpacity());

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

		// 绑定 Size：父尺寸减去四边 padding。父视觉与 padding 参数都是物理像素。
		auto sizeExpr = compositor.CreateExpressionAnimation(
			L"parentVisual.Size - Vector2(padX, padY)");
		sizeExpr.SetReferenceParameter(L"parentVisual", m_shapeVisual);
		m_contentSizeExpr = sizeExpr;

		// 绑定 Offset：左上角 padding（物理像素）
		auto offsetExpr = compositor.CreateExpressionAnimation(L"Vector3(padL, padT, 0.0)");
		m_contentOffsetExpr = offsetExpr;

		// 先写好标量参数再启动动画，避免求值时参数尚未定义
		SyncContentPadding();
		m_visual.StartAnimation(L"Size", sizeExpr);
		m_visual.StartAnimation(L"Offset", offsetExpr);

		m_shapeVisual.Children().InsertAtTop(m_visual);

		SyncChrome();
		ApplyBackdropBlur();
		// 投影宿主需要真实的控件尺寸，等 Arrange 后由 SyncVisual 创建（见下）
	}

	void Control::SyncContentPadding()
	{
		const float scale = DpiScale();
		if (m_contentSizeExpr)
		{
			m_contentSizeExpr.SetScalarParameter(L"padX", Px(m_padding.Left + m_padding.Right, scale));
			m_contentSizeExpr.SetScalarParameter(L"padY", Px(m_padding.Top + m_padding.Bottom, scale));
		}
		if (m_contentOffsetExpr)
		{
			m_contentOffsetExpr.SetScalarParameter(L"padL", Px(m_padding.Left, scale));
			m_contentOffsetExpr.SetScalarParameter(L"padT", Px(m_padding.Top, scale));
		}
	}

	void Control::SyncVisualRecursive()
	{
		SyncVisual();
		// 位图物理尺寸随 DPI 变化，必须重画
		InvalidateRender();
		// 与 InvalidateRenderSubtree 一样，通过 VisitChildren 遍历逻辑子控件
		VisitChildren([](Control &child) { child.SyncVisualRecursive(); });
	}

	void Control::SyncVisual()
	{
		if (!m_shapeVisual)
		{
			return;
		}

		// 布局是 DIP，视觉树一律物理像素；根视觉不缩放，避免合成器对整棵树重采样
		const float scale = DpiScale();
		const float2 size{
			std::max(0.0f, Px(m_bounds.Width, scale)),
			std::max(0.0f, Px(m_bounds.Height, scale)) };
		const float2 pos{ Px(m_bounds.X, scale), Px(m_bounds.Y, scale) };
		const float3 center{ size.x * 0.5f, size.y * 0.5f, 0.0f };

		m_shapeVisual.Size(size);
		m_shapeVisual.Offset(float3{ pos.x, pos.y, 0.0f });
		// 缩放 / 旋转以控件中心为原点（悬停弹簧依赖它）
		m_shapeVisual.CenterPoint(center);
		m_shapeVisual.IsVisible(m_visibility == gui::Visibility::Visible);

		// 投影宿主的几何（含模糊边距）由 ApplyShadow 统一维护
		if (m_shadowVisual)
		{
			m_shadowVisual.IsVisible(m_visibility == gui::Visibility::Visible);
		}

		// 毛玻璃视觉与控件外框一致，并做同样的圆角裁剪
		if (m_glassVisual)
		{
			m_glassVisual.Offset(float3{ pos.x, pos.y, 0.0f });
			m_glassVisual.Size(size);
			m_glassVisual.CenterPoint(center);
			m_glassVisual.IsVisible(m_visibility == gui::Visibility::Visible);

			if (m_glassClipGeometry)
			{
				const float gr = std::min(ResolvedCornerRadius() * scale, std::min(size.x, size.y) * 0.5f);
				m_glassClipGeometry.Offset(float2{ 0.0f, 0.0f });
				m_glassClipGeometry.Size(size);
				m_glassClipGeometry.CornerRadius(float2{ std::max(0.0f, gr), std::max(0.0f, gr) });
			}
		}

		if (m_clipToBounds)
		{
			m_shapeVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(0.0f, 0.0f, size.x, size.y));
		}
		else
		{
			m_shapeVisual.Clip(nullptr);
		}

		SyncContentPadding();
		SyncChrome();

		// 投影宿主按需创建；Collapsed 时不建，避免为看不见的控件分配离屏遮罩
		if (m_shadowBlurRadius > 0.0f && size.x > 0.0f && size.y > 0.0f &&
			m_visibility == gui::Visibility::Visible)
		{
			ApplyShadow();
		}
	}

	void Control::SyncChrome()
	{
		if (!m_chromeGeometry || !m_chromeShape)
		{
			return;
		}

		// 几何在视觉坐标系里，与视觉一样用物理像素
		const float scale = DpiScale();
		const float w = std::max(0.0f, Px(m_bounds.Width, scale));
		const float h = std::max(0.0f, Px(m_bounds.Height, scale));

		const Thickness borderThickness = ResolvedBorderThickness();

		// 合成层的描边是等宽的，四边不同厚度时取最大值
		const float t = std::max({ static_cast<float>(borderThickness.Top),
								   static_cast<float>(borderThickness.Left),
								   static_cast<float>(borderThickness.Bottom),
								   static_cast<float>(borderThickness.Right) }) * scale;

		// 描边以几何边界为中心，所以几何内缩半个线宽，让外沿正好落在控件边界上，避免被裁掉
		const float inset = t * 0.5f;
		m_chromeGeometry.Offset(float2{ inset, inset });
		m_chromeGeometry.Size(float2{ std::max(0.0f, w - t), std::max(0.0f, h - t) });

		// 圆角不能超过短边一半，否则几何会退化成异常形状
		const float r = std::min(ResolvedCornerRadius() * scale, std::min(w, h) * 0.5f);
		m_chromeGeometry.CornerRadius(float2{ std::max(0.0f, r), std::max(0.0f, r) });

		m_chromeShape.StrokeThickness(t);
		m_backgroundBrush.Color(ResolvedBackground());
		m_borderBrush.Color(ResolvedBorderColor());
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
		if (m_shadowVisual)
		{
			m_shadowVisual.IsVisible(value == gui::Visibility::Visible);
		}

		InvalidateMeasure();
		InvalidateRender();
	}

	void Control::Background(Color value)
	{
		m_background = value;
		m_backgroundOverridden = true;
		// 直接改画刷颜色：合成层属性，不需要重绘位图
		if (m_backgroundBrush)
		{
			m_backgroundBrush.Color(ResolvedBackground());
		}
		InvalidateRender();
	}

	void Control::BorderColor(Color value)
	{
		m_borderColor = value;
		m_borderColorOverridden = true;
		if (m_borderBrush)
		{
			m_borderBrush.Color(ResolvedBorderColor());
		}
		InvalidateRender();
	}

	void Control::BorderThickness(Thickness value)
	{
		m_borderThickness = value;
		m_borderThicknessOverridden = true;
		SyncChrome();
		InvalidateRender();
	}

	void Control::CornerRadius(float value)
	{
		m_cornerRadius = std::max(0.0f, value);
		m_cornerRadiusOverridden = true;
		SyncChrome();

		// 圆角变了要换一张对应圆角的共享遮罩
		if (m_shadowVisual)
		{
			ApplyShadow();
		}

		InvalidateRender();
	}

	void Control::Opacity(float value)
	{
		m_opacity = std::clamp(value, 0.0f, 1.0f);
		m_opacityOverridden = true;
		// 不透明度是合成层属性，直接改视觉，不用重绘位图
		if (m_shapeVisual)
		{
			m_shapeVisual.Opacity(ResolvedOpacity());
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
		if (m_enabled == value)
		{
			return;
		}

		m_enabled = value;

		// 禁用时清掉交互态：样式的 disabled 态接管，悬停缩放回弹到 1
		if (!value)
		{
			SetPseudoClass(PseudoClass::PointerOver, false);
			SetPseudoClass(PseudoClass::Pressed, false);
		}

		// Disabled 是样式层的一部分：禁用时让样式的 disabled 态接管
		SetPseudoClass(PseudoClass::Disabled, !value);
		InvalidateRender();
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
		// 以“当前解析后的外观”作为新样式的兜底基线：
		// 重复应用样式时，未声明的项会延续上一套样式的结果，而不是退回到裸属性值。
		const Color baseBackground = ResolvedBackground();
		const Color baseBorderColor = ResolvedBorderColor();
		const Thickness baseBorderThickness = ResolvedBorderThickness();
		const float baseCornerRadius = ResolvedCornerRadius();
		const float baseOpacity = ResolvedOpacity();

		m_style = std::move(style);
		m_hasStyle = true;
		m_styleBaseBackground = baseBackground;
		m_styleBaseBorderColor = baseBorderColor;
		m_styleBaseBorderThickness = baseBorderThickness;
		m_styleBaseCornerRadius = baseCornerRadius;
		m_styleBaseOpacity = baseOpacity;

		ApplyStyle();
		InvalidateRender();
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

		ApplyStyle();
		// 通知附加行为（如悬停动画）；Control 不关心谁在监听
		if (m_pseudoClassObserver)
		{
			m_pseudoClassObserver(*this, value, on);
		}
		InvalidateRender();
	}

	void Control::SetPseudoClassObserver(std::function<void(Control &, PseudoClass, bool)> observer)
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

	Color Control::ResolvedBackground() const noexcept
	{
		if (!m_hasStyle || m_backgroundOverridden)
		{
			return m_background;
		}
		if (const auto& value = ActivePseudoStyle().background)
		{
			return *value;
		}
		if (const auto& value = m_style.normal.background)
		{
			return *value;
		}
		return m_styleBaseBackground;
	}

	Color Control::ResolvedBorderColor() const noexcept
	{
		if (!m_hasStyle || m_borderColorOverridden)
		{
			return m_borderColor;
		}
		if (const auto& value = ActivePseudoStyle().borderColor)
		{
			return *value;
		}
		if (const auto& value = m_style.normal.borderColor)
		{
			return *value;
		}
		return m_styleBaseBorderColor;
	}

	Thickness Control::ResolvedBorderThickness() const noexcept
	{
		if (!m_hasStyle || m_borderThicknessOverridden)
		{
			return m_borderThickness;
		}
		if (const auto& value = ActivePseudoStyle().borderThickness)
		{
			return *value;
		}
		if (const auto& value = m_style.normal.borderThickness)
		{
			return *value;
		}
		return m_styleBaseBorderThickness;
	}

	float Control::ResolvedCornerRadius() const noexcept
	{
		if (!m_hasStyle || m_cornerRadiusOverridden)
		{
			return m_cornerRadius;
		}
		if (const auto& value = ActivePseudoStyle().cornerRadius)
		{
			return *value;
		}
		if (const auto& value = m_style.normal.cornerRadius)
		{
			return *value;
		}
		return m_styleBaseCornerRadius;
	}

	float Control::ResolvedOpacity() const noexcept
	{
		if (!m_hasStyle || m_opacityOverridden)
		{
			return m_opacity;
		}
		if (const auto& value = ActivePseudoStyle().opacity)
		{
			return *value;
		}
		if (const auto& value = m_style.normal.opacity)
		{
			return *value;
		}
		return m_styleBaseOpacity;
	}

	void Control::ApplyStyle()
	{
		if (!m_hasStyle)
		{
			m_styledForeground.reset();
			return;
		}

		const PseudoStyle& active = ActivePseudoStyle();
		if (active.foreground)
		{
			m_styledForeground = *active.foreground;
		}
		else if (m_style.normal.foreground)
		{
			m_styledForeground = *m_style.normal.foreground;
		}
		else
		{
			m_styledForeground.reset();
		}

		if (m_shapeVisual)
		{
			m_shapeVisual.Opacity(ResolvedOpacity());
		}
		SyncChrome();

		OnStyleApplied();
	}

	//====================================================================
	// 投影 + 毛玻璃
	//====================================================================

	void Control::Shadow(float blurRadius, float opacity, float offsetY)
	{
		m_shadowBlurRadius = std::max(0.0f, blurRadius);
		m_shadowOpacity = std::clamp(opacity, 0.0f, 1.0f);
		m_shadowOffsetY = offsetY;
		ApplyShadow();
	}

	void Control::ClearShadow()
	{
		m_shadowBlurRadius = 0.0f;
		ApplyShadow();
	}

	void Control::ApplyShadow()
	{
		if (!m_shapeVisual || !m_parentVisual)
		{
			return; // 尚未挂载：配置先存着，首次布局后的 SyncVisual 会创建
		}

		if (m_shadowBlurRadius <= 0.0f)
		{
			if (m_shadowVisual)
			{
				if (const Visual parent = m_shadowVisual.Parent())
				{
					parent.as<ContainerVisual>().Children().Remove(m_shadowVisual);
				}
				m_shadowVisual = nullptr;
				m_dropShadow = nullptr;
				m_shadowMaskBrush = nullptr;
				m_shadowMaskSurface = nullptr;
				m_shadowMaskVisual = nullptr;
				m_shadowMaskShape = nullptr;
				m_shadowMaskGeometry = nullptr;
				m_shadowMaskWidth = 0;
				m_shadowMaskHeight = 0;
			}
			return;
		}

		auto compositor = m_shapeVisual.Compositor();

		if (!m_shadowVisual)
		{
			m_shadowVisual = compositor.CreateSpriteVisual();
			m_dropShadow = compositor.CreateDropShadow();
			// 宿主本身不可见，轮廓完全由 Mask 决定
			m_shadowVisual.Brush(compositor.CreateColorBrush(Color{ 0, 0, 0, 0 }));

			// 插到 chrome 视觉的正下方
			m_parentVisual.Children().InsertBelow(m_shadowVisual, m_shapeVisual);
		}

		// 宿主要比控件大一圈，给模糊和偏移留出空间，否则阴影会被宿主边界裁掉
		// 阴影几何同样走物理像素：模糊半径、偏移、圆角都随 DPI 缩放
		const float scale = DpiScale();
		const float contentW = std::max(0.0f, Px(m_bounds.Width, scale));
		const float contentH = std::max(0.0f, Px(m_bounds.Height, scale));
		const float pad = Px(m_shadowBlurRadius + std::max(0.0f, m_shadowOffsetY) + 4.0f, scale);
		const float radius = ResolvedCornerRadius() * scale;

		const int32_t surfaceW = static_cast<int32_t>(std::ceil(contentW + pad * 2.0f));
		const int32_t surfaceH = static_cast<int32_t>(std::ceil(contentH + pad * 2.0f));

		// 遮罩只随尺寸变化而重建；圆角变化只改几何
		if (surfaceW > 0 && surfaceH > 0 &&
			(!m_shadowMaskSurface || surfaceW != m_shadowMaskWidth || surfaceH != m_shadowMaskHeight))
		{
			if (!m_shadowMaskVisual)
			{
				m_shadowMaskVisual = compositor.CreateShapeVisual();
				m_shadowMaskGeometry = compositor.CreateRoundedRectangleGeometry();
				m_shadowMaskShape = compositor.CreateSpriteShape(m_shadowMaskGeometry);
				m_shadowMaskShape.FillBrush(compositor.CreateColorBrush(Color{ 255, 255, 255, 255 }));
				m_shadowMaskVisual.Shapes().Append(m_shadowMaskShape);

				m_shadowMaskSurface = compositor.CreateVisualSurface();
				m_shadowMaskSurface.SourceVisual(m_shadowMaskVisual);
				m_shadowMaskBrush = compositor.CreateSurfaceBrush(m_shadowMaskSurface);
				m_dropShadow.Mask(m_shadowMaskBrush);
			}

			m_shadowMaskWidth = surfaceW;
			m_shadowMaskHeight = surfaceH;
			m_shadowMaskVisual.Size(float2{
				static_cast<float>(surfaceW), static_cast<float>(surfaceH) });
			m_shadowMaskSurface.SourceSize(float2{
				static_cast<float>(surfaceW), static_cast<float>(surfaceH) });
		}

		if (m_shadowMaskGeometry)
		{
			m_shadowMaskGeometry.Offset(float2{ pad, pad });
			m_shadowMaskGeometry.Size(float2{ contentW, contentH });
			m_shadowMaskGeometry.CornerRadius(float2{ radius, radius });
		}

		m_shadowVisual.Offset(float3{ Px(m_bounds.X, scale) - pad, Px(m_bounds.Y, scale) - pad, 0.0f });
		m_shadowVisual.Size(float2{ contentW + pad * 2.0f, contentH + pad * 2.0f });
		m_shadowVisual.CenterPoint(float3{ pad + contentW * 0.5f, pad + contentH * 0.5f, 0.0f });
		m_shadowVisual.IsVisible(m_visibility == gui::Visibility::Visible);

		m_dropShadow.BlurRadius(m_shadowBlurRadius * scale);
		m_dropShadow.Opacity(m_shadowOpacity);
		m_dropShadow.Offset(float3{ 0.0f, m_shadowOffsetY * scale, 0.0f });
		m_shadowVisual.Shadow(m_dropShadow);
	}

	//====================================================================
	// 毛玻璃
	//====================================================================

	void Control::BackdropBlur(float radius)
	{
		m_backdropBlur = std::max(0.0f, radius);
		ApplyBackdropBlur();
	}

	void Control::ClearBackdropBlur()
	{
		m_backdropBlur = 0.0f;
		ApplyBackdropBlur();
	}

	void Control::ApplyBackdropBlur()
	{
		if (!m_shapeVisual || !m_parentVisual)
		{
			return; // 未挂载：Attach 后 EnsureVisual 会再调用
		}

		if (m_backdropBlur <= 0.0f)
		{
			if (m_glassVisual)
			{
				if (const Visual parent = m_glassVisual.Parent())
				{
					parent.as<ContainerVisual>().Children().Remove(m_glassVisual);
				}
				m_glassVisual = nullptr;
				m_glassBrush = nullptr;
				m_glassClip = nullptr;
				m_glassClipGeometry = nullptr;
			}
			return;
		}

		auto compositor = m_shapeVisual.Compositor();

		if (!m_glassVisual)
		{
			m_glassVisual = compositor.CreateSpriteVisual();
			// Windows.UI.Composition 没有内置高斯模糊；HostBackdropBrush 由系统提供窗口背后的模糊
			m_glassBrush = compositor.CreateHostBackdropBrush();
			m_glassVisual.Brush(m_glassBrush);

			m_glassClipGeometry = compositor.CreateRoundedRectangleGeometry();
			m_glassClip = compositor.CreateGeometricClip(m_glassClipGeometry);
			m_glassVisual.Clip(m_glassClip);

			// 垫在 chrome 视觉下面；chrome 的半透明底色叠在模糊层上
			m_parentVisual.Children().InsertBelow(m_glassVisual, m_shapeVisual);
		}

		SyncVisual(); // 同步玻璃视觉的位置 / 尺寸 / 圆角裁剪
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

	void Control::InvalidateRenderSubtree()
	{
		InvalidateRender();
		VisitChildren([](Control &child) {
			child.InvalidateRenderSubtree();
		});
	}

	void Control::VisitChildren(const std::function<void(Control &)> &visitor)
	{
		(void)visitor;
	}

	float Control::DpiScale() const noexcept
	{
		return m_uiHost ? m_uiHost->GetDpiScale() : 1.0f;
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
			// 屏幕矩形属于 Win32 边界，尺寸同样返回物理像素
			const float scale = DpiScale();
			return Rect{ origin.X, origin.Y, m_bounds.Width * scale, m_bounds.Height * scale };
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
		// Arrange 期间的 SyncChrome 会用“属性值”重置画刷；重绘前再解析一次样式，
		// 保证当前伪类状态对应的颜色一定生效（自定义背景的派生色也在这里写回）。
		if (m_hasStyle)
		{
			ApplyStyle();
		}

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

	void Control::RaisePointerWheel(PointerWheelArgs& args)
	{
		if (m_visibility != gui::Visibility::Visible || !m_enabled || !m_hitTestVisible)
		{
			return;
		}

		PointerWheelArgs local = args;
		local.Position = Point{ args.PositionInRoot.X - m_rootOrigin.X,
								args.PositionInRoot.Y - m_rootOrigin.Y };
		OnPointerWheel(local);
		args.Handled = local.Handled;
	}
} // namespace gui
