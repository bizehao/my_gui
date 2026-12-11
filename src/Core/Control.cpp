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

		YGAlign ToYogaAlign(gui::FlexAlign value) noexcept
		{
			switch (value)
			{
			case gui::FlexAlign::Start:        return YGAlignFlexStart;
			case gui::FlexAlign::End:          return YGAlignFlexEnd;
			case gui::FlexAlign::Center:       return YGAlignCenter;
			case gui::FlexAlign::Stretch:      return YGAlignStretch;
			case gui::FlexAlign::Baseline:     return YGAlignBaseline;
			case gui::FlexAlign::SpaceBetween: return YGAlignSpaceBetween;
			case gui::FlexAlign::SpaceAround:  return YGAlignSpaceAround;
			case gui::FlexAlign::SpaceEvenly:  return YGAlignSpaceEvenly;
			case gui::FlexAlign::Auto:
			default:                           return YGAlignAuto;
			}
		}

		/// 百分比归一化：非有限值视为“未设置”，其余夹到 0..100
		double NormalizePercent(double value) noexcept
		{
			return std::isfinite(value) ? std::clamp(value, 0.0, 100.0) : NaN;
		}

		YGPositionType ToYogaPositionType(gui::PositionType value) noexcept
		{
			switch (value)
			{
			case gui::PositionType::Absolute: return YGPositionTypeAbsolute;
			case gui::PositionType::Static:   return YGPositionTypeStatic;
			case gui::PositionType::Relative:
			default:                          return YGPositionTypeRelative;
			}
		}

		/// 单个内偏移写入 Yoga：有限值为 DIP，否则恢复 auto
		void ApplyInset(YGNodeRef node, YGEdge edge, double value)
		{
			if (std::isfinite(value))
			{
				YGNodeStyleSetPosition(node, edge, static_cast<float>(value));
			}
			else
			{
				YGNodeStyleSetPositionAuto(node, edge);
			}
		}

		/// 单个内偏移百分比写入 Yoga：有限值为 0..100，否则恢复 auto
		void ApplyInsetPercent(YGNodeRef node, YGEdge edge, double percent)
		{
			if (std::isfinite(percent))
			{
				YGNodeStyleSetPositionPercent(node, edge, static_cast<float>(std::clamp(percent, 0.0, 100.0)));
			}
			else
			{
				YGNodeStyleSetPositionAuto(node, edge);
			}
		}

		YGOverflow ToYogaOverflow(gui::Overflow value) noexcept
		{
			switch (value)
			{
			case gui::Overflow::Hidden: return YGOverflowHidden;
			case gui::Overflow::Scroll: return YGOverflowScroll;
			case gui::Overflow::Visible:
			default:                    return YGOverflowVisible;
			}
		}

		YGDirection ToYogaDirection(gui::Direction value) noexcept
		{
			switch (value)
			{
			case gui::Direction::LTR: return YGDirectionLTR;
			case gui::Direction::RTL: return YGDirectionRTL;
			case gui::Direction::Inherit:
			default:                  return YGDirectionInherit;
			}
		}

		YGBoxSizing ToYogaBoxSizing(gui::BoxSizing value) noexcept
		{
			return value == gui::BoxSizing::ContentBox ? YGBoxSizingContentBox : YGBoxSizingBorderBox;
		}

		YGDisplay ToYogaDisplay(gui::DisplayMode value) noexcept
		{
			switch (value)
			{
			case gui::DisplayMode::None:     return YGDisplayNone;
			case gui::DisplayMode::Contents: return YGDisplayContents;
			case gui::DisplayMode::Flex:
			default:                         return YGDisplayFlex;
			}
		}

	} // namespace

	//====================================================================
	// 生命周期
	//====================================================================

	Control::Control()
		: m_yogaNode(YGNodeNew())
	{
		// 每个控件从构造起就持有自己的 Yoga 节点：样式可随时写入，
		// 挂到父容器时直接插入整棵树，不再需要懒创建。
		YGNodeSetContext(m_yogaNode, this);
	}

	Control::~Control()
	{
		// Yoga 节点：容器在析构时已把子节点摘掉；这里只需释放自身。
		YGNodeFree(m_yogaNode);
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

		//叶子控件绑定 measure 回调（容器不绑定）
		if (!IsLayoutContainer())
		{
			YGNodeSetMeasureFunc(m_yogaNode, &Control::YogaMeasureCallback);
		}

		ApplyContainerFlex(m_yogaNode);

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

		// 窗口先于控件树销毁时，合成视觉可能已经被关闭；
		// 此时“从父视觉移除”已无意义，忽略 RO_E_CLOSED，避免析构期抛异常 terminate。
		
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
		MarkMeasureDirty();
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
	// Yoga 布局失效
	//
	// 脏标记不再沿 C++ 父链冒泡：YGNodeMarkDirty 会自己把祖先节点标脏，
	// 下一次 YGNodeCalculateLayout 只重算受影响的分支。
	//====================================================================

	void Control::MarkMeasureDirty()
	{
		// Yoga 只允许“带 measure 回调的叶子”手动标脏；
		// 容器由样式 setter 与子节点上传的脏标记负责。
		if (!IsLayoutContainer())
		{
			YGNodeMarkDirty(m_yogaNode);
		}
		if (m_uiHost)
		{
			m_uiHost->RequestLayout();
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

	//====================================================================
	// 测量与排列（全局 Yoga）
	//
	// 整棵控件树对应一棵 Yoga 树：容器把 flex 样式写进自己的节点，叶子通过
	// measure 回调返回内在尺寸，最后由根节点一次 YGNodeCalculateLayout 求解。
	// 原有 WinUI 风格的递归 Measure / Arrange 不再存在。
	//====================================================================

	Size Control::MeasureOverride(Size availableSize)
	{
		// 默认叶子没有内在尺寸，直接用约束（通常由 Width/Height 指定尺寸）
		return availableSize;
	}

	YGNodeRef Control::YogaNode() noexcept
	{
		return m_yogaNode;
	}

	YGSize Control::YogaMeasureCallback(YGNodeConstRef node,
	                                    float width, YGMeasureMode widthMode,
	                                    float height, YGMeasureMode heightMode)
	{
		auto* control = static_cast<Control*>(YGNodeGetContext(node));
		if (!control)
		{
			return YGSize{ 0.0f, 0.0f };
		}

		// Undefined 表示不限制（max-content 探测）
		const Size available{
			widthMode == YGMeasureModeUndefined ? static_cast<float>(PositiveInfinity) : width,
			heightMode == YGMeasureModeUndefined ? static_cast<float>(PositiveInfinity) : height };

		const Size content = control->MeasureOverride(available);
		const float w = (std::isfinite(content.Width) && content.Width > 0.0f) ? content.Width : 0.0f;
		const float h = (std::isfinite(content.Height) && content.Height > 0.0f) ? content.Height : 0.0f;
		return YGSize{ w, h };
	}

	void Control::RenderOverride()
	{
	}

	void Control::DispatchRender()
	{
	}

	void Control::ApplyLayout()
	{
		if (!YGNodeGetHasNewLayout(m_yogaNode))
		{
			return;
		}
		YGNodeSetHasNewLayout(m_yogaNode, false);

		m_border = Thickness{
				YGNodeLayoutGetBorder(m_yogaNode, YGEdge::YGEdgeLeft),
				YGNodeLayoutGetBorder(m_yogaNode, YGEdge::YGEdgeTop),
				YGNodeLayoutGetBorder(m_yogaNode, YGEdge::YGEdgeRight),
				YGNodeLayoutGetBorder(m_yogaNode, YGEdge::YGEdgeBottom)
		};
		m_padding = Thickness{
			YGNodeLayoutGetPadding(m_yogaNode, YGEdge::YGEdgeLeft),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdge::YGEdgeTop),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdge::YGEdgeRight),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdge::YGEdgeBottom)
		};
		m_margin = Thickness{
			YGNodeLayoutGetMargin(m_yogaNode, YGEdge::YGEdgeLeft),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdge::YGEdgeTop),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdge::YGEdgeRight),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdge::YGEdgeBottom)
		};


		// Yoga 的 left/top 相对父节点边框盒，且已包含父节点的 border + padding；
		// 本控件视觉挂在父内容视觉下，所以减掉这部分得到“相对父内容区”的坐标。
		float parentInsetX = 0.0f;
		float parentInsetY = 0.0f;

		if (m_parent)
		{
			parentInsetX = m_parent->m_border.Left + m_parent->m_padding.Left;
			parentInsetY = m_parent->m_border.Top + m_parent->m_padding.Top;
		}

		m_bounds = Rect{
			YGNodeLayoutGetLeft(m_yogaNode) - parentInsetX,
			YGNodeLayoutGetTop(m_yogaNode) - parentInsetY,
			YGNodeLayoutGetWidth(m_yogaNode),
			YGNodeLayoutGetHeight(m_yogaNode) };

		m_desiredSize = Size{
			m_bounds.Width + m_margin.Left + m_margin.Right,
			m_bounds.Height + m_margin.Top + m_margin.Bottom };

		//---------------- 同步视觉 ----------------
		const float scale = DpiScale();

		m_elementVisual.Size({ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) });
		m_elementVisual.Offset(float3{
			DipToPx(m_bounds.X + m_layoutTranslation.X, scale),
			DipToPx(m_bounds.Y + m_layoutTranslation.Y, scale),
			0.0f });
		m_elementVisual.CenterPoint(float3{ m_elementVisual.Size().x * 0.5f, m_elementVisual.Size().y * 0.5f, 0.0f });

		// 描边以几何路径为中心线：路径偏移半个线宽，长度也只收半个线宽，
		// 这样描边外沿正好对齐控件边界（此前多减了一整个线宽，右边 / 下边会向内缩进一整条边框）
		m_chromeGeometry.Offset({ DipToPx(m_border.Left * 0.5f, scale), DipToPx(m_border.Top * 0.5f, scale)});
		m_chromeGeometry.Size({
			DipToPx(m_bounds.Width - m_border.Left * 0.5f - m_border.Right * 0.5f, scale),
			DipToPx(m_bounds.Height - m_border.Top * 0.5f - m_border.Bottom * 0.5f, scale) });

		m_contentVisual.Offset({
			DipToPx(m_padding.Left + m_border.Left, scale),
			DipToPx(m_padding.Top + m_border.Top, scale),
			0.0f });
		const float contentWidth = m_bounds.Width - m_padding.Left - m_padding.Right - m_border.Left - m_border.Right;
		const float contentHeight = m_bounds.Height - m_padding.Top - m_padding.Bottom - m_border.Top - m_border.Bottom;
		m_contentVisual.Size({
			DipToPx(contentWidth, scale),
			DipToPx(contentHeight, scale) });

		SyncClip();
		SyncCornerRadius();
		SyncVisualEffectsOverride();

		MarkRenderDirty();
		OnContentSizeChanged(Size{ contentWidth, contentHeight });

		//---------------- 递归子节点 ----------------
		const size_t childCount = YGNodeGetChildCount(m_yogaNode);
		for (size_t i = 0; i < childCount; ++i)
		{
			auto* child = static_cast<Control*>(YGNodeGetContext(YGNodeGetChild(m_yogaNode, i)));
			if (child)
			{
				child->ApplyLayout();
			}
		}

		// 子节点几何已就绪，容器可以据此更新自身派生状态
		OnLayoutApplied();
	}

	void Control::SetLayoutTranslation(Point value)
	{
		if (m_layoutTranslation.X == value.X && m_layoutTranslation.Y == value.Y)
		{
			return;
		}
		m_layoutTranslation = value;
		if (m_elementVisual)
		{
			const float scale = DpiScale();
			m_elementVisual.Offset(float3{
				DipToPx(m_bounds.X + value.X, scale),
				DipToPx(m_bounds.Y + value.Y, scale), 0.0f });
		}
	}

	//====================================================================
	// Flex 子项属性（依赖属性）
	//====================================================================

	const DependencyProperty& Control::FlexGrowProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"FlexGrow", 0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetFlexGrow(control.m_yogaNode, control.FlexGrow());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::FlexShrinkProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"FlexShrink", 0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetFlexShrink(control.m_yogaNode, control.FlexShrink());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::FlexBasisProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"FlexBasis", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (std::isfinite(control.FlexBasis()))
				{
					YGNodeStyleSetFlexBasis(control.m_yogaNode, static_cast<float>(control.FlexBasis()));
				}
				else
				{
					YGNodeStyleSetFlexBasisAuto(control.m_yogaNode);
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::AlignSelfProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::FlexAlign, Control>(
			L"AlignSelf", gui::FlexAlign::Auto, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetAlignSelf(control.m_yogaNode, ToYogaAlign(control.AlignSelf()));
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::FlexGrow(float value)
	{
		SetValue(FlexGrowProperty(), value);
	}
	float Control::FlexGrow() const { return GetValue<float>(FlexGrowProperty()); }

	void Control::FlexShrink(float value)
	{
		SetValue(FlexShrinkProperty(), value);
	}
	float Control::FlexShrink() const { return GetValue<float>(FlexShrinkProperty()); }

	void Control::FlexBasis(double value)
	{
		SetValue(FlexBasisProperty(), value);
	}
	double Control::FlexBasis() const { return GetValue<double>(FlexBasisProperty()); }

	const DependencyProperty& Control::FlexBasisPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"FlexBasisPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (std::isfinite(control.FlexBasisPercent()))
				{
					YGNodeStyleSetFlexBasisPercent(control.m_yogaNode,
						static_cast<float>(std::clamp(control.FlexBasisPercent(), 0.0, 100.0)));
				}
				else
				{
					YGNodeStyleSetFlexBasisAuto(control.m_yogaNode);
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::FlexBasisPercent(double percent)
	{
		SetValue(FlexBasisPercentProperty(), NormalizePercent(percent));
	}
	double Control::FlexBasisPercent() const { return GetValue<double>(FlexBasisPercentProperty()); }

	void Control::AlignSelf(gui::FlexAlign value)
	{
		SetValue(AlignSelfProperty(), value);
	}
	gui::FlexAlign Control::AlignSelf() const { return GetValue<gui::FlexAlign>(AlignSelfProperty()); }

	//====================================================================
	// 定位
	//====================================================================

	const DependencyProperty& Control::PositionProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::PositionType, Control>(
			L"Position", gui::PositionType::Relative, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetPositionType(control.m_yogaNode, ToYogaPositionType(control.Position()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::TopProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Top", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInset(control.m_yogaNode, YGEdgeTop, control.Top());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::RightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Right", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInset(control.m_yogaNode, YGEdgeRight, control.Right());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::BottomProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Bottom", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInset(control.m_yogaNode, YGEdgeBottom, control.Bottom());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::LeftProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Left", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInset(control.m_yogaNode, YGEdgeLeft, control.Left());
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::Position(gui::PositionType value)
	{
		SetValue(PositionProperty(), value);
	}
	gui::PositionType Control::Position() const { return GetValue<gui::PositionType>(PositionProperty()); }

	void Control::Top(double value) { SetValue(TopProperty(), value); }
	double Control::Top() const { return GetValue<double>(TopProperty()); }
	void Control::Right(double value) { SetValue(RightProperty(), value); }
	double Control::Right() const { return GetValue<double>(RightProperty()); }
	void Control::Bottom(double value) { SetValue(BottomProperty(), value); }
	double Control::Bottom() const { return GetValue<double>(BottomProperty()); }
	void Control::Left(double value) { SetValue(LeftProperty(), value); }
	double Control::Left() const { return GetValue<double>(LeftProperty()); }

	const DependencyProperty& Control::TopPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"TopPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInsetPercent(control.m_yogaNode, YGEdgeTop, control.TopPercent());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::RightPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"RightPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInsetPercent(control.m_yogaNode, YGEdgeRight, control.RightPercent());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::BottomPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"BottomPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInsetPercent(control.m_yogaNode, YGEdgeBottom, control.BottomPercent());
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::LeftPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"LeftPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				ApplyInsetPercent(control.m_yogaNode, YGEdgeLeft, control.LeftPercent());
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::TopPercent(double percent) { SetValue(TopPercentProperty(), NormalizePercent(percent)); }
	double Control::TopPercent() const { return GetValue<double>(TopPercentProperty()); }
	void Control::RightPercent(double percent) { SetValue(RightPercentProperty(), NormalizePercent(percent)); }
	double Control::RightPercent() const { return GetValue<double>(RightPercentProperty()); }
	void Control::BottomPercent(double percent) { SetValue(BottomPercentProperty(), NormalizePercent(percent)); }
	double Control::BottomPercent() const { return GetValue<double>(BottomPercentProperty()); }
	void Control::LeftPercent(double percent) { SetValue(LeftPercentProperty(), NormalizePercent(percent)); }
	double Control::LeftPercent() const { return GetValue<double>(LeftPercentProperty()); }

	//====================================================================
	// 坐标转换（沿父链实时计算，不缓存根坐标）
	//====================================================================

	Point Control::PointToRoot(Point local) const
	{
		Point origin = local;
		for (const Control* c = this; c != nullptr; c = c->m_parent)
		{
			// 本控件相对父内容区的偏移（含滚动容器施加的视觉平移）
			origin.X += static_cast<float>(c->m_bounds.X + c->m_layoutTranslation.X);
			origin.Y += static_cast<float>(c->m_bounds.Y + c->m_layoutTranslation.Y);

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
		// args.Position 已是本控件本地坐标；离开边界时由宿主补发一次 move 来清除悬停态。
		// 右 / 下边界取开区间：相邻兄弟控件共用边界线，两侧都算“在内”会让
		// 旧控件收到补发的 move 后仍保持 hover，出现两个控件同时高亮
		const bool inside = args.Position.X >= 0.0f && args.Position.Y >= 0.0f &&
			args.Position.X < static_cast<float>(m_bounds.Width) &&
			args.Position.Y < static_cast<float>(m_bounds.Height);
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

	const DependencyProperty& Control::WidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Width",
			NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const double width = control.Width();
				if (width > 0.0 && std::isfinite(width))
				{
					YGNodeStyleSetWidth(control.m_yogaNode, static_cast<float>(width));
				}
				else
				{
					YGNodeStyleSetWidthAuto(control.m_yogaNode);
				}
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::HeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"Height",
			NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const double height = control.Height();
				if (height > 0.0 && std::isfinite(height))
				{
					YGNodeStyleSetHeight(control.m_yogaNode, static_cast<float>(height));
				}
				else
				{
					YGNodeStyleSetHeightAuto(control.m_yogaNode);
				}
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::MinWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinWidth",
			0.0, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMinWidth(control.m_yogaNode, static_cast<float>(control.MinWidth()));
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::MinHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinHeight",
			0.0, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMinHeight(control.m_yogaNode, static_cast<float>(control.MinHeight()));
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::MaxWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxWidth",
			PositiveInfinity, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const double maxWidth = control.MaxWidth();
				YGNodeStyleSetMaxWidth(control.m_yogaNode,
					std::isfinite(maxWidth) ? static_cast<float>(maxWidth) : YGUndefined);
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::MaxHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxHeight",
			PositiveInfinity, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const double maxHeight = control.MaxHeight();
				YGNodeStyleSetMaxHeight(control.m_yogaNode,
					std::isfinite(maxHeight) ? static_cast<float>(maxHeight) : YGUndefined);
				control.InvalidateMeasure();
				});
		return p;
	}

	void Control::Width(double value) { SetValue(WidthProperty(), value); }
	double Control::Width() const { return GetValue<double>(WidthProperty()); }

	void Control::Height(double value) { SetValue(HeightProperty(), value); }
	double Control::Height() const { return GetValue<double>(HeightProperty()); }

	void Control::MinWidth(double value) { SetValue(MinWidthProperty(), value); }
	double Control::MinWidth() const { return GetValue<double>(MinWidthProperty()); }

	void Control::MinHeight(double value) { SetValue(MinHeightProperty(), value); }
	double Control::MinHeight() const { return GetValue<double>(MinHeightProperty()); }

	void Control::MaxWidth(double value) { SetValue(MaxWidthProperty(), value); }
	double Control::MaxWidth() const { return GetValue<double>(MaxWidthProperty()); }

	void Control::MaxHeight(double value) { SetValue(MaxHeightProperty(), value); }
	double Control::MaxHeight() const { return GetValue<double>(MaxHeightProperty()); }

	// 百分比尺寸与宽高比同样注册为依赖属性（NaN 表示未设置），
	// 与像素尺寸共用同一套失效逻辑。

	const DependencyProperty& Control::WidthPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"WidthPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetWidthPercent(control.m_yogaNode, static_cast<float>(control.WidthPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::HeightPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"HeightPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetHeightPercent(control.m_yogaNode, static_cast<float>(control.HeightPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MinWidthPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinWidthPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMinWidthPercent(control.m_yogaNode, static_cast<float>(control.MinWidthPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MinHeightPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinHeightPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMinHeightPercent(control.m_yogaNode, static_cast<float>(control.MinHeightPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MaxWidthPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxWidthPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMaxWidthPercent(control.m_yogaNode, static_cast<float>(control.MaxWidthPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MaxHeightPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxHeightPercent", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetMaxHeightPercent(control.m_yogaNode, static_cast<float>(control.MaxHeightPercent()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::AspectRatioProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"AspectRatio", NaN, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const double ratio = control.AspectRatio();
				YGNodeStyleSetAspectRatio(control.m_yogaNode,
					std::isfinite(ratio) ? static_cast<float>(ratio) : YGUndefined);
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::WidthPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = WidthPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(WidthPercentProperty(), value);
	}
	double Control::WidthPercent() const { return GetValue<double>(WidthPercentProperty()); }

	void Control::HeightPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = HeightPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(HeightPercentProperty(), value);
	}
	double Control::HeightPercent() const { return GetValue<double>(HeightPercentProperty()); }

	void Control::MinWidthPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = MinWidthPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(MinWidthPercentProperty(), value);
	}
	double Control::MinWidthPercent() const { return GetValue<double>(MinWidthPercentProperty()); }

	void Control::MinHeightPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = MinHeightPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(MinHeightPercentProperty(), value);
	}
	double Control::MinHeightPercent() const { return GetValue<double>(MinHeightPercentProperty()); }

	void Control::MaxWidthPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = MaxWidthPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(MaxWidthPercentProperty(), value);
	}
	double Control::MaxWidthPercent() const { return GetValue<double>(MaxWidthPercentProperty()); }

	void Control::MaxHeightPercent(double percent)
	{
		const double value = NormalizePercent(percent);
		const double current = MaxHeightPercent();
		if ((std::isnan(current) && std::isnan(value)) || current == value) return;
		SetValue(MaxHeightPercentProperty(), value);
	}
	double Control::MaxHeightPercent() const { return GetValue<double>(MaxHeightPercentProperty()); }

	void Control::AspectRatio(double value)
	{
		const double ratio = (std::isfinite(value) && value > 0.0) ? value : NaN;
		const double current = AspectRatio();
		if ((std::isnan(current) && std::isnan(ratio)) || current == ratio) return;
		SetValue(AspectRatioProperty(), ratio);
	}
	double Control::AspectRatio() const { return GetValue<double>(AspectRatioProperty()); }

	//==================== 外边距 ====================

	const DependencyProperty& Control::MarginProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"Margin",
			Thickness{}, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const Thickness margin = control.Margin();
				YGNodeStyleSetMargin(control.m_yogaNode, YGEdgeLeft, margin.Left);
				YGNodeStyleSetMargin(control.m_yogaNode, YGEdgeTop, margin.Top);
				YGNodeStyleSetMargin(control.m_yogaNode, YGEdgeRight, margin.Right);
				YGNodeStyleSetMargin(control.m_yogaNode, YGEdgeBottom, margin.Bottom);
				control.InvalidateMeasure();
				});
		return p;
	}


	void Control::Margin(Thickness value) { SetValue(MarginProperty(), value); }
	Thickness Control::Margin() const { return GetValue<Thickness>(MarginProperty()); }

	const DependencyProperty& Control::MarginPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"MarginPercent",
			Thickness{}, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const Thickness margin = control.MarginPercent();
				YGNodeStyleSetMarginPercent(control.m_yogaNode, YGEdgeLeft, margin.Left);
				YGNodeStyleSetMarginPercent(control.m_yogaNode, YGEdgeTop, margin.Top);
				YGNodeStyleSetMarginPercent(control.m_yogaNode, YGEdgeRight, margin.Right);
				YGNodeStyleSetMarginPercent(control.m_yogaNode, YGEdgeBottom, margin.Bottom);
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::MarginPercent(gui::Thickness value) { SetValue(MarginPercentProperty(), value); }
	gui::Thickness Control::MarginPercent() const { return GetValue<Thickness>(MarginPercentProperty()); }

	void Control::MarginLeft(float value)
	{
		Thickness margin = Margin();
		if (margin.Left == value) return;
		margin.Left = value;
		Margin(margin);
	}
	float Control::MarginLeft() const { return Margin().Left; }

	void Control::MarginTop(float value)
	{
		Thickness margin = Margin();
		if (margin.Top == value) return;
		margin.Top = value;
		Margin(margin);
	}
	float Control::MarginTop() const { return Margin().Top; }

	void Control::MarginRight(float value)
	{
		Thickness margin = Margin();
		if (margin.Right == value) return;
		margin.Right = value;
		Margin(margin);
	}
	float Control::MarginRight() const { return Margin().Right; }

	void Control::MarginBottom(float value)
	{
		Thickness margin = Margin();
		if (margin.Bottom == value) return;
		margin.Bottom = value;
		Margin(margin);
	}
	float Control::MarginBottom() const { return Margin().Bottom; }

	void Control::MarginHorizontal(float value)
	{
		Thickness margin = Margin();
		if (margin.Left == value && margin.Right == value) return;
		margin.Left = value;
		margin.Right = value;
		Margin(margin);
	}

	void Control::MarginVertical(float value)
	{
		Thickness margin = Margin();
		if (margin.Top == value && margin.Bottom == value) return;
		margin.Top = value;
		margin.Bottom = value;
		Margin(margin);
	}

	void Control::MarginLeftAuto() { YGNodeStyleSetMarginAuto(m_yogaNode, YGEdgeLeft); InvalidateMeasure(); }
	void Control::MarginTopAuto() { YGNodeStyleSetMarginAuto(m_yogaNode, YGEdgeTop); InvalidateMeasure(); }
	void Control::MarginRightAuto() { YGNodeStyleSetMarginAuto(m_yogaNode, YGEdgeRight); InvalidateMeasure(); }
	void Control::MarginBottomAuto() { YGNodeStyleSetMarginAuto(m_yogaNode, YGEdgeBottom); InvalidateMeasure(); }

	bool Control::MarginLeftIsAuto() const { return YGNodeStyleGetMargin(m_yogaNode, YGEdgeLeft).unit == YGUnitAuto; }
	bool Control::MarginTopIsAuto() const { return YGNodeStyleGetMargin(m_yogaNode, YGEdgeTop).unit == YGUnitAuto; }
	bool Control::MarginRightIsAuto() const { return YGNodeStyleGetMargin(m_yogaNode, YGEdgeRight).unit == YGUnitAuto; }
	bool Control::MarginBottomIsAuto() const { return YGNodeStyleGetMargin(m_yogaNode, YGEdgeBottom).unit == YGUnitAuto; }

	//==================== 视觉样式 ====================

	const DependencyProperty& Control::VisibilityProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Visibility, Control>(
			L"Visibility",
			gui::Visibility::Visible, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetDisplay(control.m_yogaNode,
					control.Visibility() == gui::Visibility::Visible ? YGDisplayFlex : YGDisplayNone);
				control.InvalidateMeasure();
				if (control.IsAttached())
				{
					control.m_elementVisual.IsVisible(control.Visibility() == gui::Visibility::Visible);
				}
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

	const DependencyProperty& Control::OverflowProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Overflow, Control>(
			L"Overflow",
			gui::Overflow::Visible, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const gui::Overflow overflow = control.Overflow();
				YGNodeStyleSetOverflow(control.m_yogaNode, ToYogaOverflow(overflow));
				control.InvalidateMeasure();

				// 视觉裁剪跟随 overflow：Hidden / Scroll 裁掉溢出的子元素，Visible 放开
				control.ClipToBounds(overflow != gui::Overflow::Visible);
			});
		return p;
	}

	const DependencyProperty& Control::ZIndexProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<int, Control>(
			L"ZIndex",
			0, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				// 纯视觉 / 命中顺序属性，不触发布局；由父容器重排叠放
				if (control.m_parent)
				{
					control.m_parent->OnChildZIndexChanged(control);
				}
			});
		return p;
	}

	void Control::Overflow(gui::Overflow value) { SetValue(OverflowProperty(), value); }
	gui::Overflow Control::Overflow() const { return GetValue<gui::Overflow>(OverflowProperty()); }

	void Control::ZIndex(int value) { SetValue(ZIndexProperty(), value); }
	int Control::ZIndex() const { return GetValue<int>(ZIndexProperty()); }

	const DependencyProperty& Control::DirectionProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Direction, Control>(
			L"Direction",
			gui::Direction::Inherit, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetDirection(control.m_yogaNode, ToYogaDirection(control.Direction()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::BoxSizingProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::BoxSizing, Control>(
			L"BoxSizing",
			gui::BoxSizing::BorderBox, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetBoxSizing(control.m_yogaNode, ToYogaBoxSizing(control.BoxSizing()));
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::DisplayProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::DisplayMode, Control>(
			L"Display",
			gui::DisplayMode::Flex, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const gui::DisplayMode display = control.Display();
				YGNodeStyleSetDisplay(control.m_yogaNode, ToYogaDisplay(display));
				control.InvalidateMeasure();
				// None 时整体不可见；Contents 仍需保留自身视觉容器以承载子节点
				if (display == gui::DisplayMode::None && control.m_elementVisual)
				{
					control.m_elementVisual.IsVisible(false);
				}
				else if (control.m_elementVisual)
				{
					control.m_elementVisual.IsVisible(control.Visibility() == gui::Visibility::Visible);
				}
			});
		return p;
	}

	void Control::Direction(gui::Direction value) { SetValue(DirectionProperty(), value); }
	gui::Direction Control::Direction() const { return GetValue<gui::Direction>(DirectionProperty()); }

	void Control::BoxSizing(gui::BoxSizing value) { SetValue(BoxSizingProperty(), value); }
	gui::BoxSizing Control::BoxSizing() const { return GetValue<gui::BoxSizing>(BoxSizingProperty()); }

	void Control::Display(gui::DisplayMode value) { SetValue(DisplayProperty(), value); }
	gui::DisplayMode Control::Display() const { return GetValue<gui::DisplayMode>(DisplayProperty()); }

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
				// Yoga 默认 border-box：width 含 padding + border，与 WinUI 的元素尺寸语义一致。
				const Thickness padding = control.Padding();
				YGNodeStyleSetPadding(control.m_yogaNode, YGEdgeLeft, padding.Left);
				YGNodeStyleSetPadding(control.m_yogaNode, YGEdgeTop, padding.Top);
				YGNodeStyleSetPadding(control.m_yogaNode, YGEdgeRight, padding.Right);
				YGNodeStyleSetPadding(control.m_yogaNode, YGEdgeBottom, padding.Bottom);
				control.InvalidateMeasure();
				});
		return p;
	}

	const DependencyProperty& Control::PaddingPercentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"PaddingPercent",
			Thickness{}, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const Thickness padding = control.PaddingPercent();
				YGNodeStyleSetPaddingPercent(control.m_yogaNode, YGEdgeLeft, padding.Left);
				YGNodeStyleSetPaddingPercent(control.m_yogaNode, YGEdgeTop, padding.Top);
				YGNodeStyleSetPaddingPercent(control.m_yogaNode, YGEdgeRight, padding.Right);
				YGNodeStyleSetPaddingPercent(control.m_yogaNode, YGEdgeBottom, padding.Bottom);
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::PaddingPercent(gui::Thickness value) { SetValue(PaddingPercentProperty(), value); }
	gui::Thickness Control::PaddingPercent() const { return GetValue<Thickness>(PaddingPercentProperty()); }

	const DependencyProperty& Control::BorderThicknessProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"BorderThickness",
			0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const float border = control.BorderThickness();
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeLeft, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeTop, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeRight, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeBottom, border);
				control.InvalidateMeasure();

				if (!control.IsAttached())
				{
					return;
				}

				// 视觉 StrokeThickness 跟随 border 厚度
				const float scale = control.DpiScale();
				const float bt = border * scale;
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
