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
		if (m_elementVisual)
		{
			if (const Visual parent = m_elementVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_elementVisual);
			}
		}
	}

	void Control::Attach(UiHost* host, winrt::Windows::UI::Composition::ContainerVisual visual)
	{
		m_uiHost = host;
		m_parentVisual = visual;
		
		//创建 visual
		auto compositor = m_parentVisual.Compositor();

		m_elementVisual = compositor.CreateShapeVisual();

		// 底色 + 边框共用一个圆角矩形几何：填充走 FillBrush，描边走 StrokeBrush
		m_chromeGeometry = compositor.CreateRoundedRectangleGeometry();
		m_chromeShape = compositor.CreateSpriteShape(m_chromeGeometry);
		m_backgroundBrush = compositor.CreateColorBrush();
		m_borderBrush = compositor.CreateColorBrush();
		m_chromeShape.FillBrush(m_backgroundBrush);
		m_chromeShape.StrokeBrush(m_borderBrush);
		m_elementVisual.Shapes().Append(m_chromeShape);

		// 当前elementVisual挂在到父Visual
		m_parentVisual.Children().InsertAtTop(m_elementVisual);

		// 当前elementVisual挂在到父Visual
		m_parentVisual.Children().InsertAtTop(m_elementVisual);

		// 子视觉
		m_contentVisual = compositor.CreateSpriteVisual();

		// 绑定 Size：父尺寸减去四边 padding。父视觉与 padding 参数都是物理像素。
		auto sizeExpr = compositor.CreateExpressionAnimation(
			L"parentVisual.Size - Vector2(padX, padY)");
		sizeExpr.SetReferenceParameter(L"parentVisual", m_elementVisual);
		m_contentSizeExpr = sizeExpr;

		// 绑定 Offset：左上角 padding（物理像素）
		auto offsetExpr = compositor.CreateExpressionAnimation(L"Vector3(padL, padT, 0.0)");
		m_contentOffsetExpr = offsetExpr;

		// 先写好标量参数再启动动画，避免求值时参数尚未定义
		SyncContentPadding();
		m_contentVisual.StartAnimation(L"Size", sizeExpr);
		m_contentVisual.StartAnimation(L"Offset", offsetExpr);

		m_elementVisual.Children().InsertAtTop(m_contentVisual);

		OnAttached();
	}

	void Control::Detach()
	{
		// 先让子类/容器清理（Panel 会递归摘下自己的子元素）
		OnDetached();

		if (m_elementVisual)
		{
			if (const Visual parent = m_elementVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_elementVisual);
			}
			m_elementVisual = nullptr;
		}

		// 清空所有与宿主相关的引用，避免脱离后仍持有悬空指针
		m_contentVisual = nullptr;
		m_chromeShape = nullptr;
		m_chromeGeometry = nullptr;
		m_backgroundBrush = nullptr;
		m_borderBrush = nullptr;
		m_uiHost = nullptr;
		m_parentVisual = nullptr;
	}

	void Control::SyncContentPadding()
	{
		const float scale = DpiScale();
		m_contentSizeExpr.SetScalarParameter(L"padX", DipToPx(m_padding.Left + m_padding.Right, scale));
		m_contentSizeExpr.SetScalarParameter(L"padY", DipToPx(m_padding.Top + m_padding.Bottom, scale));
		m_contentOffsetExpr.SetScalarParameter(L"padL", DipToPx(m_padding.Left, scale));
		m_contentOffsetExpr.SetScalarParameter(L"padT", DipToPx(m_padding.Top, scale));
	}

	void Control::SyncVisualRecursive()
	{
		SyncVisual();
		// 位图物理尺寸随 DPI 变化，必须重画
		InvalidateRender();
		//通过 VisitChildren 遍历逻辑子控件
		VisitChildren([](Control &child) { child.SyncVisualRecursive(); });
	}

	void Control::SyncVisual()
	{
		if (!m_elementVisual)
		{
			return;
		}

		// 布局是 DIP，视觉树一律物理像素；根视觉不缩放，避免合成器对整棵树重采样
		const float scale = DpiScale();
		const float2 size{
			std::max(0.0f, DipToPx(m_bounds.Width, scale)),
			std::max(0.0f, DipToPx(m_bounds.Height, scale)) };
		const float2 pos{ DipToPx(m_bounds.X, scale), DipToPx(m_bounds.Y, scale) };
		const float3 center{ size.x * 0.5f, size.y * 0.5f, 0.0f };

		m_elementVisual.Size(size);
		m_elementVisual.Offset(float3{ pos.x, pos.y, 0.0f });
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

		if (ResolveStyleProperty(&PseudoStyle::clipToBounds, DefaultClipToBounds))
		{
			m_elementVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(0.0f, 0.0f, size.x, size.y));
		}
		else
		{
			m_elementVisual.Clip(nullptr);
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
		const float w = std::max(0.0f, DipToPx(m_bounds.Width, scale));
		const float h = std::max(0.0f, DipToPx(m_bounds.Height, scale));

		const Thickness borderThickness = ResolveStyleProperty(&PseudoStyle::borderThickness, DefaultBorderThickness);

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
		const float r = std::min(ResolveStyleProperty(&PseudoStyle::cornerRadius, DefaultCornerRadius) * scale, std::min(w, h) * 0.5f);
		m_chromeGeometry.CornerRadius(float2{ std::max(0.0f, r), std::max(0.0f, r) });

		m_chromeShape.StrokeThickness(t);
		m_backgroundBrush.Color(ResolveStyleProperty(&PseudoStyle::background, DefaultBackgroundColor));
		m_borderBrush.Color(ResolveStyleProperty(&PseudoStyle::borderColor, DefaultBorderColor));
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

		if (m_elementVisual)
		{
			m_elementVisual.IsVisible(value == gui::Visibility::Visible);
		}

		InvalidateMeasure();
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

		// Disabled 是样式层的一部分：禁用时让样式的 disabled 态接管。
		// 自绘内容的颜色变化由 OnPseudoClassChanged 钩子决定是否重画。
		SetPseudoClass(PseudoClass::Disabled, !value);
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
		// 样式只影响合成层属性，SyncVisual 即时生效，无需进入 Render。
		ApplyStyle();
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

		// 几何、裁剪、透明度和视觉效果都由同一份样式驱动。
		SyncVisual();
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
		MarkMeasureDirty(); // Measure 变了意味着 Arrange 结果也可能变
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
			return;
		}
		m_renderDirty = true;
		// 自身脏 → 祖先需要遍历到本控件，但祖先自己的 surface 不需要重画，
		// 因此只冒泡「子树脏」标记。
		if (m_parent)
		{
			m_parent->MarkRenderSubtreeDirty();
		}
	}

	void Control::MarkRenderSubtreeDirty()
	{
		if (m_renderSubtreeDirty)
		{
			return;
		}
		m_renderSubtreeDirty = true;
		if (m_parent)
		{
			m_parent->MarkRenderSubtreeDirty();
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
		// 原点是内容区左上角在根坐标系中的绝对坐标（与 m_contentVisual 的 padding 内缩一致）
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

		// 物理尺寸变了 → D2D 自绘内容 需要按新尺寸重画 和 Visual需要重新设置大小
		if (oldWidth != m_bounds.Width || oldHeight != m_bounds.Height)
		{
			SyncVisual();
			MarkRenderDirty();
		}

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
	// 两个独立标记：
	//   * m_renderDirty：本控件自己的 surface 需要重画
	//   * m_renderSubtreeDirty：后代有脏，需要遍历子元素
	// 子控件脏只会让祖先的「子树脏」置位，不会把祖先自身也标成需要重画，
	// 所以容器即使自己也有 surface 绘制，也能准确判断该不该执行 RenderOverride。
	//====================================================================

	void Control::Render()
	{
		// Arrange 期间的 SyncChrome 会用“属性值”重置画刷；重绘前再解析一次样式，
		// 保证当前伪类状态对应的颜色一定生效（自定义背景的派生色也在这里写回）。
		if (m_hasStyle)
		{
			return;
		}

		// 先清脏再绘制：绘制过程中新产生的失效会重新冒泡，留到下一帧。
		m_renderDirty = false;
		m_renderSubtreeDirty = false;

		if (drawSelf)
		{
			RenderOverride();     // 只画自己
		}
		if (renderChildren)
		{
			RenderChildren();     // 容器遍历脏子元素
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
