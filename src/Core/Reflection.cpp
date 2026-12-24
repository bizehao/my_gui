//====================================================================
// 反射注册（集中式）。结构说明见 include/gui/Core/Reflection.h。
//
// 注册内容：
//   * 元素类型（Panel / Card / Button / TextBlock / TextBox）以及它们的
//     全部可写属性 —— 依赖属性也在这里注册成 rttr property，标记语言
//     只需要一次按名查找；
//   * 元素工厂（"element_factory" 元数据）：控件不可拷贝，rttr 的
//     type::create() 用不了，工厂只能挂在类元数据上；
//   * 枚举名字表（标记属性值 ↔ 枚举）。
//
// 为什么集中一个文件：不动任何控件源文件；注册名（标记语言里的
// 元素名 / 属性名 / 枚举名）一处管完，随时可审查。
//====================================================================

#include "gui/Core/Reflection.h"

#include "gui/Core/ContentControl.h"
#include "gui/Core/Panel.h"
#include "gui/Controls/Button.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TextBox.h"

#include <rttr/registration.h>

#include <memory>
#include <string>
#include <string_view>

namespace
{
	using gui::Button;
	using gui::Card;
	using gui::ContentControl;
	using gui::Control;
	using gui::DimensionThickness;
	using gui::DimensionValue;
	using gui::LengthThickness;
	using gui::Panel;
	using gui::TextBlock;
	using gui::TextBox;

	/// 属性的读写访问器在控件里同名重载（读 / 写各一份），直接写 &T::X 会
	/// 二义；这里按声明的函数指针类型各取一份。rttr 要求 getter 返回类型与
	/// setter 参数类型完全一致，所以两者共用同一个 V（含 const std::wstring&）。
	template <typename T, typename V>
	struct Accessor
	{
		V (T::*get)() const;
		void (T::*set)(V);
	};

	//============================================================
	// Control：尺寸 / 布局 / 视觉效果（全部是依赖属性）
	//============================================================
	constexpr Accessor<Control, DimensionValue> kWidth{ &Control::Width, &Control::Width };
	constexpr Accessor<Control, DimensionValue> kHeight{ &Control::Height, &Control::Height };
	constexpr Accessor<Control, DimensionValue> kMinWidth{ &Control::MinWidth, &Control::MinWidth };
	constexpr Accessor<Control, DimensionValue> kMinHeight{ &Control::MinHeight, &Control::MinHeight };
	constexpr Accessor<Control, DimensionValue> kMaxWidth{ &Control::MaxWidth, &Control::MaxWidth };
	constexpr Accessor<Control, DimensionValue> kMaxHeight{ &Control::MaxHeight, &Control::MaxHeight };
	constexpr Accessor<Control, double> kAspectRatio{ &Control::AspectRatio, &Control::AspectRatio };
	constexpr Accessor<Control, float> kFlexGrow{ &Control::FlexGrow, &Control::FlexGrow };
	constexpr Accessor<Control, float> kFlexShrink{ &Control::FlexShrink, &Control::FlexShrink };
	constexpr Accessor<Control, DimensionValue> kFlexBasis{ &Control::FlexBasis, &Control::FlexBasis };
	constexpr Accessor<Control, gui::FlexAlign> kAlignSelf{ &Control::AlignSelf, &Control::AlignSelf };
	constexpr Accessor<Control, gui::PositionType> kPosition{ &Control::Position, &Control::Position };
	constexpr Accessor<Control, DimensionThickness> kInset{ &Control::Inset, &Control::Inset };
	constexpr Accessor<Control, DimensionThickness> kMargin{ &Control::Margin, &Control::Margin };
	constexpr Accessor<Control, gui::Visibility> kVisibility{ &Control::Visibility, &Control::Visibility };
	constexpr Accessor<Control, bool> kIsEnabled{ &Control::IsEnabled, &Control::IsEnabled };
	constexpr Accessor<Control, bool> kIsHitTestVisible{ &Control::IsHitTestVisible, &Control::IsHitTestVisible };
	constexpr Accessor<Control, int> kZIndex{ &Control::ZIndex, &Control::ZIndex };
	constexpr Accessor<Control, gui::BoxSizing> kBoxSizing{ &Control::BoxSizing, &Control::BoxSizing };
	constexpr Accessor<Control, std::wstring> kName{ &Control::Name, &Control::Name };
	constexpr Accessor<Control, gui::LengthThickness> kPadding{ &Control::Padding, &Control::Padding };
	constexpr Accessor<Control, float> kBorderThickness{ &Control::BorderThickness, &Control::BorderThickness };
	constexpr Accessor<Control, float> kCornerRadius{ &Control::CornerRadius, &Control::CornerRadius };

	//============================================================
	// ContentControl / Panel：容器
	//============================================================
	constexpr Accessor<ContentControl, bool> kClipToBounds{ &ContentControl::ClipToBounds, &ContentControl::ClipToBounds };

	constexpr Accessor<Panel, gui::Overflow> kOverflow{ &Panel::Overflow, &Panel::Overflow };
	constexpr Accessor<Panel, gui::FlexDirection> kFlexDirection{ &Panel::FlexDirection, &Panel::FlexDirection };
	constexpr Accessor<Panel, gui::FlexWrap> kWrap{ &Panel::Wrap, &Panel::Wrap };
	constexpr Accessor<Panel, gui::FlexJustify> kJustifyContent{ &Panel::JustifyContent, &Panel::JustifyContent };
	constexpr Accessor<Panel, gui::FlexAlign> kAlignItems{ &Panel::AlignItems, &Panel::AlignItems };
	constexpr Accessor<Panel, gui::FlexAlign> kAlignContent{ &Panel::AlignContent, &Panel::AlignContent };
	constexpr Accessor<Panel, float> kRowGap{ &Panel::RowGap, &Panel::RowGap };
	constexpr Accessor<Panel, float> kColumnGap{ &Panel::ColumnGap, &Panel::ColumnGap };

	//============================================================
	// Button：文案与文案样式（依赖属性；getter 与 setter 都按值传 wstring）
	//============================================================
	constexpr Accessor<Button, std::wstring> kButtonText{ &Button::Text, &Button::Text };
	constexpr Accessor<Button, float> kButtonFontSize{ &Button::FontSize, &Button::FontSize };
	constexpr Accessor<Button, gui::FontWeight> kButtonFontWeight{ &Button::FontWeight, &Button::FontWeight };
	constexpr Accessor<Button, std::wstring> kButtonFontFamily{ &Button::FontFamily, &Button::FontFamily };
	constexpr Accessor<Button, gui::Color> kButtonForeground{ &Button::Foreground, &Button::Foreground };
	constexpr Accessor<Button, bool> kButtonAccent{ &Button::IsAccent, &Button::Accent };

	//============================================================
	// TextBlock / TextBox：文案类属性（控件自己的成员变量，不是 DP）
	//============================================================
	constexpr Accessor<TextBlock, const std::wstring &> kTextBlockText{ &TextBlock::Text, &TextBlock::Text };
	constexpr Accessor<TextBlock, float> kTextBlockFontSize{ &TextBlock::FontSize, &TextBlock::FontSize };
	constexpr Accessor<TextBlock, gui::FontWeight> kTextBlockFontWeight{ &TextBlock::FontWeight, &TextBlock::FontWeight };
	constexpr Accessor<TextBlock, const std::wstring &> kTextBlockFontFamily{ &TextBlock::FontFamily, &TextBlock::FontFamily };
	constexpr Accessor<TextBlock, gui::Color> kTextBlockForeground{ &TextBlock::Foreground, &TextBlock::Foreground };

	constexpr Accessor<TextBox, const std::wstring &> kTextBoxText{ &TextBox::Text, &TextBox::Text };
	constexpr Accessor<TextBox, float> kTextBoxFontSize{ &TextBox::FontSize, &TextBox::FontSize };
	constexpr Accessor<TextBox, gui::FontWeight> kTextBoxFontWeight{ &TextBox::FontWeight, &TextBox::FontWeight };
	constexpr Accessor<TextBox, const std::wstring &> kTextBoxFontFamily{ &TextBox::FontFamily, &TextBox::FontFamily };
	constexpr Accessor<TextBox, gui::Color> kTextBoxForeground{ &TextBox::Foreground, &TextBox::Foreground };
	constexpr Accessor<TextBox, const std::wstring &> kTextBoxPlaceholder{ &TextBox::Placeholder, &TextBox::Placeholder };
	constexpr Accessor<TextBox, gui::Color> kTextBoxPlaceholderColor{ &TextBox::PlaceholderColor, &TextBox::PlaceholderColor };
	constexpr Accessor<TextBox, gui::Color> kTextBoxCaretColor{ &TextBox::CaretColor, &TextBox::CaretColor };
	constexpr Accessor<TextBox, gui::Color> kTextBoxSelectionBgColor{ &TextBox::SelectionBgColor, &TextBox::SelectionBgColor };
	constexpr Accessor<TextBox, gui::Color> kTextBoxFocusUnderlineColor{ &TextBox::FocusUnderlineColor, &TextBox::FocusUnderlineColor };

	/// 元素工厂不需要额外代码：元素类型登记默认构造时用
	/// policy::ctor::as_raw_ptr —— type::create() 直接 new 出裸指针，
	/// variant 不持所有权，调用方立刻交给 shared_ptr 接管。
	/// （控件不可拷贝 / 不可移动，默认的按值构造用不了。）
} // namespace

RTTR_REGISTRATION
{
	using namespace rttr;

	//================================================================
	// 元素类型与属性
	// 继承关系由控件里的 RTTR_ENABLE(...) 自动登记，rttr 会把基类的属性表
	// 合进派生类型：标记语言按元素类型查一次，就能拿到 Control 上声明的
	// 那些属性（Width / Padding / Visibility ...）。
	//================================================================
	registration::class_<Control>("Control")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Width", kWidth.get, kWidth.set)
		.property("Height", kHeight.get, kHeight.set)
		.property("MinWidth", kMinWidth.get, kMinWidth.set)
		.property("MinHeight", kMinHeight.get, kMinHeight.set)
		.property("MaxWidth", kMaxWidth.get, kMaxWidth.set)
		.property("MaxHeight", kMaxHeight.get, kMaxHeight.set)
		.property("AspectRatio", kAspectRatio.get, kAspectRatio.set)
		.property("FlexGrow", kFlexGrow.get, kFlexGrow.set)
		.property("FlexShrink", kFlexShrink.get, kFlexShrink.set)
		.property("FlexBasis", kFlexBasis.get, kFlexBasis.set)
		.property("AlignSelf", kAlignSelf.get, kAlignSelf.set)
		.property("Position", kPosition.get, kPosition.set)
		.property("Inset", kInset.get, kInset.set)
		.property("Margin", kMargin.get, kMargin.set)
		.property("Visibility", kVisibility.get, kVisibility.set)
		.property("IsEnabled", kIsEnabled.get, kIsEnabled.set)
		.property("IsHitTestVisible", kIsHitTestVisible.get, kIsHitTestVisible.set)
		.property("ZIndex", kZIndex.get, kZIndex.set)
		.property("BoxSizing", kBoxSizing.get, kBoxSizing.set)
		.property("Name", kName.get, kName.set)
		.property("Padding", kPadding.get, kPadding.set)
		.property("BorderThickness", kBorderThickness.get, kBorderThickness.set)
		.property("CornerRadius", kCornerRadius.get, kCornerRadius.set);

	registration::class_<ContentControl>("ContentControl")
		.property("ClipToBounds", kClipToBounds.get, kClipToBounds.set);

	registration::class_<Panel>("Panel")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Overflow", kOverflow.get, kOverflow.set)
		.property("FlexDirection", kFlexDirection.get, kFlexDirection.set)
		.property("Wrap", kWrap.get, kWrap.set)
		.property("JustifyContent", kJustifyContent.get, kJustifyContent.set)
		.property("AlignItems", kAlignItems.get, kAlignItems.set)
		.property("AlignContent", kAlignContent.get, kAlignContent.set)
		.property("RowGap", kRowGap.get, kRowGap.set)
		.property("ColumnGap", kColumnGap.get, kColumnGap.set);

	registration::class_<Card>("Card")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<Button>("Button")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Text", kButtonText.get, kButtonText.set)
		.property("FontSize", kButtonFontSize.get, kButtonFontSize.set)
		.property("FontWeight", kButtonFontWeight.get, kButtonFontWeight.set)
		.property("FontFamily", kButtonFontFamily.get, kButtonFontFamily.set)
		.property("Foreground", kButtonForeground.get, kButtonForeground.set)
		.property("Accent", kButtonAccent.get, kButtonAccent.set);

	registration::class_<TextBlock>("TextBlock")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Text", kTextBlockText.get, kTextBlockText.set)
		.property("FontSize", kTextBlockFontSize.get, kTextBlockFontSize.set)
		.property("FontWeight", kTextBlockFontWeight.get, kTextBlockFontWeight.set)
		.property("FontFamily", kTextBlockFontFamily.get, kTextBlockFontFamily.set)
		.property("Foreground", kTextBlockForeground.get, kTextBlockForeground.set);

	registration::class_<TextBox>("TextBox")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Text", kTextBoxText.get, kTextBoxText.set)
		.property("FontSize", kTextBoxFontSize.get, kTextBoxFontSize.set)
		.property("FontWeight", kTextBoxFontWeight.get, kTextBoxFontWeight.set)
		.property("FontFamily", kTextBoxFontFamily.get, kTextBoxFontFamily.set)
		.property("Foreground", kTextBoxForeground.get, kTextBoxForeground.set)
		.property("Placeholder", kTextBoxPlaceholder.get, kTextBoxPlaceholder.set)
		.property("PlaceholderColor", kTextBoxPlaceholderColor.get, kTextBoxPlaceholderColor.set)
		.property("CaretColor", kTextBoxCaretColor.get, kTextBoxCaretColor.set)
		.property("SelectionBgColor", kTextBoxSelectionBgColor.get, kTextBoxSelectionBgColor.set)
		.property("FocusUnderlineColor", kTextBoxFocusUnderlineColor.get, kTextBoxFocusUnderlineColor.set);

	//================================================================
	// 枚举名字表（标记属性值 ↔ 枚举）
	//================================================================
	registration::enumeration<gui::FlexDirection>("FlexDirection")(
		value("Row", gui::FlexDirection::Row),
		value("Column", gui::FlexDirection::Column),
		value("RowReverse", gui::FlexDirection::RowReverse),
		value("ColumnReverse", gui::FlexDirection::ColumnReverse));

	registration::enumeration<gui::FlexWrap>("FlexWrap")(
		value("NoWrap", gui::FlexWrap::NoWrap),
		value("Wrap", gui::FlexWrap::Wrap),
		value("WrapReverse", gui::FlexWrap::WrapReverse));

	registration::enumeration<gui::FlexJustify>("FlexJustify")(
		value("Start", gui::FlexJustify::Start),
		value("End", gui::FlexJustify::End),
		value("Center", gui::FlexJustify::Center),
		value("SpaceBetween", gui::FlexJustify::SpaceBetween),
		value("SpaceAround", gui::FlexJustify::SpaceAround),
		value("SpaceEvenly", gui::FlexJustify::SpaceEvenly));

	registration::enumeration<gui::FlexAlign>("FlexAlign")(
		value("Auto", gui::FlexAlign::Auto),
		value("Start", gui::FlexAlign::Start),
		value("End", gui::FlexAlign::End),
		value("Center", gui::FlexAlign::Center),
		value("Stretch", gui::FlexAlign::Stretch),
		value("Baseline", gui::FlexAlign::Baseline),
		value("SpaceBetween", gui::FlexAlign::SpaceBetween),
		value("SpaceAround", gui::FlexAlign::SpaceAround),
		value("SpaceEvenly", gui::FlexAlign::SpaceEvenly));

	registration::enumeration<gui::Visibility>("Visibility")(
		value("Visible", gui::Visibility::Visible),
		value("Collapsed", gui::Visibility::Collapsed));

	registration::enumeration<gui::Overflow>("Overflow")(
		value("Visible", gui::Overflow::Visible),
		value("Hidden", gui::Overflow::Hidden),
		value("Scroll", gui::Overflow::Scroll));

	registration::enumeration<gui::BoxSizing>("BoxSizing")(
		value("BorderBox", gui::BoxSizing::BorderBox),
		value("ContentBox", gui::BoxSizing::ContentBox));

	registration::enumeration<gui::PositionType>("PositionType")(
		value("Relative", gui::PositionType::Relative),
		value("Absolute", gui::PositionType::Absolute),
		value("Static", gui::PositionType::Static));

	registration::enumeration<gui::Orientation>("Orientation")(
		value("Horizontal", gui::Orientation::Horizontal),
		value("Vertical", gui::Orientation::Vertical));

	registration::enumeration<gui::FontWeight>("FontWeight")(
		value("Thin", gui::FontWeight::Thin),
		value("ExtraLight", gui::FontWeight::ExtraLight),
		value("Light", gui::FontWeight::Light),
		value("SemiLight", gui::FontWeight::SemiLight),
		value("Normal", gui::FontWeight::Normal),
		value("Medium", gui::FontWeight::Medium),
		value("SemiBold", gui::FontWeight::SemiBold),
		value("Bold", gui::FontWeight::Bold),
		value("ExtraBold", gui::FontWeight::ExtraBold),
		value("Black", gui::FontWeight::Black));
}

namespace gui
{
	namespace
	{
		/// 元素名就是 rttr 类名；名字是 ASCII，直接窄化即可
		rttr::type TypeByName(const std::wstring &name)
		{
			return rttr::type::get_by_name(std::string(name.begin(), name.end()));
		}

		/// 元素 = 已注册成 Control 派生类、且登记了默认构造的类。
		/// 基类（Control 自己、ContentControl）没有默认构造登记，不算元素。
		bool IsElementType(const rttr::type &type)
		{
			return type.is_valid()
				&& (type.is_derived_from(rttr::type::get<Control>()) || type == rttr::type::get<Control>())
				&& type.get_constructor().is_valid();
		}

		/// 用 rttr 的默认构造造控件。
		/// 元素类型登记构造时用了 policy::ctor::as_raw_ptr：type.create() 返回的是
		/// new 出来的裸指针，variant 不持所有权 —— 这里经 rttr::instance 做正规的
		/// 基类转换拿到 Control*，再立刻交给 shared_ptr 接管（~Control 是虚的，
		/// delete 走得到具体类型；shared_ptr 同时把 enable_shared_from_this 接上）。
		std::shared_ptr<Control> MakeFrom(const rttr::type &type)
		{
			if (!IsElementType(type))
			{
				return nullptr;
			}
			const rttr::variant created = type.create();
			if (!created.is_valid())
			{
				return nullptr;
			}
			bool success = false;
			Control *raw = created.convert<Control*>(&success);
			if (!success)
			{
				return nullptr;
			}
			return std::shared_ptr<Control>(raw);
		}
	} // namespace

	std::shared_ptr<Control> CreateElement(const std::wstring &name)
	{
		return MakeFrom(TypeByName(name));
	}

	rttr::type FindElementType(const std::wstring &name)
	{
		const rttr::type type = TypeByName(name);
		// 空名字查出来就是无效类型
		return IsElementType(type) ? type : rttr::detail::get_invalid_type();
	}
} // namespace gui
