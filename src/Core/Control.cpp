#include "gui/Core/Control.h"

// IVector<T>::Append 的定义在 Collections.h 里；Composition 头只带了声明，
// 不显式包含会在调用处触发 C3779（auto 返回类型未定义）
#include <winrt/Windows.Foundation.Collections.h>

#include <winrt/Windows.Foundation.Numerics.h>
#include <format>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <typeinfo>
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

		YGEdge ToYogaEdge(gui::Edge edge) noexcept
		{
			switch (edge)
			{
			case gui::Edge::Top:    return YGEdgeTop;
			case gui::Edge::Right:  return YGEdgeRight;
			case gui::Edge::Bottom: return YGEdgeBottom;
			case gui::Edge::Left:
			default:                return YGEdgeLeft;
			}
		}

		/// 单边外边距写入 Yoga：Point 像素 / Percent 百分比 / Auto 自动
		void ApplyMarginEdge(YGNodeRef node, gui::Edge edge, const gui::DimensionValue& value) noexcept
		{
			const YGEdge ygEdge = ToYogaEdge(edge);
			switch (value.Type())
			{
			case gui::DimensionValue::Unit::Point:
				YGNodeStyleSetMargin(node, ygEdge, value.Value());
				break;
			case gui::DimensionValue::Unit::Percent:
				YGNodeStyleSetMarginPercent(node, ygEdge, value.Value());
				break;
			case gui::DimensionValue::Unit::Auto:
			default:
				YGNodeStyleSetMarginAuto(node, ygEdge);
				break;
			}
		}

		/// 单边内边距写入 Yoga：LengthValue 只有像素 / 百分比两态
		void ApplyPaddingEdge(YGNodeRef node, gui::Edge edge, const gui::LengthValue& value) noexcept
		{
			const YGEdge ygEdge = ToYogaEdge(edge);
			if (value.IsPercent())
			{
				YGNodeStyleSetPaddingPercent(node, ygEdge, value.Value());
			}
			else
			{
				YGNodeStyleSetPadding(node, ygEdge, value.Value());
			}
		}

		/// 单边内偏移写入 Yoga：Point 像素 / Percent 百分比 / Auto 不参与定位
		void ApplyInsetEdge(YGNodeRef node, gui::Edge edge, const gui::DimensionValue& value) noexcept
		{
			const YGEdge ygEdge = ToYogaEdge(edge);
			switch (value.Type())
			{
			case gui::DimensionValue::Unit::Point:
				YGNodeStyleSetPosition(node, ygEdge, value.Value());
				break;
			case gui::DimensionValue::Unit::Percent:
				YGNodeStyleSetPositionPercent(node, ygEdge, std::clamp(value.Value(), 0.0f, 100.0f));
				break;
			case gui::DimensionValue::Unit::Auto:
			default:
				YGNodeStyleSetPositionAuto(node, ygEdge);
				break;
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

		ApplyStyle();

		// 新挂载 / 摘除后重挂：视觉与 surface 都是新建的，整棵树都必须重画。
		// 这里逐个节点标脏（每个节点都会走 Attach），不依赖「布局恰好发生」兜底
		MarkRenderDirty();
	}

	void Control::Detach()
	{
		if (!IsAttached())
		{
			return; // 没有挂载过 直接返回
		}

		// 先让宿主清掉指向本子树的裸指针缓存（悬停 / 按下 / 键盘目标）：
		// 控件可能随后被销毁（例如虚拟列表回收滚出视口的行），
		// 宿主若还留着指针，下一次鼠标移动就会解引用已释放的对象
		m_uiHost->OnControlDetached(*this);

		// 然后让子类/容器清理（Panel 会递归摘下自己的子元素）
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
		m_debugHighlightVisual = nullptr;
		m_debugHighlightOn = false;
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
	// 调试高亮
	//====================================================================


	void Control::SetDebugHighlight(bool on)
	{
		if (m_debugHighlightOn == on)
		{
			return;
		}
		m_debugHighlightOn = on;

		if (!m_elementVisual)
		{
			// 未挂载：视觉尚未创建；Attach 后由宿主重新驱动
			return;
		}

		if (on)
		{
			auto compositor = m_elementVisual.Compositor();
			if (!m_debugHighlightVisual)
			{
				m_debugHighlightVisual = compositor.CreateSpriteVisual();
				// 跟随元素尺寸自动缩放，覆盖整块元素边界
				m_debugHighlightVisual.RelativeSizeAdjustment({ 1.0f, 1.0f });
				m_debugHighlightVisual.Brush(compositor.CreateColorBrush(
					Color{ 0x55, 0xFF, 0x00, 0x00 })); // 半透明红
			}
			// 插到最上层：盖在 contentVisual 之上；合成视觉不参与命中测试
			m_elementVisual.Children().InsertAtTop(m_debugHighlightVisual);
			m_debugHighlightVisual.IsVisible(true);
		}
		else if (m_debugHighlightVisual)
		{
			if (const Visual parent = m_debugHighlightVisual.Parent())
			{
				parent.as<ContainerVisual>().Children().Remove(m_debugHighlightVisual);
			}
		}
	}

	//====================================================================
	// 调试属性摘要（供调试检视窗口显示）
	//====================================================================

	namespace
	{
		std::wstring DbgFmt(double v)
		{
			if (std::isnan(v)) return L"NaN";
			if (std::isinf(v)) return v > 0 ? L"+Inf" : L"-Inf";
			std::wostringstream os;
			os << std::fixed << std::setprecision(2) << v;
			std::wstring s = os.str();
			if (s.find(L'.') != std::wstring::npos)
			{
				s.erase(s.find_last_not_of(L'0') + 1);
				if (!s.empty() && s.back() == L'.') s.pop_back();
			}
			return s;
		}

		std::wstring DbgDim(const DimensionValue& v)
		{
			if (v.IsAuto()) return L"Auto";
			std::wstring s = DbgFmt(v.Value());
			if (v.IsPercent()) s += L"%";
			return s;
		}

		std::wstring DbgDimThk(const DimensionThickness& t)
		{
			return L"[" + DbgDim(t[Edge::Left]) + L", " + DbgDim(t[Edge::Top]) + L", "
				+ DbgDim(t[Edge::Right]) + L", " + DbgDim(t[Edge::Bottom]) + L"]";
		}

		std::wstring DbgLen(const LengthValue& v)
		{
			std::wstring s = DbgFmt(v.Value());
			if (v.IsPercent()) s += L"%";
			return s;
		}

		std::wstring DbgLenThk(const LengthThickness& t)
		{
			return L"[" + DbgLen(t[Edge::Left]) + L", " + DbgLen(t[Edge::Top]) + L", "
				+ DbgLen(t[Edge::Right]) + L", " + DbgLen(t[Edge::Bottom]) + L"]";
		}

		std::wstring DbgBool(bool v) { return v ? L"true" : L"false"; }

		std::wstring DbgPseudo(PseudoClass pc)
		{
			if (pc == PseudoClass::None) return L"None";
			std::wstring s;
			if (PseudoClassContains(pc, PseudoClass::Disabled)) s += L"Disabled ";
			if (PseudoClassContains(pc, PseudoClass::Pressed)) s += L"Pressed ";
			if (PseudoClassContains(pc, PseudoClass::PointerOver)) s += L"PointerOver ";
			if (!s.empty()) s.pop_back();
			return s;
		}

		std::wstring DbgVisibility(Visibility v)
		{
			return v == Visibility::Visible ? L"Visible" : L"Collapsed";
		}

		std::wstring DbgPosition(PositionType p)
		{
			switch (p)
			{
			case PositionType::Absolute: return L"Absolute";
			case PositionType::Static: return L"Static";
			case PositionType::Relative:
			default: return L"Relative";
			}
		}

		std::wstring DbgAlign(FlexAlign a)
		{
			switch (a)
			{
			case FlexAlign::Auto: return L"Auto";
			case FlexAlign::Start: return L"Start";
			case FlexAlign::End: return L"End";
			case FlexAlign::Center: return L"Center";
			case FlexAlign::Stretch: return L"Stretch";
			case FlexAlign::Baseline: return L"Baseline";
			case FlexAlign::SpaceBetween: return L"SpaceBetween";
			case FlexAlign::SpaceAround: return L"SpaceAround";
			case FlexAlign::SpaceEvenly: return L"SpaceEvenly";
			default: return L"?";
			}
		}

		std::wstring DbgTypeName(const Control& c)
		{
			const std::string raw = typeid(c).name();
			std::wstring s(raw.begin(), raw.end());
			const wchar_t* prefixes[] = { L"class ", L"struct ", L"enum " };
			for (const wchar_t* p : prefixes)
			{
				const std::wstring pf(p);
				if (s.size() >= pf.size() && s.compare(0, pf.size(), pf) == 0)
				{
					s.erase(0, pf.size());
					break;
				}
			}
			return s;
		}
	} // namespace

	std::wstring Control::DebugInfo() const
	{
		std::wstring text;
		text.reserve(1024);

		text += L"Type: " + DbgTypeName(*this) + L"\n";
		const std::wstring name = Name();
		if (!name.empty())
		{
			text += L"Name: " + name + L"\n";
		}

		text += L"\n--- Layout ---\n";
		text += L"ActualSize:   " + DbgFmt(ActualWidth()) + L" x " + DbgFmt(ActualHeight()) + L"\n";
		text += L"ActualOffset: " + DbgFmt(ActualOffset().X) + L", " + DbgFmt(ActualOffset().Y) + L"\n";
		text += L"DesiredSize:  " + DbgFmt(DesiredSize().Width) + L" x " + DbgFmt(DesiredSize().Height) + L"\n";
		const Size cs = ContentSize();
		text += L"ContentSize:  " + DbgFmt(cs.Width) + L" x " + DbgFmt(cs.Height) + L"\n";

		text += L"\n--- State ---\n";
		text += L"PseudoClasses:    " + DbgPseudo(PseudoClasses()) + L"\n";
		text += L"Visibility:       " + DbgVisibility(Visibility()) + L"\n";
		text += L"IsEnabled:        " + DbgBool(IsEnabled()) + L"\n";
		text += L"IsHitTestVisible: " + DbgBool(IsHitTestVisible()) + L"\n";

		text += L"\n--- Box ---\n";
		text += L"Margin:          " + DbgDimThk(Margin()) + L"\n";
		text += L"Padding:         " + DbgLenThk(Padding()) + L"\n";
		text += L"BorderThickness: " + DbgFmt(BorderThickness()) + L"\n";
		text += L"CornerRadius:    " + DbgFmt(CornerRadius()) + L"\n";
		text += L"ClipToBounds:    " + DbgBool(ClipToBounds()) + L"\n";

		text += L"\n--- Flex ---\n";
		text += L"Position:   " + DbgPosition(Position()) + L"\n";
		text += L"FlexGrow:   " + DbgFmt(FlexGrow()) + L"\n";
		text += L"FlexShrink: " + DbgFmt(FlexShrink()) + L"\n";
		text += L"FlexBasis:  " + DbgDim(FlexBasis()) + L"\n";
		text += L"AlignSelf:  " + DbgAlign(AlignSelf()) + L"\n";

		text += L"\n--- Local Properties ---\n";
		text += DebugProperties();

		return text;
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
		m_uiHost->RequestLayout();
	}

	void Control::InvalidateRender()
	{
		if (!IsAttached())
		{
			return;
		}

		MarkRenderDirty();
		m_uiHost->RequestRender();
	}

	void Control::VisitTree(const VisitTreeFun& visitor)
	{
		visitor(*this);
	}

	void Control::OnPrepareLayout()
	{
		// 默认无派生样式；容器（Panel / ScrollView / Card）override 这里，
		// 把 flex 方向、对齐、overflow 等状态同步到 Yoga 节点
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

		const Rect oldBounds = m_bounds;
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
			DipToPx(m_bounds.X + m_scrollOffset.X, scale),
			DipToPx(m_bounds.Y + m_scrollOffset.Y, scale),
			0.0f });
		m_elementVisual.CenterPoint(float3{ m_elementVisual.Size().x * 0.5f, m_elementVisual.Size().y * 0.5f, 0.0f });

		// 描边以几何路径为中心线：路径偏移半个线宽，长度也只收半个线宽，
		// 这样描边外沿正好对齐控件边界（此前多减了一整个线宽，右边 / 下边会向内缩进一整条边框）
		m_chromeGeometry.Offset({ DipToPx(m_border.Left * 0.5f, scale), DipToPx(m_border.Top * 0.5f, scale) });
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

		// 只有尺寸变化才需要重建绘制位图：位置变化由视觉 Offset 覆盖即可，
		// 否则任何一次布局都会让整棵树标脏重画（布局与渲染强耦合）
		if (oldBounds.Width != m_bounds.Width || oldBounds.Height != m_bounds.Height)
		{
			MarkRenderDirty();
		}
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

	void Control::Scroll(Point offset)
	{
		if (m_scrollOffset.X == offset.X && m_scrollOffset.Y == offset.Y)
		{
			return;
		}
		m_scrollOffset = offset;
		if (m_elementVisual)
		{
			const float scale = DpiScale();
			m_elementVisual.Offset(float3{
				DipToPx(m_bounds.X + offset.X, scale),
				DipToPx(m_bounds.Y + offset.Y, scale), 0.0f });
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
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"FlexBasis",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue basis = control.FlexBasis();
				switch (basis.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetFlexBasis(control.m_yogaNode, basis.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetFlexBasisPercent(control.m_yogaNode,
						std::clamp(basis.Value(), 0.0f, 100.0f));
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetFlexBasisAuto(control.m_yogaNode);
					break;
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

	void Control::FlexBasis(DimensionValue value)
	{
		SetValue(FlexBasisProperty(), value);
	}
	DimensionValue Control::FlexBasis() const { return GetValue<DimensionValue>(FlexBasisProperty()); }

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

	const DependencyProperty& Control::InsetProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionThickness, Control>(
			L"Inset",
			DimensionThickness{ DimensionValue::Auto(), DimensionValue::Auto(),
				DimensionValue::Auto(), DimensionValue::Auto() },
			[](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionThickness inset = control.GetValue<DimensionThickness>(InsetProperty());
				ApplyInsetEdge(control.m_yogaNode, gui::Edge::Left, inset[gui::Edge::Left]);
				ApplyInsetEdge(control.m_yogaNode, gui::Edge::Top, inset[gui::Edge::Top]);
				ApplyInsetEdge(control.m_yogaNode, gui::Edge::Right, inset[gui::Edge::Right]);
				ApplyInsetEdge(control.m_yogaNode, gui::Edge::Bottom, inset[gui::Edge::Bottom]);
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::Position(gui::PositionType value)
	{
		SetValue(PositionProperty(), value);
	}
	gui::PositionType Control::Position() const { return GetValue<gui::PositionType>(PositionProperty()); }

	void Control::Inset(gui::Edge edge, DimensionValue value)
	{
		DimensionThickness inset = GetValue<DimensionThickness>(InsetProperty());
		inset[edge] = value;
		SetValue(InsetProperty(), inset);
	}

	DimensionValue Control::Inset(gui::Edge edge) const
	{
		return GetValue<DimensionThickness>(InsetProperty())[edge];
	}

	//====================================================================
	// 坐标转换（沿父链实时计算，不缓存根坐标）
	//====================================================================

	Point Control::PointToRoot(Point local) const
	{
		Point origin = local;
		for (const Control* c = this; c != nullptr; c = c->m_parent)
		{
			// 本控件相对父内容区的偏移（含滚动容器施加的视觉平移）
			origin.X += static_cast<float>(c->m_bounds.X + c->m_scrollOffset.X);
			origin.Y += static_cast<float>(c->m_bounds.Y + c->m_scrollOffset.Y);

			// 本控件挂在父控件的内容视觉下，该视觉自身偏移了父控件的 border + padding
			if (c->m_parent)
			{
				const Thickness parentPadding = c->m_parent->m_padding;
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
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"Width",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue width = control.Width();
				switch (width.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetWidth(control.m_yogaNode, width.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetWidthPercent(control.m_yogaNode, width.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetWidthAuto(control.m_yogaNode);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::HeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"Height",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue height = control.Height();
				switch (height.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetHeight(control.m_yogaNode, height.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetHeightPercent(control.m_yogaNode, height.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetHeightAuto(control.m_yogaNode);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MinWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MinWidth",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue minWidth = control.MinWidth();
				switch (minWidth.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetMinWidth(control.m_yogaNode, minWidth.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetMinWidthPercent(control.m_yogaNode, minWidth.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetMinWidth(control.m_yogaNode, YGUndefined);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MinHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MinHeight",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue minHeight = control.MinHeight();
				switch (minHeight.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetMinHeight(control.m_yogaNode, minHeight.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetMinHeightPercent(control.m_yogaNode, minHeight.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetMinHeight(control.m_yogaNode, YGUndefined);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MaxWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MaxWidth",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue maxWidth = control.MaxWidth();
				switch (maxWidth.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetMaxWidth(control.m_yogaNode, maxWidth.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetMaxWidthPercent(control.m_yogaNode, maxWidth.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetMaxWidth(control.m_yogaNode, YGUndefined);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	const DependencyProperty& Control::MaxHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MaxHeight",
			DimensionValue::Auto(), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionValue maxHeight = control.MaxHeight();
				switch (maxHeight.Type())
				{
				case DimensionValue::Unit::Point:
					YGNodeStyleSetMaxHeight(control.m_yogaNode, maxHeight.Value());
					break;
				case DimensionValue::Unit::Percent:
					YGNodeStyleSetMaxHeightPercent(control.m_yogaNode, maxHeight.Value());
					break;
				case DimensionValue::Unit::Auto:
				default:
					YGNodeStyleSetMaxHeight(control.m_yogaNode, YGUndefined);
					break;
				}
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::Width(DimensionValue value) { SetValue(WidthProperty(), value); }
	DimensionValue Control::Width() const { return GetValue<DimensionValue>(WidthProperty()); }

	void Control::Height(DimensionValue value) { SetValue(HeightProperty(), value); }
	DimensionValue Control::Height() const { return GetValue<DimensionValue>(HeightProperty()); }

	void Control::MinWidth(DimensionValue value) { SetValue(MinWidthProperty(), value); }
	DimensionValue Control::MinWidth() const { return GetValue<DimensionValue>(MinWidthProperty()); }

	void Control::MinHeight(DimensionValue value) { SetValue(MinHeightProperty(), value); }
	DimensionValue Control::MinHeight() const { return GetValue<DimensionValue>(MinHeightProperty()); }

	void Control::MaxWidth(DimensionValue value) { SetValue(MaxWidthProperty(), value); }
	DimensionValue Control::MaxWidth() const { return GetValue<DimensionValue>(MaxWidthProperty()); }

	void Control::MaxHeight(DimensionValue value) { SetValue(MaxHeightProperty(), value); }
	DimensionValue Control::MaxHeight() const { return GetValue<DimensionValue>(MaxHeightProperty()); }

	// 宽高比同样注册为依赖属性（NaN 表示未设置）。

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
		static const DependencyProperty p = DependencyProperty::Register<DimensionThickness, Control>(
			L"Margin",
			DimensionThickness{ DimensionValue::Point(0.0f), DimensionValue::Point(0.0f),
				DimensionValue::Point(0.0f), DimensionValue::Point(0.0f) },
			[](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				const DimensionThickness margin = control.GetValue<DimensionThickness>(MarginProperty());
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Left, margin[gui::Edge::Left]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Top, margin[gui::Edge::Top]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Right, margin[gui::Edge::Right]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Bottom, margin[gui::Edge::Bottom]);
				control.InvalidateMeasure();
			});
		return p;
	}

	void Control::Margin(DimensionThickness value) { SetValue(MarginProperty(), value); }

	DimensionThickness Control::Margin() const
	{
		return GetValue<DimensionThickness>(MarginProperty());
	}

	void Control::Margin(gui::Edge edge, DimensionValue value)
	{
		DimensionThickness margin = GetValue<DimensionThickness>(MarginProperty());
		margin[edge] = value;
		SetValue(MarginProperty(), margin);
	}

	DimensionValue Control::Margin(gui::Edge edge) const
	{
		return GetValue<DimensionThickness>(MarginProperty())[edge];
	}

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
			gui::Overflow::Hidden, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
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
		static const DependencyProperty p = DependencyProperty::Register<LengthThickness, Control>(
			L"Padding",
			LengthThickness{ LengthValue::Point(0.0f), LengthValue::Point(0.0f),
				LengthValue::Point(0.0f), LengthValue::Point(0.0f) },
			[](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				// Yoga 默认 border-box：width 含 padding + border，与 WinUI 的元素尺寸语义一致。
				const LengthThickness padding = control.Padding();
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Left, padding[gui::Edge::Left]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Top, padding[gui::Edge::Top]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Right, padding[gui::Edge::Right]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Bottom, padding[gui::Edge::Bottom]);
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
			true, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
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

	void Control::Padding(LengthThickness value) { SetValue(PaddingProperty(), value); }
	LengthThickness Control::Padding() const { return GetValue<LengthThickness>(PaddingProperty()); }

	void Control::BorderThickness(float value) { SetValue(BorderThicknessProperty(), value); }
	float Control::BorderThickness() const { return GetValue<float>(BorderThicknessProperty()); }

	void Control::ClipToBounds(bool value) { SetValue(ClipToBoundsProperty(), value); }
	bool Control::ClipToBounds() const { return GetValue<bool>(ClipToBoundsProperty()); }

	void Control::CornerRadius(float value) { SetValue(CornerRadiusProperty(), value); }
	float Control::CornerRadius() const { return GetValue<float>(CornerRadiusProperty()); }
} // namespace gui
