//====================================================================
// 反射注册（集中式）。结构说明见 include/gui/Core/Reflection.h。
//
// 注册内容：
//   * 元素类型（Control 的各个派生控件）以及它们的全部可写属性 ——
//     依赖属性也在这里注册成 rttr property，标记语言只需要一次按名查找；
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
#include "gui/Controls/CalendarView.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/CheckBox.h"
#include "gui/Controls/Clock.h"
#include "gui/Controls/ColorPicker.h"
#include "gui/Controls/D3DView.h"
#include "gui/Controls/DatePicker.h"
#include "gui/Controls/GlassControls.h"
#include "gui/Controls/ImageView.h"
#include "gui/Controls/RadioButton.h"
#include "gui/Controls/ScrollView.h"
#include "gui/Controls/SelectableControl.h"
#include "gui/Controls/Slider.h"
#include "gui/Controls/SplitContainer.h"
#include "gui/Controls/Stepper.h"
#include "gui/Controls/Switch.h"
#include "gui/Controls/TabView.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TextBox.h"
#include "gui/Controls/TimePicker.h"
#include "gui/Controls/TreeView.h"
#include "gui/Controls/VirtualListView.h"
#include "gui/Util/DateTime.h"

#include <rttr/registration.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace
{
	using gui::Button;
	using gui::CalendarView;
	using gui::Card;
	using gui::CheckBox;
	using gui::Clock;
	using gui::ColorPicker;
	using gui::ContentControl;
	using gui::Control;
	using gui::D3DView;
	using gui::Date;
	using gui::DatePicker;
	using gui::DimensionThickness;
	using gui::DimensionValue;
	using gui::GlassButton;
	using gui::GlassCard;
	using gui::GlassCheckBox;
	using gui::GlassRadioButton;
	using gui::GlassSlider;
	using gui::GlassStepper;
	using gui::GlassSwitch;
	using gui::GlassTextBox;
	using gui::ImageView;
	using gui::LengthThickness;
	using gui::Panel;
	using gui::RadioButton;
	using gui::ScrollView;
	using gui::SelectableControl;
	using gui::Slider;
	using gui::SplitContainer;
	using gui::Stepper;
	using gui::Switch;
	using gui::TabView;
	using gui::TextBlock;
	using gui::TextBox;
	using gui::TimeOfDay;
	using gui::TimePicker;
	using gui::TreeView;
	using gui::VirtualListView;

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
	// Control：四态样式属性（background / borderColor / opacity × 四态）。
	// 标记语言里每项独立可写，互不覆盖；未写的项继续跟随主题默认值。
	//============================================================
	constexpr Accessor<Control, gui::Color> kBackground{ &Control::Background, &Control::Background };
	constexpr Accessor<Control, gui::Color> kBackgroundPointerOver{ &Control::BackgroundPointerOver, &Control::BackgroundPointerOver };
	constexpr Accessor<Control, gui::Color> kBackgroundPressed{ &Control::BackgroundPressed, &Control::BackgroundPressed };
	constexpr Accessor<Control, gui::Color> kBackgroundDisabled{ &Control::BackgroundDisabled, &Control::BackgroundDisabled };

	constexpr Accessor<Control, gui::Color> kBorderColor{ &Control::BorderColor, &Control::BorderColor };
	constexpr Accessor<Control, gui::Color> kBorderColorPointerOver{ &Control::BorderColorPointerOver, &Control::BorderColorPointerOver };
	constexpr Accessor<Control, gui::Color> kBorderColorPressed{ &Control::BorderColorPressed, &Control::BorderColorPressed };
	constexpr Accessor<Control, gui::Color> kBorderColorDisabled{ &Control::BorderColorDisabled, &Control::BorderColorDisabled };

	constexpr Accessor<Control, float> kOpacity{ &Control::Opacity, &Control::Opacity };
	constexpr Accessor<Control, float> kOpacityPointerOver{ &Control::OpacityPointerOver, &Control::OpacityPointerOver };
	constexpr Accessor<Control, float> kOpacityPressed{ &Control::OpacityPressed, &Control::OpacityPressed };
	constexpr Accessor<Control, float> kOpacityDisabled{ &Control::OpacityDisabled, &Control::OpacityDisabled };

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

	//============================================================
	// Card：毛玻璃（Shadow 是结构体，标记语言表达不了，不登记）
	//============================================================
	constexpr Accessor<Card, float> kCardBackdropBlur{ &Card::BackdropBlur, &Card::BackdropBlur };

	//============================================================
	// SelectableControl / RadioButton / Switch：选择类控件（依赖属性）。
	// CheckBox 没有自己的属性，全部来自 SelectableControl。
	//============================================================
	constexpr Accessor<SelectableControl, std::wstring> kSelectableText{ &SelectableControl::Text, &SelectableControl::Text };
	constexpr Accessor<SelectableControl, float> kSelectableFontSize{ &SelectableControl::FontSize, &SelectableControl::FontSize };
	constexpr Accessor<SelectableControl, gui::FontWeight> kSelectableFontWeight{ &SelectableControl::FontWeight, &SelectableControl::FontWeight };
	constexpr Accessor<SelectableControl, std::wstring> kSelectableFontFamily{ &SelectableControl::FontFamily, &SelectableControl::FontFamily };
	constexpr Accessor<SelectableControl, gui::Color> kSelectableForeground{ &SelectableControl::Foreground, &SelectableControl::Foreground };
	constexpr Accessor<SelectableControl, bool> kSelectableIsChecked{ &SelectableControl::IsChecked, &SelectableControl::IsChecked };

	constexpr Accessor<RadioButton, std::wstring> kRadioButtonGroupName{ &RadioButton::GroupName, &RadioButton::GroupName };

	constexpr Accessor<Switch, std::wstring> kSwitchText{ &Switch::Text, &Switch::Text };
	constexpr Accessor<Switch, gui::Color> kSwitchForeground{ &Switch::Foreground, &Switch::Foreground };
	constexpr Accessor<Switch, bool> kSwitchIsChecked{ &Switch::IsChecked, &Switch::IsChecked };

	constexpr Accessor<ImageView, std::wstring> kImageViewSource{ &ImageView::Source, &ImageView::Source };
	constexpr Accessor<ImageView, gui::Stretch> kImageViewStretch{ &ImageView::Stretch, &ImageView::Stretch };

	//============================================================
	// 滚动容器与分隔 / 标签 / 列表容器
	//============================================================
	constexpr Accessor<ScrollView, gui::ScrollMode> kScrollViewHorizontalScrollMode{ &ScrollView::HorizontalScrollMode, &ScrollView::HorizontalScrollMode };
	constexpr Accessor<ScrollView, gui::ScrollMode> kScrollViewVerticalScrollMode{ &ScrollView::VerticalScrollMode, &ScrollView::VerticalScrollMode };
	constexpr Accessor<ScrollView, gui::ScrollBarVisibility> kScrollViewHorizontalScrollBarVisibility{ &ScrollView::HorizontalScrollBarVisibility, &ScrollView::HorizontalScrollBarVisibility };
	constexpr Accessor<ScrollView, gui::ScrollBarVisibility> kScrollViewVerticalScrollBarVisibility{ &ScrollView::VerticalScrollBarVisibility, &ScrollView::VerticalScrollBarVisibility };

	constexpr Accessor<SplitContainer, gui::Orientation> kSplitContainerOrientation{ &SplitContainer::Orientation, &SplitContainer::Orientation };
	constexpr Accessor<SplitContainer, float> kSplitContainerSplitOffset{ &SplitContainer::SplitOffset, &SplitContainer::SplitOffset };
	constexpr Accessor<SplitContainer, float> kSplitContainerSplitterWidth{ &SplitContainer::SplitterWidth, &SplitContainer::SplitterWidth };
	constexpr Accessor<SplitContainer, float> kSplitContainerMinPane1Length{ &SplitContainer::MinPane1Length, &SplitContainer::MinPane1Length };
	constexpr Accessor<SplitContainer, float> kSplitContainerMinPane2Length{ &SplitContainer::MinPane2Length, &SplitContainer::MinPane2Length };

	constexpr Accessor<TabView, int> kTabViewSelectedIndex{ &TabView::SelectedIndex, &TabView::SelectedIndex };
	constexpr Accessor<TabView, float> kTabViewHeaderHeight{ &TabView::HeaderHeight, &TabView::HeaderHeight };

	constexpr Accessor<TreeView, float> kTreeViewRowHeight{ &TreeView::RowHeight, &TreeView::RowHeight };
	constexpr Accessor<TreeView, float> kTreeViewIndent{ &TreeView::Indent, &TreeView::Indent };
	constexpr Accessor<TreeView, float> kTreeViewScrollOffset{ &TreeView::ScrollOffset, &TreeView::ScrollOffset };

	constexpr Accessor<VirtualListView, int> kVirtualListViewSelectedIndex{ &VirtualListView::SelectedIndex, &VirtualListView::SelectedIndex };
	constexpr Accessor<VirtualListView, float> kVirtualListViewRowHeight{ &VirtualListView::RowHeight, &VirtualListView::RowHeight };
	constexpr Accessor<VirtualListView, float> kVirtualListViewScrollOffset{ &VirtualListView::ScrollOffset, &VirtualListView::ScrollOffset };

	//============================================================
	// 数值 / 颜色类控件
	//============================================================
	constexpr Accessor<Slider, double> kSliderMinimum{ &Slider::Minimum, &Slider::Minimum };
	constexpr Accessor<Slider, double> kSliderMaximum{ &Slider::Maximum, &Slider::Maximum };
	constexpr Accessor<Slider, double> kSliderValue{ &Slider::Value, &Slider::Value };
	constexpr Accessor<Slider, double> kSliderStepFrequency{ &Slider::StepFrequency, &Slider::StepFrequency };

	constexpr Accessor<Stepper, double> kStepperMinimum{ &Stepper::Minimum, &Stepper::Minimum };
	constexpr Accessor<Stepper, double> kStepperMaximum{ &Stepper::Maximum, &Stepper::Maximum };
	constexpr Accessor<Stepper, double> kStepperValue{ &Stepper::Value, &Stepper::Value };
	constexpr Accessor<Stepper, double> kStepperStep{ &Stepper::Step, &Stepper::Step };

	constexpr Accessor<ColorPicker, gui::Color> kColorPickerColor{ &ColorPicker::Color, &ColorPicker::Color };
	constexpr Accessor<ColorPicker, bool> kColorPickerIsAlphaEnabled{ &ColorPicker::IsAlphaEnabled, &ColorPicker::IsAlphaEnabled };

	//============================================================
	// 日期 / 时间类控件。
	// std::optional<Date> 这类属性 rttr 能读写，但标记语言的属性文本目前还
	// 不能解析成日期 / 时间（见 src/Markup/Markup.cpp 的 ValueToVariant），
	// 先登记以便反射侧统一读写。
	//============================================================
	constexpr Accessor<CalendarView, std::optional<Date>> kCalendarViewSelectedDate{ &CalendarView::SelectedDate, &CalendarView::SelectedDate };
	constexpr Accessor<CalendarView, std::optional<Date>> kCalendarViewMinDate{ &CalendarView::MinDate, &CalendarView::MinDate };
	constexpr Accessor<CalendarView, std::optional<Date>> kCalendarViewMaxDate{ &CalendarView::MaxDate, &CalendarView::MaxDate };
	constexpr Accessor<CalendarView, int> kCalendarViewFirstDayOfWeek{ &CalendarView::FirstDayOfWeek, &CalendarView::FirstDayOfWeek };

	constexpr Accessor<DatePicker, std::optional<Date>> kDatePickerDate{ &DatePicker::Date, &DatePicker::Date };
	constexpr Accessor<DatePicker, const std::wstring &> kDatePickerPlaceholderText{ &DatePicker::PlaceholderText, &DatePicker::PlaceholderText };
	constexpr Accessor<DatePicker, std::optional<Date>> kDatePickerMinDate{ &DatePicker::MinDate, &DatePicker::MinDate };
	constexpr Accessor<DatePicker, std::optional<Date>> kDatePickerMaxDate{ &DatePicker::MaxDate, &DatePicker::MaxDate };

	constexpr Accessor<TimePicker, std::optional<TimeOfDay>> kTimePickerTime{ &TimePicker::Time, &TimePicker::Time };
	constexpr Accessor<TimePicker, const std::wstring &> kTimePickerPlaceholderText{ &TimePicker::PlaceholderText, &TimePicker::PlaceholderText };
	constexpr Accessor<TimePicker, bool> kTimePickerUse24Hour{ &TimePicker::Use24Hour, &TimePicker::Use24Hour };

	//============================================================
	// Clock / D3DView：自绘类控件
	//============================================================
	constexpr Accessor<Clock, gui::Color> kClockDialColor{ &Clock::DialColor, &Clock::DialColor };
	constexpr Accessor<Clock, gui::Color> kClockTickColor{ &Clock::TickColor, &Clock::TickColor };
	constexpr Accessor<Clock, gui::Color> kClockHandColor{ &Clock::HandColor, &Clock::HandColor };
	constexpr Accessor<Clock, gui::Color> kClockSecondHandColor{ &Clock::SecondHandColor, &Clock::SecondHandColor };
	constexpr Accessor<Clock, bool> kClockShowSecondHand{ &Clock::ShowSecondHand, &Clock::ShowSecondHand };
	constexpr Accessor<Clock, uint32_t> kClockRefreshInterval{ &Clock::RefreshInterval, &Clock::RefreshInterval };

	constexpr Accessor<D3DView, float> kD3DViewTime{ &D3DView::Time, &D3DView::Time };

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
		.property("CornerRadius", kCornerRadius.get, kCornerRadius.set)
		.property("Background", kBackground.get, kBackground.set)
		.property("BackgroundPointerOver", kBackgroundPointerOver.get, kBackgroundPointerOver.set)
		.property("BackgroundPressed", kBackgroundPressed.get, kBackgroundPressed.set)
		.property("BackgroundDisabled", kBackgroundDisabled.get, kBackgroundDisabled.set)
		.property("BorderColor", kBorderColor.get, kBorderColor.set)
		.property("BorderColorPointerOver", kBorderColorPointerOver.get, kBorderColorPointerOver.set)
		.property("BorderColorPressed", kBorderColorPressed.get, kBorderColorPressed.set)
		.property("BorderColorDisabled", kBorderColorDisabled.get, kBorderColorDisabled.set)
		.property("Opacity", kOpacity.get, kOpacity.set)
		.property("OpacityPointerOver", kOpacityPointerOver.get, kOpacityPointerOver.set)
		.property("OpacityPressed", kOpacityPressed.get, kOpacityPressed.set)
		.property("OpacityDisabled", kOpacityDisabled.get, kOpacityDisabled.set);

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
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("BackdropBlur", kCardBackdropBlur.get, kCardBackdropBlur.set);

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
	// 其余控件：元素类型 + 可写属性
	// 只登记能用标记属性文本表达的值（数值 / 布尔 / 字符串 / 颜色 / 枚举）；
	// 回调（RenderItem 等）、内容子元素（Content / Pane1 等）、结构体
	// （Shadow / Material）、指针（SelectedNode）不登记。
	//================================================================


	// 抽象基类：只登记属性，不登记默认构造（不能单独创建，CheckBox /
	// RadioButton 通过 RTTR_ENABLE 继承它的属性表）
	registration::class_<SelectableControl>("SelectableControl")
		.property("Text", kSelectableText.get, kSelectableText.set)
		.property("FontSize", kSelectableFontSize.get, kSelectableFontSize.set)
		.property("FontWeight", kSelectableFontWeight.get, kSelectableFontWeight.set)
		.property("FontFamily", kSelectableFontFamily.get, kSelectableFontFamily.set)
		.property("Foreground", kSelectableForeground.get, kSelectableForeground.set)
		.property("IsChecked", kSelectableIsChecked.get, kSelectableIsChecked.set);

	registration::class_<CheckBox>("CheckBox")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<RadioButton>("RadioButton")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("GroupName", kRadioButtonGroupName.get, kRadioButtonGroupName.set);

	registration::class_<Switch>("Switch")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Text", kSwitchText.get, kSwitchText.set)
		.property("Foreground", kSwitchForeground.get, kSwitchForeground.set)
		.property("IsChecked", kSwitchIsChecked.get, kSwitchIsChecked.set);

	registration::class_<ImageView>("ImageView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Source", kImageViewSource.get, kImageViewSource.set)
		.property("Stretch", kImageViewStretch.get, kImageViewStretch.set);

	registration::class_<ScrollView>("ScrollView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("HorizontalScrollMode", kScrollViewHorizontalScrollMode.get, kScrollViewHorizontalScrollMode.set)
		.property("VerticalScrollMode", kScrollViewVerticalScrollMode.get, kScrollViewVerticalScrollMode.set)
		.property("HorizontalScrollBarVisibility", kScrollViewHorizontalScrollBarVisibility.get, kScrollViewHorizontalScrollBarVisibility.set)
		.property("VerticalScrollBarVisibility", kScrollViewVerticalScrollBarVisibility.get, kScrollViewVerticalScrollBarVisibility.set);

	registration::class_<SplitContainer>("SplitContainer")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Orientation", kSplitContainerOrientation.get, kSplitContainerOrientation.set)
		.property("SplitOffset", kSplitContainerSplitOffset.get, kSplitContainerSplitOffset.set)
		.property("SplitterWidth", kSplitContainerSplitterWidth.get, kSplitContainerSplitterWidth.set)
		.property("MinPane1Length", kSplitContainerMinPane1Length.get, kSplitContainerMinPane1Length.set)
		.property("MinPane2Length", kSplitContainerMinPane2Length.get, kSplitContainerMinPane2Length.set);

	registration::class_<TabView>("TabView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("SelectedIndex", kTabViewSelectedIndex.get, kTabViewSelectedIndex.set)
		.property("HeaderHeight", kTabViewHeaderHeight.get, kTabViewHeaderHeight.set);

	registration::class_<TreeView>("TreeView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("RowHeight", kTreeViewRowHeight.get, kTreeViewRowHeight.set)
		.property("Indent", kTreeViewIndent.get, kTreeViewIndent.set)
		.property("ScrollOffset", kTreeViewScrollOffset.get, kTreeViewScrollOffset.set);

	registration::class_<VirtualListView>("VirtualListView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("SelectedIndex", kVirtualListViewSelectedIndex.get, kVirtualListViewSelectedIndex.set)
		.property("RowHeight", kVirtualListViewRowHeight.get, kVirtualListViewRowHeight.set)
		.property("ScrollOffset", kVirtualListViewScrollOffset.get, kVirtualListViewScrollOffset.set);

	registration::class_<Slider>("Slider")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Minimum", kSliderMinimum.get, kSliderMinimum.set)
		.property("Maximum", kSliderMaximum.get, kSliderMaximum.set)
		.property("Value", kSliderValue.get, kSliderValue.set)
		.property("StepFrequency", kSliderStepFrequency.get, kSliderStepFrequency.set);

	registration::class_<Stepper>("Stepper")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Minimum", kStepperMinimum.get, kStepperMinimum.set)
		.property("Maximum", kStepperMaximum.get, kStepperMaximum.set)
		.property("Value", kStepperValue.get, kStepperValue.set)
		.property("Step", kStepperStep.get, kStepperStep.set);

	registration::class_<ColorPicker>("ColorPicker")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Color", kColorPickerColor.get, kColorPickerColor.set)
		.property("IsAlphaEnabled", kColorPickerIsAlphaEnabled.get, kColorPickerIsAlphaEnabled.set);

	registration::class_<CalendarView>("CalendarView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("SelectedDate", kCalendarViewSelectedDate.get, kCalendarViewSelectedDate.set)
		.property("MinDate", kCalendarViewMinDate.get, kCalendarViewMinDate.set)
		.property("MaxDate", kCalendarViewMaxDate.get, kCalendarViewMaxDate.set)
		.property("FirstDayOfWeek", kCalendarViewFirstDayOfWeek.get, kCalendarViewFirstDayOfWeek.set);

	registration::class_<DatePicker>("DatePicker")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Date", kDatePickerDate.get, kDatePickerDate.set)
		.property("PlaceholderText", kDatePickerPlaceholderText.get, kDatePickerPlaceholderText.set)
		.property("MinDate", kDatePickerMinDate.get, kDatePickerMinDate.set)
		.property("MaxDate", kDatePickerMaxDate.get, kDatePickerMaxDate.set);

	registration::class_<TimePicker>("TimePicker")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Time", kTimePickerTime.get, kTimePickerTime.set)
		.property("PlaceholderText", kTimePickerPlaceholderText.get, kTimePickerPlaceholderText.set)
		.property("Use24Hour", kTimePickerUse24Hour.get, kTimePickerUse24Hour.set);

	registration::class_<Clock>("Clock")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("DialColor", kClockDialColor.get, kClockDialColor.set)
		.property("TickColor", kClockTickColor.get, kClockTickColor.set)
		.property("HandColor", kClockHandColor.get, kClockHandColor.set)
		.property("SecondHandColor", kClockSecondHandColor.get, kClockSecondHandColor.set)
		.property("ShowSecondHand", kClockShowSecondHand.get, kClockShowSecondHand.set)
		.property("RefreshInterval", kClockRefreshInterval.get, kClockRefreshInterval.set);

	registration::class_<D3DView>("D3DView")
		.constructor<>()(policy::ctor::as_raw_ptr)
		.property("Time", kD3DViewTime.get, kD3DViewTime.set);

	//================================================================
	// 毛玻璃控件：行为与属性全部继承自各自的基类，这里只换视觉处理，
	// 因此只登记元素类型（Material 是结构体，标记语言表达不了）。
	//================================================================
	registration::class_<GlassButton>("GlassButton")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassCard>("GlassCard")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassSlider>("GlassSlider")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassSwitch>("GlassSwitch")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassCheckBox>("GlassCheckBox")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassRadioButton>("GlassRadioButton")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassTextBox>("GlassTextBox")
		.constructor<>()(policy::ctor::as_raw_ptr);

	registration::class_<GlassStepper>("GlassStepper")
		.constructor<>()(policy::ctor::as_raw_ptr);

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

	registration::enumeration<gui::Stretch>("Stretch")(
		value("None", gui::Stretch::None),
		value("Fill", gui::Stretch::Fill),
		value("Uniform", gui::Stretch::Uniform),
		value("UniformToFill", gui::Stretch::UniformToFill));

	registration::enumeration<gui::ScrollMode>("ScrollMode")(
		value("Enabled", gui::ScrollMode::Enabled),
		value("Disabled", gui::ScrollMode::Disabled),
		value("Auto", gui::ScrollMode::Auto));

	registration::enumeration<gui::ScrollBarVisibility>("ScrollBarVisibility")(
		value("Auto", gui::ScrollBarVisibility::Auto),
		value("Visible", gui::ScrollBarVisibility::Visible),
		value("Hidden", gui::ScrollBarVisibility::Hidden),
		value("Disabled", gui::ScrollBarVisibility::Disabled));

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
