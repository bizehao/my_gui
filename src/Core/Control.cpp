#include "gui/Core/Control.h"
#include "gui/Core/Panel.h"
#include "gui/Controls/ContextMenu.h"
#include "gui/Theme/ThemeResources.h"
#include "gui/Util/Colors.h"
#include "gui/Util/Util.h"
#include "YogaFlex.h"

// IVector<T>::Append 的定义在 Collections.h 里；Composition 头只带了声明，
// 不显式包含会在调用处触发 C3779（auto 返回类型未定义）
#include <winrt/Windows.Foundation.Collections.h>

#include <winrt/Windows.Foundation.Numerics.h>

#include <rttr/property.h>
#include <rttr/type.h>
#include <rttr/variant.h>

#include <format>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <typeinfo>
#include <utility>

using winrt::Windows::Foundation::Point;
using winrt::Windows::Foundation::Rect;
using winrt::Windows::Foundation::Size;
using winrt::Windows::Foundation::Numerics::float2;
using winrt::Windows::Foundation::Numerics::float3;
using winrt::Windows::UI::Color;
using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;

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

		YGPositionType ToYogaPositionType(gui::PositionType value) noexcept
		{
			switch (value)
			{
			case gui::PositionType::Absolute:
				return YGPositionTypeAbsolute;
			case gui::PositionType::Static:
				return YGPositionTypeStatic;
			case gui::PositionType::Relative:
			default:
				return YGPositionTypeRelative;
			}
		}

		YGBoxSizing ToYogaBoxSizing(gui::BoxSizing value) noexcept
		{
			return value == gui::BoxSizing::ContentBox ? YGBoxSizingContentBox : YGBoxSizingBorderBox;
		}

		YGDisplay ToYogaDisplay(gui::DisplayMode value) noexcept
		{
			return value == gui::DisplayMode::None ? YGDisplayNone : YGDisplayFlex;
		}

		/// Visibility 到显示方式的唯一映射：Collapsed 不生成盒子
		gui::DisplayMode DisplayModeFrom(gui::Visibility value) noexcept
		{
			return value == gui::Visibility::Collapsed ? gui::DisplayMode::None : gui::DisplayMode::Flex;
		}

		YGEdge ToYogaEdge(gui::Edge edge) noexcept
		{
			switch (edge)
			{
			case gui::Edge::Top:
				return YGEdgeTop;
			case gui::Edge::Right:
				return YGEdgeRight;
			case gui::Edge::Bottom:
				return YGEdgeBottom;
			case gui::Edge::Left:
			default:
				return YGEdgeLeft;
			}
		}

		/// 单边外边距写入 Yoga：Point 像素 / Percent 百分比 / Auto 自动
		void ApplyMarginEdge(YGNodeRef node, gui::Edge edge, const gui::DimensionValue &value) noexcept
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
		void ApplyPaddingEdge(YGNodeRef node, gui::Edge edge, const gui::LengthValue &value) noexcept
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
		void ApplyInsetEdge(YGNodeRef node, gui::Edge edge, const gui::DimensionValue &value) noexcept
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

		/// 资源值按目标属性类型转换；无效 variant 表示类型不匹配。
		rttr::variant ResourceToVariant(const ResourceValue& resource, const rttr::type& target)
		{
			if (const auto* text = std::get_if<std::wstring>(&resource))
			{
				if (target == rttr::type::get<std::wstring>()) return *text;
				if (target == rttr::type::get<std::string>()) return Util::convertToStr(*text);
			}
			if (const auto* number = std::get_if<float>(&resource))
			{
				if (target == rttr::type::get<float>()) return *number;
				if (target == rttr::type::get<double>()) return static_cast<double>(*number);
				if (target == rttr::type::get<int>()) return static_cast<int>(*number);
				if (target == rttr::type::get<DimensionValue>()) return DimensionValue::Point(*number);
				if (target == rttr::type::get<LengthValue>()) return LengthValue::Point(*number);
			}
			if (const auto* length = std::get_if<LengthValue>(&resource))
			{
				if (target == rttr::type::get<LengthValue>()) return *length;
				if (target == rttr::type::get<DimensionValue>()) return DimensionValue(*length);
				// 不做 LengthValue → float 的降级：百分比会丢失单位。
				// 目标是 float 属性时，资源应声明成 <Float>。
			}
			if (const auto* dimension = std::get_if<DimensionValue>(&resource))
			{
				if (target == rttr::type::get<DimensionValue>()) return *dimension;
				// Auto 没有 LengthValue 对应态，属于类型不匹配
				if (target == rttr::type::get<LengthValue>() && !dimension->IsAuto())
				{
					return dimension->IsPercent()
						? LengthValue::Percent(dimension->Value())
						: LengthValue::Point(dimension->Value());
				}
			}
			if (const auto* thickness = std::get_if<Thickness>(&resource))
			{
				if (target == rttr::type::get<Thickness>()) return *thickness;
				if (target == rttr::type::get<LengthThickness>())
				{
					return LengthThickness{
						LengthValue::Point(thickness->Left), LengthValue::Point(thickness->Top),
						LengthValue::Point(thickness->Right), LengthValue::Point(thickness->Bottom) };
				}
				if (target == rttr::type::get<DimensionThickness>())
				{
					return DimensionThickness{
						DimensionValue::Point(thickness->Left), DimensionValue::Point(thickness->Top),
						DimensionValue::Point(thickness->Right), DimensionValue::Point(thickness->Bottom) };
				}
			}
			if (const auto* lengths = std::get_if<LengthThickness>(&resource))
			{
				if (target == rttr::type::get<LengthThickness>()) return *lengths;
				if (target == rttr::type::get<DimensionThickness>())
				{
					return DimensionThickness{
						DimensionValue((*lengths)[Edge::Left]), DimensionValue((*lengths)[Edge::Top]),
						DimensionValue((*lengths)[Edge::Right]), DimensionValue((*lengths)[Edge::Bottom]) };
				}
			}
			if (const auto* dimensions = std::get_if<DimensionThickness>(&resource))
			{
				if (target == rttr::type::get<DimensionThickness>()) return *dimensions;
				if (target == rttr::type::get<LengthThickness>())
				{
					// 任一边是 Auto 就不能写进 LengthThickness
					LengthThickness out{
						LengthValue::Point(0), LengthValue::Point(0),
						LengthValue::Point(0), LengthValue::Point(0) };
					for (const Edge edge : { Edge::Left, Edge::Top, Edge::Right, Edge::Bottom })
					{
						const DimensionValue &value = (*dimensions)[edge];
						if (value.IsAuto()) return {};
						out[edge] = value.IsPercent()
							? LengthValue::Percent(value.Value())
							: LengthValue::Point(value.Value());
					}
					return out;
				}
			}
			if (const auto* color = std::get_if<Color>(&resource))
			{
				if (target == rttr::type::get<Color>()) return *color;
				if (target == rttr::type::get<std::wstring>()) return Colors::ToHex(*color);
				if (target == rttr::type::get<std::string>()) return Util::convertToStr(Colors::ToHex(*color));
			}
			return {};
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
		if (m_themeBindingSubscribed)
		{
			ThemeResources::Instance().ThemeChanged(m_themeBindingToken);
		}

		// 控件可能在离树状态下被销毁（页面缓存、临时控件），此时宿主不会回调 OnControlDetached，
		// 需要在这里注销以裸指针为键的侧表（右键菜单），避免留下悬空键。

		ContextMenu::OnControlDestroyed(*this);

		// Yoga 节点：容器在析构时已把子节点摘掉；这里只需释放自身。
		YGNodeFree(m_yogaNode);
	}

	void Control::Attach(UiHost *host, Control* parent, winrt::Windows::UI::Composition::ContainerVisual visualParent)
	{
		if (IsAttached())
		{
			return; // 已挂载过了
		}

		m_uiHost = host;
		m_parent = parent;

		// 创建 visual
		auto compositor = visualParent.Compositor();

		m_elementVisual = compositor.CreateShapeVisual();
		// m_elementVisual.BorderMode(winrt::Windows::UI::Composition::CompositionBorderMode::Soft);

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
		visualParent.Children().InsertAtTop(m_elementVisual);

		// 子视觉：self-draw 内容（D2D surface / 文本 / 图像等）
		m_contentVisual = compositor.CreateSpriteVisual();

		// 子控件视觉：承载子控件的 m_elementVisual，Offset=0 直接对齐 elementVisual 边框盒原点。
		// 子控件 m_bounds 直接使用 Yoga.Top/Left（已含父级 border + padding，即相对父边框盒）。
		m_childrenVisual = compositor.CreateSpriteVisual();
		m_childrenVisual.RelativeSizeAdjustment({1.0f, 1.0f});

		m_elementVisual.Children().InsertAtTop(m_contentVisual);
		m_elementVisual.Children().InsertAtTop(m_childrenVisual);

		// 先绑定测量回调，OnAttached 中的属性变化也可以安全地使测量失效。
		// 只有"有内在尺寸"的叶子才注册：纯装饰叶子的尺寸完全由样式 / 父级约束
		// 决定，注册 measure 只会让它在每次可用尺寸变化时多一次回调。
		if (!IsLayoutContainer() && HasIntrinsicSize())
		{
			YGNodeSetMeasureFunc(m_yogaNode, &Control::YogaMeasureCallback);
			YGNodeMarkDirty(m_yogaNode);
		}

		m_hasAppliedLayout = false;
		m_renderSubtreeDirty = false;
		// 重挂后父链可能已变化，先按新作用域重放资源，再更新主题默认值。
		ApplyThemeBindings();
		ApplyThemeDefaults();
		OnAttached();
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
		m_pseudoClasses = PseudoClass::None;
		// 清空所有与宿主相关的引用，避免脱离后仍持有悬空指针
		m_contentVisual = nullptr;
		m_childrenVisual = nullptr;
		m_debugHighlightVisual = nullptr;
		m_debugHighlightOn = false;
		m_chromeShape = nullptr;
		m_chromeGeometry = nullptr;
		m_backgroundBrush = nullptr;
		m_borderBrush = nullptr;
		// Detach 只脱离宿主，不拆逻辑树；UnlinkChild 才会清除 m_parent。
		m_hasAppliedLayout = false;
		m_renderSubtreeDirty = false;
	}

	//====================================================================
	// 控件级资源与 ThemeResource 绑定
	//====================================================================

	void Control::Resources(ResourceMap value)
	{
		m_resources = std::move(value);
	}

	void Control::ThemeDictionaries(ThemeDictionaryMap value)
	{
		m_themes = std::move(value);
	}

	std::optional<ResourceValue> Control::FindStaticResource(const std::wstring& key) const
	{
		for (const Control* scope = this; scope; scope = scope->Parent())
		{
			if (const auto it = scope->m_resources.find(key); it != scope->m_resources.end())
			{
				return it->second;
			}
		}
		const ResourceMap& globals = ThemeResources::Instance().StaticResources();
		if (const auto it = globals.find(key); it != globals.end()) return it->second;
		return std::nullopt;
	}

	std::optional<ResourceValue> Control::FindThemeResource(const std::wstring& key) const
	{
		const std::wstring& current = ThemeResources::Instance().CurrentThemeKey();
		for (const Control* scope = this; scope; scope = scope->Parent())
		{
			if (const auto theme = scope->m_themes.find(current); theme != scope->m_themes.end())
			{
				if (const auto it = theme->second.find(key); it != theme->second.end())
				{
					return it->second;
				}
			}
			if (const auto fallback = scope->m_themes.find(L"Default"); fallback != scope->m_themes.end())
			{
				if (const auto it = fallback->second.find(key); it != fallback->second.end())
				{
					return it->second;
				}
			}
		}

		// Fluent.xml 是 App 顶层主题字典；未提供对应资源时再回退编译期令牌。
		if (auto value = ThemeResources::Instance().FindThemeResource(key)) return value;
		for (const fluent::FluentColorEntry& entry : fluent::FluentColorTable())
		{
			if (key == entry.name)
			{
				return ResourceValue{ std::in_place_type<Color>, *entry.value };
			}
		}
		for (const fluent::FluentMetricEntry& entry : fluent::FluentMetricTable())
		{
			if (key != entry.name) continue;
			return std::visit([](const auto& value) -> ResourceValue
			{
				return ResourceValue{ value };
			}, entry.value);
		}
		return std::nullopt;
	}

	bool Control::ApplyResourceValue(const std::wstring& property, const ResourceValue& value)
	{
		const rttr::property prop = rttr::type::get(*this).get_property(Util::convertToStr(property));
		if (!prop.is_valid()) return false;
		const rttr::variant converted = ResourceToVariant(value, prop.get_type());
		if (!converted.is_valid()) return false;
		Control* instance = this;
		return prop.set_value(instance, converted);
	}

	void Control::SetThemeBinding(std::wstring property, std::wstring key)
	{
		const auto it = std::find_if(m_themeBindings.begin(), m_themeBindings.end(),
			[&property](const ThemeBinding& binding) { return binding.property == property; });
		if (it != m_themeBindings.end())
		{
			it->key = std::move(key);
		}
		else
		{
			m_themeBindings.push_back(ThemeBinding{ std::move(property), std::move(key) });
		}
		EnsureThemeBindingSubscription();
	}

	void Control::ClearThemeBinding(const std::wstring& property)
	{
		const auto it = std::find_if(m_themeBindings.begin(), m_themeBindings.end(),
			[&property](const ThemeBinding& binding) { return binding.property == property; });
		if (it == m_themeBindings.end()) return;
		m_themeBindings.erase(it);
		if (m_themeBindings.empty() && m_themeBindingSubscribed)
		{
			ThemeResources::Instance().ThemeChanged(m_themeBindingToken);
			m_themeBindingToken = {};
			m_themeBindingSubscribed = false;
		}
	}

	void Control::EnsureThemeBindingSubscription()
	{
		if (m_themeBindingSubscribed) return;
		m_themeBindingToken = ThemeResources::Instance().ThemeChanged([this](const std::wstring&)
		{
			// 已挂载树由 CompositionHost 逐控件通知，避免同一次切换重复应用。
			if (!IsAttached()) OnThemeChanged();
		});
		m_themeBindingSubscribed = true;
	}

	void Control::ApplyThemeBindings()
	{
		for (const ThemeBinding& binding : m_themeBindings)
		{
			const auto value = FindThemeResource(binding.key);
			if (!value)
			{
				const std::wstring warning = L"[resource] 主题资源不存在：" + binding.key + L"\n";
				::OutputDebugStringW(warning.c_str());
				continue;
			}
			if (!ApplyResourceValue(binding.property, *value))
			{
				const std::wstring warning = L"[resource] 主题资源写入失败：" +
					binding.property + L" = " + binding.key + L"\n";
				::OutputDebugStringW(warning.c_str());
			}
		}
	}

	//====================================================================
	// 伪类与样式
	//====================================================================

	void Control::Style(ControlStyle style)
	{
		// 统一入口：展开成单项写入，只写用户显式给过的项，
		// 未提供的项保持原状、继续跟随主题默认值。
		const auto apply = [this](PseudoClass state, const PseudoStyle &value)
		{
			if (value.background)
			{
				SetValue(BackgroundProperty(state), std::optional<Color>{ *value.background });
			}
			if (value.borderColor)
			{
				SetValue(BorderColorProperty(state), std::optional<Color>{ *value.borderColor });
			}
			if (value.opacity)
			{
				SetValue(OpacityProperty(state), std::optional<float>{ *value.opacity });
			}
		};
		apply(PseudoClass::None, style.normal);
		apply(PseudoClass::PointerOver, style.pointerOver);
		apply(PseudoClass::Pressed, style.pressed);
		apply(PseudoClass::Disabled, style.disabled);
	}

	ControlStyle Control::Style() const
	{
		// 每个状态只取自身有值的项（本地值或默认值），不跨状态回落；
		// 这样快照能如实表达“这个状态到底声明了什么”。
		ControlStyle style;
		const auto fill = [this](PseudoClass state, PseudoStyle &out)
		{
			if (const auto value = GetValue<std::optional<Color>>(BackgroundProperty(state)))
			{
				out.background = *value;
			}
			if (const auto value = GetValue<std::optional<Color>>(BorderColorProperty(state)))
			{
				out.borderColor = *value;
			}
			if (const auto value = GetValue<std::optional<float>>(OpacityProperty(state)))
			{
				out.opacity = *value;
			}
		};
		fill(PseudoClass::None, style.normal);
		fill(PseudoClass::PointerOver, style.pointerOver);
		fill(PseudoClass::Pressed, style.pressed);
		fill(PseudoClass::Disabled, style.disabled);
		return style;
	}

	void Control::ApplyTypeDefaultStyle(ControlStyle style)
	{
		// 类型默认样式写入实例默认值层：本地值优先，用户单独设置过的项不会被覆盖。
		WriteDefaultStyle(PseudoClass::None, style.normal);
		WriteDefaultStyle(PseudoClass::PointerOver, style.pointerOver);
		WriteDefaultStyle(PseudoClass::Pressed, style.pressed);
		WriteDefaultStyle(PseudoClass::Disabled, style.disabled);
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

		// 尚未挂载时只保存状态，Attach 创建视觉后会应用样式。
		if (!IsAttached())
			return;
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

	PseudoClass Control::NormalizeStyleState(PseudoClass state) noexcept
	{
		if (PseudoClassContains(state, PseudoClass::Disabled))
		{
			return PseudoClass::Disabled;
		}
		if (PseudoClassContains(state, PseudoClass::Pressed))
		{
			return PseudoClass::Pressed;
		}
		if (PseudoClassContains(state, PseudoClass::PointerOver))
		{
			return PseudoClass::PointerOver;
		}
		return PseudoClass::None;
	}

	PseudoClass Control::ActiveStyleState() const noexcept
	{
		return NormalizeStyleState(m_pseudoClasses);
	}

	const DependencyProperty &Control::StyleProperty(PseudoClass state, StyleSlot slot)
	{
		// 四态 × 三属性共 12 个依赖属性：首次调用时注册，之后只是查表。
		// 元数据默认值为空 optional，用来区分“主题/用户都没设”与“显式设成透明”。
		static const DependencyProperty table[4][3] = {
			{
				DependencyProperty::Register<std::optional<Color>, Control>(L"Background", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<Color>, Control>(L"BorderColor", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<float>, Control>(L"Opacity", std::optional<float>{}, &Control::OnStylePropertyChanged),
			},
			{
				DependencyProperty::Register<std::optional<Color>, Control>(L"BackgroundPointerOver", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<Color>, Control>(L"BorderColorPointerOver", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<float>, Control>(L"OpacityPointerOver", std::optional<float>{}, &Control::OnStylePropertyChanged),
			},
			{
				DependencyProperty::Register<std::optional<Color>, Control>(L"BackgroundPressed", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<Color>, Control>(L"BorderColorPressed", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<float>, Control>(L"OpacityPressed", std::optional<float>{}, &Control::OnStylePropertyChanged),
			},
			{
				DependencyProperty::Register<std::optional<Color>, Control>(L"BackgroundDisabled", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<Color>, Control>(L"BorderColorDisabled", std::optional<Color>{}, &Control::OnStylePropertyChanged),
				DependencyProperty::Register<std::optional<float>, Control>(L"OpacityDisabled", std::optional<float>{}, &Control::OnStylePropertyChanged),
			},
		};

		const PseudoClass normalized = NormalizeStyleState(state);
		const int row = normalized == PseudoClass::Disabled ? 3
			: normalized == PseudoClass::Pressed ? 2
			: normalized == PseudoClass::PointerOver ? 1
			: 0;
		return table[row][static_cast<int>(slot)];
	}

	const DependencyProperty &Control::BackgroundProperty(PseudoClass state)
	{
		return StyleProperty(state, StyleSlot::Background);
	}

	const DependencyProperty &Control::BorderColorProperty(PseudoClass state)
	{
		return StyleProperty(state, StyleSlot::BorderColor);
	}

	const DependencyProperty &Control::OpacityProperty(PseudoClass state)
	{
		return StyleProperty(state, StyleSlot::Opacity);
	}

	void Control::OnStylePropertyChanged(DependencyObject &sender, const DependencyPropertyChangedEventArgs &args)
	{
		(void)args;
		auto &control = static_cast<Control &>(sender);
		// 未挂载时没有合成视觉可同步；Attach 会统一 ApplyStyle。
		if (control.IsAttached())
		{
			control.ApplyStyle();
		}
	}

	void Control::WriteDefaultStyle(PseudoClass state, const PseudoStyle &style)
	{
		// 未提供的项要清空默认值，避免切换主题后残留上一套主题的值。
		if (style.background)
		{
			SetDefaultValue(BackgroundProperty(state), std::optional<Color>{ *style.background });
		}
		else
		{
			SetDefaultValue(BackgroundProperty(state), UnsetValue);
		}
		if (style.borderColor)
		{
			SetDefaultValue(BorderColorProperty(state), std::optional<Color>{ *style.borderColor });
		}
		else
		{
			SetDefaultValue(BorderColorProperty(state), UnsetValue);
		}
		if (style.opacity)
		{
			SetDefaultValue(OpacityProperty(state), std::optional<float>{ *style.opacity });
		}
		else
		{
			SetDefaultValue(OpacityProperty(state), UnsetValue);
		}
	}

	Color Control::ResolveStyleColor(PseudoClass state, StyleSlot slot, Color fallback) const
	{
		if (const auto value = GetValue<std::optional<Color>>(StyleProperty(state, slot)))
		{
			return *value;
		}
		if (NormalizeStyleState(state) != PseudoClass::None)
		{
			if (const auto value = GetValue<std::optional<Color>>(StyleProperty(PseudoClass::None, slot)))
			{
				return *value;
			}
		}
		return fallback;
	}

	float Control::ResolveStyleOpacity(PseudoClass state, float fallback) const
	{
		if (const auto value = GetValue<std::optional<float>>(StyleProperty(state, StyleSlot::Opacity)))
		{
			return *value;
		}
		if (NormalizeStyleState(state) != PseudoClass::None)
		{
			if (const auto value = GetValue<std::optional<float>>(StyleProperty(PseudoClass::None, StyleSlot::Opacity)))
			{
				return *value;
			}
		}
		return fallback;
	}

	bool Control::HasStyle() const
	{
		const PseudoClass states[]{ PseudoClass::None, PseudoClass::PointerOver, PseudoClass::Pressed, PseudoClass::Disabled };
		for (const PseudoClass state : states)
		{
			if (GetValue<std::optional<Color>>(BackgroundProperty(state)))
			{
				return true;
			}
			if (GetValue<std::optional<Color>>(BorderColorProperty(state)))
			{
				return true;
			}
			if (GetValue<std::optional<float>>(OpacityProperty(state)))
			{
				return true;
			}
		}
		return false;
	}

	void Control::Background(Color value)
	{
		SetValue(BackgroundProperty(PseudoClass::None), std::optional<Color>{ value });
	}

	void Control::BorderColor(Color value)
	{
		SetValue(BorderColorProperty(PseudoClass::None), std::optional<Color>{ value });
	}

	void Control::Opacity(float value)
	{
		SetValue(OpacityProperty(PseudoClass::None), std::optional<float>{ value });
	}

	void Control::BackgroundPointerOver(Color value)
	{
		SetValue(BackgroundProperty(PseudoClass::PointerOver), std::optional<Color>{ value });
	}

	void Control::BorderColorPointerOver(Color value)
	{
		SetValue(BorderColorProperty(PseudoClass::PointerOver), std::optional<Color>{ value });
	}

	void Control::OpacityPointerOver(float value)
	{
		SetValue(OpacityProperty(PseudoClass::PointerOver), std::optional<float>{ value });
	}

	void Control::BackgroundPressed(Color value)
	{
		SetValue(BackgroundProperty(PseudoClass::Pressed), std::optional<Color>{ value });
	}

	void Control::BorderColorPressed(Color value)
	{
		SetValue(BorderColorProperty(PseudoClass::Pressed), std::optional<Color>{ value });
	}

	void Control::OpacityPressed(float value)
	{
		SetValue(OpacityProperty(PseudoClass::Pressed), std::optional<float>{ value });
	}

	void Control::BackgroundDisabled(Color value)
	{
		SetValue(BackgroundProperty(PseudoClass::Disabled), std::optional<Color>{ value });
	}

	void Control::BorderColorDisabled(Color value)
	{
		SetValue(BorderColorProperty(PseudoClass::Disabled), std::optional<Color>{ value });
	}

	void Control::OpacityDisabled(float value)
	{
		SetValue(OpacityProperty(PseudoClass::Disabled), std::optional<float>{ value });
	}

	Color Control::Background() const
	{
		return ResolveStyleColor(PseudoClass::None, StyleSlot::Background, DefaultBackgroundColor);
	}

	Color Control::BorderColor() const
	{
		return ResolveStyleColor(PseudoClass::None, StyleSlot::BorderColor, DefaultBorderColor);
	}

	float Control::Opacity() const
	{
		return ResolveStyleOpacity(PseudoClass::None, DefaultOpacity);
	}

	Color Control::BackgroundPointerOver() const
	{
		return ResolveStyleColor(PseudoClass::PointerOver, StyleSlot::Background, DefaultBackgroundColor);
	}

	Color Control::BorderColorPointerOver() const
	{
		return ResolveStyleColor(PseudoClass::PointerOver, StyleSlot::BorderColor, DefaultBorderColor);
	}

	float Control::OpacityPointerOver() const
	{
		return ResolveStyleOpacity(PseudoClass::PointerOver, DefaultOpacity);
	}

	Color Control::BackgroundPressed() const
	{
		return ResolveStyleColor(PseudoClass::Pressed, StyleSlot::Background, DefaultBackgroundColor);
	}

	Color Control::BorderColorPressed() const
	{
		return ResolveStyleColor(PseudoClass::Pressed, StyleSlot::BorderColor, DefaultBorderColor);
	}

	float Control::OpacityPressed() const
	{
		return ResolveStyleOpacity(PseudoClass::Pressed, DefaultOpacity);
	}

	Color Control::BackgroundDisabled() const
	{
		return ResolveStyleColor(PseudoClass::Disabled, StyleSlot::Background, DefaultBackgroundColor);
	}

	Color Control::BorderColorDisabled() const
	{
		return ResolveStyleColor(PseudoClass::Disabled, StyleSlot::BorderColor, DefaultBorderColor);
	}

	float Control::OpacityDisabled() const
	{
		return ResolveStyleOpacity(PseudoClass::Disabled, DefaultOpacity);
	}

	void Control::ApplyStyle()
	{
		const PseudoClass state = ActiveStyleState();
		m_elementVisual.Opacity(ResolveStyleOpacity(state, DefaultOpacity));
		m_backgroundBrush.Color(ResolveStyleColor(state, StyleSlot::Background, DefaultBackgroundColor));
		m_borderBrush.Color(ResolveStyleColor(state, StyleSlot::BorderColor, DefaultBorderColor));
	}

	void Control::OnThemeChanged()
	{
		// fluent:: 的颜色变量此时已是新主题的值：
		//   1. 重放 ThemeResource 绑定（本地值按新主题重写）；
		//   2. 更新依赖属性的实例默认值，用户显式设置的其它本地值不受影响；
		//   3. 已挂载时同步背景 / 描边 / 透明度到合成视觉；
		//   4. 标记自己重画（自绘内容如文字 / 图标用的是页面级颜色）。
		// 整棵树的重绘由宿主负责：它对主树与浮层各做一次 VisitTree、逐控件调用本函数，
		// 所以这里不必再向下遍历（避免 O(n²)）。未挂载的绑定控件由自己的订阅进入这里。
		ApplyThemeBindings();
		ApplyThemeDefaults();
		if (IsAttached()) ApplyStyle();
		InvalidateRender();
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

		if (!IsAttached())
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
				m_debugHighlightVisual.RelativeSizeAdjustment({1.0f, 1.0f});
				m_debugHighlightVisual.Brush(compositor.CreateColorBrush(
					Color{0x55, 0xFF, 0x00, 0x00})); // 半透明红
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
			if (std::isnan(v))
				return L"NaN";
			if (std::isinf(v))
				return v > 0 ? L"+Inf" : L"-Inf";
			std::wostringstream os;
			os << std::fixed << std::setprecision(2) << v;
			std::wstring s = os.str();
			if (s.find(L'.') != std::wstring::npos)
			{
				s.erase(s.find_last_not_of(L'0') + 1);
				if (!s.empty() && s.back() == L'.')
					s.pop_back();
			}
			return s;
		}

		std::wstring DbgDim(const DimensionValue &v)
		{
			if (v.IsAuto())
				return L"Auto";
			std::wstring s = DbgFmt(v.Value());
			if (v.IsPercent())
				s += L"%";
			return s;
		}

		std::wstring DbgDimThk(const DimensionThickness &t)
		{
			return L"[" + DbgDim(t[Edge::Left]) + L", " + DbgDim(t[Edge::Top]) + L", " + DbgDim(t[Edge::Right]) + L", " + DbgDim(t[Edge::Bottom]) + L"]";
		}

		std::wstring DbgLen(const LengthValue &v)
		{
			std::wstring s = DbgFmt(v.Value());
			if (v.IsPercent())
				s += L"%";
			return s;
		}

		std::wstring DbgLenThk(const LengthThickness &t)
		{
			return L"[" + DbgLen(t[Edge::Left]) + L", " + DbgLen(t[Edge::Top]) + L", " + DbgLen(t[Edge::Right]) + L", " + DbgLen(t[Edge::Bottom]) + L"]";
		}

		std::wstring DbgBool(bool v) { return v ? L"true" : L"false"; }

		std::wstring DbgPseudo(PseudoClass pc)
		{
			if (pc == PseudoClass::None)
				return L"None";
			std::wstring s;
			if (PseudoClassContains(pc, PseudoClass::Disabled))
				s += L"Disabled ";
			if (PseudoClassContains(pc, PseudoClass::Pressed))
				s += L"Pressed ";
			if (PseudoClassContains(pc, PseudoClass::PointerOver))
				s += L"PointerOver ";
			if (!s.empty())
				s.pop_back();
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
			case PositionType::Absolute:
				return L"Absolute";
			case PositionType::Static:
				return L"Static";
			case PositionType::Relative:
			default:
				return L"Relative";
			}
		}

		std::wstring DbgAlign(FlexAlign a)
		{
			switch (a)
			{
			case FlexAlign::Auto:
				return L"Auto";
			case FlexAlign::Start:
				return L"Start";
			case FlexAlign::End:
				return L"End";
			case FlexAlign::Center:
				return L"Center";
			case FlexAlign::Stretch:
				return L"Stretch";
			case FlexAlign::Baseline:
				return L"Baseline";
			case FlexAlign::SpaceBetween:
				return L"SpaceBetween";
			case FlexAlign::SpaceAround:
				return L"SpaceAround";
			case FlexAlign::SpaceEvenly:
				return L"SpaceEvenly";
			default:
				return L"?";
			}
		}

		std::wstring DbgTypeName(const Control &c)
		{
			const std::string raw = typeid(c).name();
			std::wstring s(raw.begin(), raw.end());
			const wchar_t *prefixes[] = {L"class ", L"struct ", L"enum "};
			for (const wchar_t *p : prefixes)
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

		std::wstring DbgColor(Color c)
		{
			wchar_t buf[16]{};
			swprintf_s(buf, L"#%02X%02X%02X%02X", c.A, c.R, c.G, c.B);
			return buf;
		}

		/// 当前实际生效的样式状态（按 Disabled > Pressed > PointerOver 优先级）
		std::wstring DbgActiveState(PseudoClass pc)
		{
			if (PseudoClassContains(pc, PseudoClass::Disabled))
				return L"Disabled";
			if (PseudoClassContains(pc, PseudoClass::Pressed))
				return L"Pressed";
			if (PseudoClassContains(pc, PseudoClass::PointerOver))
				return L"PointerOver";
			return L"Normal";
		}

		std::wstring DbgOverflow(Overflow v)
		{
			switch (v)
			{
			case Overflow::Hidden:
				return L"Hidden";
			case Overflow::Scroll:
				return L"Scroll";
			case Overflow::Visible:
			default:
				return L"Visible";
			}
		}

		std::wstring DbgBoxSizing(BoxSizing v)
		{
			return v == BoxSizing::ContentBox ? L"ContentBox" : L"BorderBox";
		}

		std::wstring DbgDisplay(DisplayMode v)
		{
			return v == DisplayMode::None ? L"None" : L"Flex";
		}

		/// Yoga 计算值：未计算时返回 NaN，格式化后原样显示，便于识别未布局的节点
		std::wstring DbgYogaEdge(YGNodeRef node, YGEdge edge, bool border)
		{
			return DbgFmt(border ? YGNodeLayoutGetBorder(node, edge)
								 : YGNodeLayoutGetPadding(node, edge));
		}
	} // namespace

	std::wstring Control::DebugInfo() const
	{
		std::wstring text;
		text.reserve(2048);

		text += L"Type: " + DbgTypeName(*this) + L"\n";
		const std::wstring name = Name();
		if (!name.empty())
		{
			text += L"Name: " + name + L"\n";
		}
		if (Control *parent = Parent())
		{
			std::wstring parentLabel = DbgTypeName(*parent);
			if (!parent->Name().empty())
			{
				parentLabel += L" 「" + parent->Name() + L"」";
			}
			text += L"Parent: " + parentLabel + L"\n";
		}

		text += L"\n--- Layout ---\n";
		text += L"ActualSize:   " + DbgFmt(ActualWidth()) + L" x " + DbgFmt(ActualHeight()) + L"\n";
		text += L"ActualOffset: " + DbgFmt(ActualOffset().X) + L", " + DbgFmt(ActualOffset().Y) + L"\n";
		const Point rootOrigin = PointToRoot(Point{0.0f, 0.0f});
		text += L"RootOffset:   " + DbgFmt(rootOrigin.X) + L", " + DbgFmt(rootOrigin.Y) + L"\n";
		if (IsAttached())
		{
			const Rect screen = Bound();
			text += L"ScreenRect:   " + DbgFmt(screen.X) + L", " + DbgFmt(screen.Y) + L"  " + DbgFmt(screen.Width) + L" x " + DbgFmt(screen.Height) + L" (px)\n";
		}
		text += L"LayoutSlotSize:  " + DbgFmt(LayoutSlotSize().Width) + L" x " + DbgFmt(LayoutSlotSize().Height) + L"\n";
		const Size cs = ContentSize();
		text += L"ContentSize:  " + DbgFmt(cs.Width) + L" x " + DbgFmt(cs.Height) + L"\n";
		text += L"DpiScale:     " + DbgFmt(DpiScale()) + L"\n";
		text += L"ScrollOffset: " + DbgFmt(m_scrollOffset.X) + L", " + DbgFmt(m_scrollOffset.Y) + L"\n";

		text += L"\n--- Constraints ---\n";
		text += L"Width/Height:    " + DbgDim(Width()) + L" / " + DbgDim(Height()) + L"\n";
		text += L"MinWidth/Height: " + DbgDim(MinWidth()) + L" / " + DbgDim(MinHeight()) + L"\n";
		text += L"MaxWidth/Height: " + DbgDim(MaxWidth()) + L" / " + DbgDim(MaxHeight()) + L"\n";
		const double ratio = AspectRatio();
		text += L"AspectRatio:     " + (std::isnan(ratio) ? std::wstring(L"None") : DbgFmt(ratio)) + L"\n";

		text += L"\n--- State ---\n";
		text += L"PseudoClasses:    " + DbgPseudo(PseudoClasses()) + L"\n";
		text += L"Visibility:       " + DbgVisibility(Visibility()) + L"\n";
		text += L"IsEnabled:        " + DbgBool(IsEnabled()) + L"\n";
		text += L"IsHitTestVisible: " + DbgBool(IsHitTestVisible()) + L"\n";
		text += L"RenderDirty:      " + DbgBool(IsRenderDirty()) + L"\n";
		text += L"SubtreeDirty:     " + DbgBool(IsRenderSubtreeDirty()) + L"\n";

		text += L"\n--- Box ---\n";
		text += L"Margin:          " + DbgDimThk(Margin()) + L"\n";
		text += L"Padding:         " + DbgLenThk(Padding()) + L"\n";
		text += L"BorderThickness: " + DbgFmt(BorderThickness()) + L"\n";
		text += L"CornerRadius:    " + DbgFmt(CornerRadius()) + L"\n";
		if (const auto *content = dynamic_cast<const ContentControl *>(this))
		{
			text += L"ClipToBounds:    " + DbgBool(content->ClipToBounds()) + L"\n";
		}

		text += L"\n--- Flex ---\n";
		text += L"Position:   " + DbgPosition(Position()) + L"\n";
		text += L"FlexGrow:   " + DbgFmt(FlexGrow()) + L"\n";
		text += L"FlexShrink: " + DbgFmt(FlexShrink()) + L"\n";
		text += L"FlexBasis:  " + DbgDim(FlexBasis()) + L"\n";
		text += L"AlignSelf:  " + DbgAlign(AlignSelf()) + L"\n";

		text += L"\n--- Visual ---\n";
		text += L"ZIndex:    " + std::to_wstring(ZIndex()) + L"\n";
		std::wstring display = DbgDisplay(DisplayModeFrom(Visibility()));
		text += L"Display:   " + display + L"\n";
		if (const auto *panel = dynamic_cast<const Panel *>(this))
		{
			text += L"Overflow:  " + DbgOverflow(panel->Overflow()) + L"\n";
		}
		text += L"BoxSizing: " + DbgBoxSizing(BoxSizing()) + L"\n";
		text += L"HasStyle:  " + DbgBool(HasStyle()) + L"\n";

		text += L"\n--- Resolved Style ---\n";
		text += L"ActiveState: " + DbgActiveState(PseudoClasses()) + L"\n";
		const PseudoClass active = ActiveStyleState();
		text += L"Background:  " + DbgColor(ResolveStyleColor(
			active, StyleSlot::Background, DefaultBackgroundColor)) + L"\n";
		text += L"BorderColor: " + DbgColor(ResolveStyleColor(
			active, StyleSlot::BorderColor, DefaultBorderColor)) + L"\n";
		text += L"Opacity:     " + DbgFmt(ResolveStyleOpacity(active, DefaultOpacity)) + L"\n";

		text += L"\n--- Yoga ---\n";
		YGNodeRef yoga = const_cast<Control *>(this)->YogaNode();
		text += L"Computed: " + DbgFmt(YGNodeLayoutGetWidth(yoga)) + L" x " + DbgFmt(YGNodeLayoutGetHeight(yoga)) + L"\n";
		text += L"Position: " + DbgFmt(YGNodeLayoutGetLeft(yoga)) + L", " + DbgFmt(YGNodeLayoutGetTop(yoga)) + L"\n";
		text += L"Padding:  [" + DbgYogaEdge(yoga, YGEdgeLeft, false) + L", " + DbgYogaEdge(yoga, YGEdgeTop, false) + L", " + DbgYogaEdge(yoga, YGEdgeRight, false) + L", " + DbgYogaEdge(yoga, YGEdgeBottom, false) + L"]\n";
		text += L"Border:   [" + DbgYogaEdge(yoga, YGEdgeLeft, true) + L", " + DbgYogaEdge(yoga, YGEdgeTop, true) + L", " + DbgYogaEdge(yoga, YGEdgeRight, true) + L", " + DbgYogaEdge(yoga, YGEdgeBottom, true) + L"]\n";

		text += L"\n--- Local Properties ---\n";
		text += DebugProperties();

		return text;
	}

	//====================================================================
	// 内容区视觉
	//====================================================================

	void Control::SyncCornerRadius()
	{
		const float scale = DpiScale();
		const Size size{DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale)};

		// 圆角不能超过短边一半，否则几何会退化成异常形状
		float r = CornerRadius() * scale;
		r = std::min({r, size.Width * 0.5f, size.Height * 0.5f});
		m_chromeGeometry.CornerRadius(float2{std::max(0.0f, r), std::max(0.0f, r)});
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
		InvalidateLayout();
	}

	void Control::InvalidateLayout()
	{
		if (IsAttached())
		{
			// 宿主代理知道自己代表哪棵子树：主树 / 浮层各自决定要重排的范围
			m_uiHost->RequestLayout();
		}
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

	void Control::VisitTree(const VisitTreeFun &visitor)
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
		if (!IsLayoutContainer() && HasIntrinsicSize())
		{
			YGNodeMarkDirty(m_yogaNode);
		}
	}

	void Control::MarkRenderDirty()
	{
		m_renderDirty = true;
		for (auto *p = m_parent; p && !p->m_renderSubtreeDirty; p = p->m_parent)
		{
			p->m_renderSubtreeDirty = true;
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

	Size Control::MeasureOverride(const MeasureConstraints &constraints)
	{
		// 默认叶子没有内在尺寸，直接用约束（通常由 Width/Height 指定尺寸）
		return constraints.Available;
	}

	YGNodeRef Control::YogaNode() noexcept
	{
		return m_yogaNode;
	}

	YGSize Control::YogaMeasureCallback(YGNodeConstRef node,
										float width, YGMeasureMode widthMode,
										float height, YGMeasureMode heightMode)
	{
		auto *control = static_cast<Control *>(YGNodeGetContext(node));
		if (!control)
		{
			return YGSize{0.0f, 0.0f};
		}

		// Undefined 表示不限制（max-content 探测）
		const Size available{
			widthMode == YGMeasureModeUndefined ? static_cast<float>(PositiveInfinity) : width,
			heightMode == YGMeasureModeUndefined ? static_cast<float>(PositiveInfinity) : height};

		const auto toMeasureMode = [](YGMeasureMode mode)
		{
			switch (mode)
			{
			case YGMeasureModeExactly:
				return MeasureMode::Exactly;
			case YGMeasureModeAtMost:
				return MeasureMode::AtMost;
			default:
				return MeasureMode::Undefined;
			}
		};
		const Size content = control->MeasureOverride(MeasureConstraints{
			available, toMeasureMode(widthMode), toMeasureMode(heightMode)});
		const float w = (std::isfinite(content.Width) && content.Width > 0.0f) ? content.Width : 0.0f;
		const float h = (std::isfinite(content.Height) && content.Height > 0.0f) ? content.Height : 0.0f;
		return YGSize{w, h};
	}

	void Control::RenderOverride()
	{
	}

	void Control::ApplyLayout(bool dpiChanged, bool parentContentOriginChanged)
	{
		const bool hasNewLayout = YGNodeGetHasNewLayout(m_yogaNode);
		const bool firstLayout = !m_hasAppliedLayout;
		if (!hasNewLayout && !dpiChanged && !parentContentOriginChanged && !firstLayout)
		{
			return;
		}
		YGNodeSetHasNewLayout(m_yogaNode, false);
		m_hasAppliedLayout = true;

		if (int display = YGNodeStyleGetDisplay(m_yogaNode); display == YGDisplayNone)
		{
			if (m_elementVisual.IsVisible())
			{
				m_elementVisual.IsVisible(false);
			}
		}
		else
		{
			if (!m_elementVisual.IsVisible())
			{
				m_elementVisual.IsVisible(true);
			}
		}

		const Rect oldBounds = m_bounds;
		const Rect oldContent = m_contentBounds;
		const Thickness oldBorder = m_border;

		m_border = Thickness{
			YGNodeLayoutGetBorder(m_yogaNode, YGEdgeLeft),
			YGNodeLayoutGetBorder(m_yogaNode, YGEdgeTop),
			YGNodeLayoutGetBorder(m_yogaNode, YGEdgeRight),
			YGNodeLayoutGetBorder(m_yogaNode, YGEdgeBottom)};
		m_padding = Thickness{
			YGNodeLayoutGetPadding(m_yogaNode, YGEdgeLeft),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdgeTop),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdgeRight),
			YGNodeLayoutGetPadding(m_yogaNode, YGEdgeBottom)};
		m_margin = Thickness{
			YGNodeLayoutGetMargin(m_yogaNode, YGEdgeLeft),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdgeTop),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdgeRight),
			YGNodeLayoutGetMargin(m_yogaNode, YGEdgeBottom)};

		m_bounds = Rect{
			YGNodeLayoutGetLeft(m_yogaNode),
			YGNodeLayoutGetTop(m_yogaNode),
			YGNodeLayoutGetWidth(m_yogaNode), YGNodeLayoutGetHeight(m_yogaNode)};
		m_contentBounds = Rect{
			m_border.Left + m_padding.Left,
			m_border.Top + m_padding.Top,
			std::max(0.0f, m_bounds.Width - m_border.Left - m_border.Right - m_padding.Left - m_padding.Right),
			std::max(0.0f, m_bounds.Height - m_border.Top - m_border.Bottom - m_padding.Top - m_padding.Bottom)};

		m_layoutSlotSize = Size{
			m_bounds.Width + m_margin.Left + m_margin.Right,
			m_bounds.Height + m_margin.Top + m_margin.Bottom};

		const bool updateAllVisuals = firstLayout || dpiChanged;
		const bool sizeChanged = oldBounds.Width != m_bounds.Width || oldBounds.Height != m_bounds.Height;
		const bool positionChanged = oldBounds.X != m_bounds.X || oldBounds.Y != m_bounds.Y;
		const bool contentSizeChanged = oldContent.Width != m_contentBounds.Width ||
										oldContent.Height != m_contentBounds.Height;
		const bool contentOriginChanged = oldContent.X != m_contentBounds.X || oldContent.Y != m_contentBounds.Y;
		const bool borderChanged = oldBorder.Left != m_border.Left || oldBorder.Top != m_border.Top ||
								   oldBorder.Right != m_border.Right || oldBorder.Bottom != m_border.Bottom;
		const float scale = DpiScale();

		if (updateAllVisuals || positionChanged)
		{
			m_elementVisual.Offset({DipToPx(m_bounds.X + m_scrollOffset.X, scale),
									DipToPx(m_bounds.Y + m_scrollOffset.Y, scale), 0.0f});
		}
		if (updateAllVisuals || sizeChanged)
		{
			const float2 size{DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale)};
			m_elementVisual.Size(size);
			m_elementVisual.CenterPoint({size.x * 0.5f, size.y * 0.5f, 0.0f});
			OnVisualSizeChanged();
			SyncCornerRadius();
		}
		if (updateAllVisuals || borderChanged)
		{
			const float stroke = m_border.Left * scale;
			m_chromeShape.StrokeThickness(stroke);
			m_chromeShape.StrokeMiterLimit(std::max(1.0f, stroke));
			m_chromeGeometry.Offset({DipToPx(m_border.Left * 0.5f, scale), DipToPx(m_border.Top * 0.5f, scale)});
		}
		if (updateAllVisuals || sizeChanged || borderChanged)
		{
			m_chromeGeometry.Size({DipToPx(std::max(0.0f, m_bounds.Width - (m_border.Left + m_border.Right) * 0.5f), scale),
								   DipToPx(std::max(0.0f, m_bounds.Height - (m_border.Top + m_border.Bottom) * 0.5f), scale)});
		}
		if (updateAllVisuals || contentOriginChanged)
		{
			m_contentVisual.Offset({DipToPx(m_contentBounds.X, scale), DipToPx(m_contentBounds.Y, scale), 0.0f});
		}
		if (updateAllVisuals || contentSizeChanged)
		{
			m_contentVisual.Size({DipToPx(m_contentBounds.Width, scale), DipToPx(m_contentBounds.Height, scale)});
		}
		// 合成特效（如 Card 的投影 / 毛玻璃）按控件在父容器中的位置摆放，
		// 因此纯位置变化也必须重新同步，否则控件移动后特效会留在原处。
		if (updateAllVisuals || sizeChanged || positionChanged || borderChanged ||
			contentOriginChanged || contentSizeChanged)
		{
			SyncVisualEffectsOverride();
		}

		if (firstLayout || dpiChanged || contentSizeChanged)
		{
			MarkRenderDirty();
		}
		if (firstLayout || contentSizeChanged)
		{
			OnContentSizeChanged(ContentSize());
		}

		if (hasNewLayout || dpiChanged || contentOriginChanged || firstLayout)
		{
			const size_t childCount = YGNodeGetChildCount(m_yogaNode);
			for (size_t i = 0; i < childCount; ++i)
			{
				auto *child = static_cast<Control *>(YGNodeGetContext(YGNodeGetChild(m_yogaNode, i)));
				if (child)
				{
					child->ApplyLayout(dpiChanged, contentOriginChanged);
				}
			}
			OnLayoutApplied();
		}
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
				DipToPx(m_bounds.Y + offset.Y, scale), 0.0f});
		}
	}

	//====================================================================
	// Flex 子项属性（依赖属性）
	//====================================================================

	const DependencyProperty &Control::FlexGrowProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"FlexGrow", 0.0f, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetFlexGrow(control.m_yogaNode, control.FlexGrow());
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::FlexShrinkProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"FlexShrink", 0.0f, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetFlexShrink(control.m_yogaNode, control.FlexShrink());
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::FlexBasisProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"FlexBasis",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::AlignSelfProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::FlexAlign, Control>(
			L"AlignSelf", gui::FlexAlign::Auto, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetAlignSelf(control.m_yogaNode, detail::ToYogaAlign(control.AlignSelf()));
				control.InvalidateLayout(); });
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

	const DependencyProperty &Control::PositionProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::PositionType, Control>(
			L"Position", gui::PositionType::Relative, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetPositionType(control.m_yogaNode, ToYogaPositionType(control.Position()));
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::InsetProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionThickness, Control>(
			L"Inset",
			DimensionThickness{DimensionValue::Auto(), DimensionValue::Auto(),
							   DimensionValue::Auto(), DimensionValue::Auto()},
			[](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto &control = static_cast<Control &>(sender);
				const auto inset = control.GetValue<DimensionThickness>(InsetProperty());
				for (const auto edge : {gui::Edge::Left, gui::Edge::Top, gui::Edge::Right, gui::Edge::Bottom})
				{
					ApplyInsetEdge(control.m_yogaNode, edge, inset[edge]);
				}
				control.InvalidateLayout();
			});
		return p;
	}

	void Control::Position(gui::PositionType value)
	{
		SetValue(PositionProperty(), value);
	}
	gui::PositionType Control::Position() const { return GetValue<gui::PositionType>(PositionProperty()); }

	void Control::Inset(DimensionThickness value)
	{
		SetValue(InsetProperty(), value);
	}

	DimensionThickness Control::Inset() const
	{
		return GetValue<DimensionThickness>(InsetProperty());
	}

	void Control::Inset(gui::Edge edge, DimensionValue value)
	{
		DimensionThickness inset = GetValue<DimensionThickness>(InsetProperty());
		inset[edge] = value;
		Inset(inset);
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
		for (const Control *c = this; c != nullptr; c = c->m_parent)
		{
			// m_bounds 已是相对父控件边框盒的偏移，子控件视觉又直接挂在父的 childrenVisual(Offset=0) 上，
			// 因此这里只累加自身偏移，不再叠加父级 contentBounds。
			origin.X += static_cast<float>(c->m_bounds.X + c->m_scrollOffset.X);
			origin.Y += static_cast<float>(c->m_bounds.Y + c->m_scrollOffset.Y);
		}
		return origin;
	}

	Point Control::PointFromRoot(Point pointInRoot) const
	{
		const Point origin = PointToRoot(Point{});
		return Point{pointInRoot.X - origin.X, pointInRoot.Y - origin.Y};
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
		if ((!drawSelf && !renderChildren) || !m_hasAppliedLayout || Visibility() == gui::Visibility::Collapsed)
		{
			return;
		}

		m_renderDirty = false;
		m_renderSubtreeDirty = false; // 先清：画过程中新标脏的留给下一帧

		if (drawSelf)
		{
			RenderOverride(); // 只画自己
		}
		if (renderChildren)
		{
			DispatchRender(); // 容器遍历脏子元素
		}
	}

	//====================================================================
	// 命中测试与输入
	//====================================================================

	Control *Control::HitTest(Point pointInRoot)
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsHitTestVisible())
		{
			return nullptr;
		}

		const Point local = PointFromRoot(pointInRoot);
		const bool inside = m_bounds.Width > 0.0f && m_bounds.Height > 0.0f &&
							local.X >= 0.0f && local.Y >= 0.0f &&
							local.X <= m_bounds.Width && local.Y <= m_bounds.Height;
		return inside ? this : nullptr;
	}

	void Control::OnPointerMoved(PointerArgs &args)
	{
		// args.Position 已是本控件本地坐标。
		// 悬停态的主来源是宿主推送的 enter / leave（RaisePointerEntered / RaisePointerExited）；
		// 这里按本地坐标再算一次，覆盖"指针被捕获后拖到界外"这类不经过 enter/leave 的场景。
		// 右 / 下边界取开区间：相邻兄弟控件共用边界线，两侧都算“在内”会让
		// 旧控件收到补发的 move 后仍保持 hover，出现两个控件同时高亮
		const bool inside = args.Position.X >= 0.0f && args.Position.Y >= 0.0f &&
							args.Position.X < static_cast<float>(m_bounds.Width) &&
							args.Position.Y < static_cast<float>(m_bounds.Height);
		SetPseudoClass(PseudoClass::PointerOver, inside);
	}

	void Control::RaisePointer(PointerArgs &args, void (Control::*handler)(PointerArgs &))
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsEnabled())
		{
			return;
		}

		PointerArgs local = args;
		local.Position = PointFromRoot(args.PositionInRoot);
		(this->*handler)(local);
		args.Handled = local.Handled;
	}

	void Control::RaisePointerPressed(PointerArgs &args)
	{
		RaisePointer(args, &Control::OnPointerPressed);
	}

	void Control::RaisePointerMoved(PointerArgs &args)
	{
		RaisePointer(args, &Control::OnPointerMoved);
	}

	void Control::RaisePointerReleased(PointerArgs &args)
	{
		RaisePointer(args, &Control::OnPointerReleased);
	}

	void Control::RaisePointerWheel(PointerWheelArgs &args)
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsEnabled() || !IsHitTestVisible())
		{
			return;
		}

		PointerWheelArgs local = args;
		local.Position = PointFromRoot(args.PositionInRoot);
		OnPointerWheel(local);
		args.Handled = local.Handled;
	}

	void Control::RaisePointerEntered()
	{
		// 进入 / 离开与移动派生事件共用同一套可见性、禁用与命中可见性规则，
		// 避免隐藏或不可交互的控件收到悬停通知
		if (Visibility() == gui::Visibility::Collapsed || !IsEnabled() || !IsHitTestVisible())
		{
			return;
		}

		// 悬停态的唯一来源：宿主把本控件设为悬停目标时置 PointerOver
		SetPseudoClass(PseudoClass::PointerOver, true);
		OnPointerEntered();
	}

	void Control::RaisePointerExited()
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsEnabled() || !IsHitTestVisible())
		{
			return;
		}

		SetPseudoClass(PseudoClass::PointerOver, false);
		OnPointerExited();
	}

	//====================================================================
	// 依赖属性
	//
	// 属性描述符注册（默认值 + 变更回调）、CLR 包装 setter / getter，以及属性
	// 变化后对布局 / 合成视觉的失效处理。变更回调统一用 lambda 写在注册处
	// （lambda 处于 Control 成员函数上下文，可直接访问 protected 成员）。
	//====================================================================

	//==================== 尺寸约束 ====================

	const DependencyProperty &Control::WidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"Width",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::HeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"Height",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::MinWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MinWidth",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::MinHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MinHeight",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::MaxWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MaxWidth",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::MaxHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionValue, Control>(
			L"MaxHeight",
			DimensionValue::Auto(), [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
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
				control.InvalidateLayout(); });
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

	const DependencyProperty &Control::AspectRatioProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"AspectRatio", NaN, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				const double ratio = control.AspectRatio();
				YGNodeStyleSetAspectRatio(control.m_yogaNode,
					std::isfinite(ratio) ? static_cast<float>(ratio) : YGUndefined);
				control.InvalidateLayout(); });
		return p;
	}

	void Control::AspectRatio(double value)
	{
		const double ratio = (std::isfinite(value) && value > 0.0) ? value : NaN;
		const double current = AspectRatio();
		if ((std::isnan(current) && std::isnan(ratio)) || current == ratio)
			return;
		SetValue(AspectRatioProperty(), ratio);
	}
	double Control::AspectRatio() const { return GetValue<double>(AspectRatioProperty()); }

	//==================== 外边距 ====================

	const DependencyProperty &Control::MarginProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<DimensionThickness, Control>(
			L"Margin",
			DimensionThickness{DimensionValue::Point(0.0f), DimensionValue::Point(0.0f),
							   DimensionValue::Point(0.0f), DimensionValue::Point(0.0f)},
			[](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto &control = static_cast<Control &>(sender);
				const DimensionThickness margin = control.GetValue<DimensionThickness>(MarginProperty());
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Left, margin[gui::Edge::Left]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Top, margin[gui::Edge::Top]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Right, margin[gui::Edge::Right]);
				ApplyMarginEdge(control.m_yogaNode, gui::Edge::Bottom, margin[gui::Edge::Bottom]);
				control.InvalidateLayout();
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

	const DependencyProperty &Control::VisibilityProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Visibility, Control>(
			L"Visibility",
			gui::Visibility::Visible, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &e)
			{
				auto& control = static_cast<Control&>(sender);
				auto isVisible = std::any_cast<gui::Visibility>(e.NewValue);
				const auto display = ToYogaDisplay(DisplayModeFrom(isVisible));
				YGNodeStyleSetDisplay(control.m_yogaNode, display);
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::IsEnabledProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"IsEnabled",
			true, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				const bool enabled = control.IsEnabled();
				control.SetPseudoClass(PseudoClass::Disabled, !enabled);
				if (!enabled)
				{
					control.SetPseudoClass(PseudoClass::PointerOver, false);
					control.SetPseudoClass(PseudoClass::Pressed, false);
				} });
		return p;
	}

	const DependencyProperty &Control::IsHitTestVisibleProperty()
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

	const DependencyProperty &Control::ZIndexProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<int, Control>(
			L"ZIndex",
			0, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				// 纯视觉 / 命中顺序属性，不触发布局；由父容器重排叠放
				if (control.m_parent)
				{
					control.m_parent->OnChildZIndexChanged(control);
				} });
		return p;
	}

	void Control::ZIndex(int value) { SetValue(ZIndexProperty(), value); }
	int Control::ZIndex() const { return GetValue<int>(ZIndexProperty()); }

	const DependencyProperty &Control::BoxSizingProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::BoxSizing, Control>(
			L"BoxSizing",
			gui::BoxSizing::BorderBox, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				YGNodeStyleSetBoxSizing(control.m_yogaNode, ToYogaBoxSizing(control.BoxSizing()));
				control.InvalidateLayout(); });
		return p;
	}

	void Control::BoxSizing(gui::BoxSizing value) { SetValue(BoxSizingProperty(), value); }
	gui::BoxSizing Control::BoxSizing() const { return GetValue<gui::BoxSizing>(BoxSizingProperty()); }

	//==================== 标识与内边距 ====================

	const DependencyProperty &Control::NameProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<std::wstring, Control>(
			L"Name");
		return p;
	}

	const DependencyProperty &Control::PaddingProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<LengthThickness, Control>(
			L"Padding",
			LengthThickness{LengthValue::Point(0.0f), LengthValue::Point(0.0f),
							LengthValue::Point(0.0f), LengthValue::Point(0.0f)},
			[](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto &control = static_cast<Control &>(sender);
				// Yoga 默认 border-box：width 含 padding + border，与 WinUI 的元素尺寸语义一致。
				const LengthThickness padding = control.Padding();
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Left, padding[gui::Edge::Left]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Top, padding[gui::Edge::Top]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Right, padding[gui::Edge::Right]);
				ApplyPaddingEdge(control.m_yogaNode, gui::Edge::Bottom, padding[gui::Edge::Bottom]);
				control.InvalidateLayout();
			});
		return p;
	}

	const DependencyProperty &Control::BorderThicknessProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"BorderThickness",
			0.0f, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto &control = static_cast<Control &>(sender);
				const float border = control.BorderThickness();
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeLeft, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeTop, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeRight, border);
				YGNodeStyleSetBorder(control.m_yogaNode, YGEdgeBottom, border);
				control.InvalidateLayout(); });
		return p;
	}

	const DependencyProperty &Control::CornerRadiusProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"CornerRadius",
			0.0f, [](DependencyObject &sender, const DependencyPropertyChangedEventArgs &)
			{
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					// 纯视觉属性，不触发重排
					control.SyncCornerRadius();
				} });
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

	void Control::CornerRadius(float value) { SetValue(CornerRadiusProperty(), value); }
	float Control::CornerRadius() const { return GetValue<float>(CornerRadiusProperty()); }
} // namespace gui

