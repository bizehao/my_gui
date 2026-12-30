#pragma once

// gui::ui —— 声明式界面构建 DSL（header-only，嵌入式 C++ Builder）。
//
// 设计目标：
//   * 消除 make_shared + 逐个 setter + 手写 AddChild 的样板代码；
//   * 树结构用 .Children({...}) 表达，声明式、可读；
//   * 零解析器、类型安全：Node<T> 只是转调 Control/Panel/Button/TextBlock
//     已有的 setter，不修改任何现有控件接口；
//   * 控件专属方法（Text/OnClick/Children/Layout 等）用 C++20 requires 约束，
//     只在对应类型上可见，调错类型直接编译报错。
//
// 用法：
//   using namespace gui::ui;
//   wnd.RootPanel()->AddChild(
//       Panel_(Stack_(Vertical, 10))
//           .Center()
//           .Padding(10)
//           .Background("#77565596")
//           .Border(2, "#9649F2")
//           .Children({
//               Rect_().Size(60, 60).Center().Background("#FF8675"),
//               Button_(L"OK").OnClick([] { /* ... */ }),
//           })
//   );
//
// 必须在 UI 线程使用（与底层控件一致）。

#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <winrt/base.h>

#include "gui/Core/Control.h"
#include "gui/Rendering/Glass.h"
#include "gui/Core/Panel.h"
#include "gui/Core/Types.h"
#include "gui/Animation/HoverAnimation.h"
#include "gui/Controls/Button.h"
#include "gui/Controls/GlassControls.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/Clock.h"
#include "gui/Controls/D3DView.h"
#include "gui/Controls/ScrollView.h"
#include "gui/Controls/ImageView.h"
#include "gui/Controls/SplitContainer.h"
#include "gui/Controls/Slider.h"
#include "gui/Controls/Stepper.h"
#include "gui/Controls/ColorPicker.h"
#include "gui/Controls/CalendarView.h"
#include "gui/Controls/DatePicker.h"
#include "gui/Controls/TimePicker.h"
#include "gui/Controls/TabView.h"
#include "gui/Controls/VirtualListView.h"
#include "gui/Controls/TreeView.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TextBox.h"
#include "gui/Controls/CheckBox.h"
#include "gui/Controls/RadioButton.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

namespace gui::ui
{
	// -- 短别名，避免 gui::FlexAlign:: 长前缀 --
	using gui::Orientation;
	// 方向枚举无同名冲突，直接导入：Horizontal / Vertical
	using enum gui::Orientation;

	// 伪类状态：样式属性可指定第二个参数应用到 normal / pointerOver / pressed / disabled。
	// 用法：.Background(color, PseudoClass::PointerOver)；省略第二个参数即 normal。
	using gui::PseudoClass;
	using enum gui::PseudoClass;

	// Flex 相关枚举：FlexDirection::Row / FlexAlign::Center / ...
	using gui::FlexAlign;
	using gui::FlexDirection;
	using gui::FlexJustify;
	using gui::FlexWrap;

	// 窄串 hex → 宽串（hex 是 ASCII，直接逐字符扩展即可）。让 DSL 同时接受 "#fff" 和 L"#fff"。
	inline std::wstring HexToWide(std::string_view s)
	{
		std::wstring w;
		w.reserve(s.size());
		for (char c : s) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
		return w;
	}

	//==================================================================
	// Node<T>：薄包装，持有一个 shared_ptr<T>，链式 setter 返回 *this。
	// 隐式转换为 shared_ptr<Control>，可直接喂给 Panel::AddChild / Children。
	//==================================================================

	template <class D>
	struct Node
	{
		D& get_self()
		{
			return *static_cast<D*>(this);
		}

		// 取出底层控件指针（供 code-behind 后续操作）
		auto* operator->() noexcept { return get_self().self.get(); }
		auto& operator*() noexcept { return *get_self().self; }
		explicit operator bool() noexcept { return static_cast<bool>(get_self().self); }

		// 隐式转换：喂给 AddChild / Children({...}) 的关键
		operator std::shared_ptr<gui::Control>() { return get_self().self; }

		//==================== 尺寸 ====================

		D& Width(gui::DimensionValue v) { get_self().self->Width(v); return get_self(); }
		D& Height(gui::DimensionValue v) { get_self().self->Height(v); return get_self(); }
		/// 数值简写，等价于 DimensionValue::Point
		D& Width(double v) { return Width(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& Height(double v) { return Height(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& Size(double w, double h) { Width(w); Height(h); return get_self(); }

		D& MinWidth(gui::DimensionValue v) { get_self().self->MinWidth(v); return get_self(); }
		D& MinHeight(gui::DimensionValue v) { get_self().self->MinHeight(v); return get_self(); }
		D& MinWidth(double v) { return MinWidth(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& MinHeight(double v) { return MinHeight(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& MinSize(double w, double h) { MinWidth(w); MinHeight(h); return get_self(); }

		D& MaxWidth(gui::DimensionValue v) { get_self().self->MaxWidth(v); return get_self(); }
		D& MaxHeight(gui::DimensionValue v) { get_self().self->MaxHeight(v); return get_self(); }
		D& MaxWidth(double v) { return MaxWidth(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& MaxHeight(double v) { return MaxHeight(gui::DimensionValue::Point(static_cast<float>(v))); }
		D& MaxSize(double w, double h) { MaxWidth(w); MaxHeight(h); return get_self(); }

		/// 宽高比（width / height），RN 的 aspectRatio
		D& AspectRatio(double v) { get_self().self->AspectRatio(v); return get_self(); }

		//==================== 定位 ====================

		D& Position(gui::PositionType value) { get_self().self->Position(value); return get_self(); }
		D& Inset(gui::DimensionThickness value) { get_self().self->Inset(value); return get_self(); }
		D& Inset(gui::Edge edge, gui::DimensionValue value) { get_self().self->Inset(edge, value); return get_self(); }

		//==================== 对齐 / 边距 ====================

		// 常用对齐快捷方式（均落到 alignSelf，Auto 表示沿用容器 AlignItems）
		D& Center() { return AlignSelf(FlexAlign::Center); }
		D& Stretch() { return AlignSelf(FlexAlign::Stretch); }
		D& Left() { return AlignSelf(FlexAlign::Start); }
		D& Right() { return AlignSelf(FlexAlign::End); }
		D& Top() { return AlignSelf(FlexAlign::Start); }
		D& Bottom() { return AlignSelf(FlexAlign::End); }

		D& Margin(gui::DimensionThickness m) { get_self().self->Margin(m); return get_self(); }
		D& Margin(float v)
		{
			const auto value = gui::DimensionValue::Point(v);
			return Margin(gui::DimensionThickness{ value, value, value, value });
		}

		/// 单边外边距：edge 指定边，value 指定 像素 / 百分比 / Auto
		D& Margin(gui::Edge edge, gui::DimensionValue v) { get_self().self->Margin(edge, v); return get_self(); }

		D& Padding(gui::LengthThickness p) { get_self().self->Padding(p); return get_self(); }
		D& Padding(float v) { return Padding(gui::LengthThickness::All(gui::LengthValue::Point(v))); }

		//==================== Flex 子项 ====================

		/// 主轴剩余空间的放大比例（设置后自动可收缩，等价于 RN 的 flex: 1）
		D& Grow(float v) { get_self().self->FlexGrow(v); if (v > 0.0f) get_self().self->FlexShrink(1.0f); return get_self(); }
		/// 空间不足时的收缩比例
		D& Shrink(float v) { get_self().self->FlexShrink(v); return get_self(); }
		/// 主轴基准尺寸：Auto / 像素 / 百分比
		D& Basis(gui::DimensionValue v) { get_self().self->FlexBasis(v); return get_self(); }
		D& Basis(double v) { return Basis(gui::DimensionValue::Point(static_cast<float>(v))); }
		/// 交叉轴对齐覆盖
		D& AlignSelf(FlexAlign v) { get_self().self->AlignSelf(v); return get_self(); }

		//==================== 样式 ====================

		D& Background(gui::Color c) { return Background(c, gui::PseudoClass::None); }
		D& Background(gui::Color c, gui::PseudoClass state)
		{
			const auto &control = get_self().self;
			if (gui::PseudoClassContains(state, gui::PseudoClass::Disabled)) control->BackgroundDisabled(c);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::Pressed)) control->BackgroundPressed(c);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::PointerOver)) control->BackgroundPointerOver(c);
			else control->Background(c);
			return get_self();
		}
		D& Background(std::wstring_view hex) { return Background(gui::Colors::FromHex(std::wstring(hex))); }
		D& Background(std::wstring_view hex, gui::PseudoClass state) { return Background(gui::Colors::FromHex(std::wstring(hex)), state); }
		D& Background(std::string_view hex) { return Background(gui::Colors::FromHex(HexToWide(hex))); }
		D& Background(std::string_view hex, gui::PseudoClass state) { return Background(gui::Colors::FromHex(HexToWide(hex)), state); }

		D& BorderColor(gui::Color c) { return BorderColor(c, gui::PseudoClass::None); }
		D& BorderColor(gui::Color c, gui::PseudoClass state)
		{
			const auto &control = get_self().self;
			if (gui::PseudoClassContains(state, gui::PseudoClass::Disabled)) control->BorderColorDisabled(c);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::Pressed)) control->BorderColorPressed(c);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::PointerOver)) control->BorderColorPointerOver(c);
			else control->BorderColor(c);
			return get_self();
		}
		D& BorderColor(std::wstring_view hex) { return BorderColor(gui::Colors::FromHex(std::wstring(hex))); }
		D& BorderColor(std::wstring_view hex, gui::PseudoClass state) { return BorderColor(gui::Colors::FromHex(std::wstring(hex)), state); }
		D& BorderColor(std::string_view hex) { return BorderColor(gui::Colors::FromHex(HexToWide(hex))); }
		D& BorderColor(std::string_view hex, gui::PseudoClass state) { return BorderColor(gui::Colors::FromHex(HexToWide(hex)), state); }
		D& BorderThickness(float t) { get_self().self->BorderThickness(t); return get_self(); }
		/// 边框厚度 + 颜色一次设置（颜色写入 normal 态）
		D& Border(float t, gui::Color c) { return BorderThickness(t).BorderColor(c); }
		D& Border(float t, std::wstring_view hex) { return Border(t, gui::Colors::FromHex(std::wstring(hex))); }
		D& Border(float t, std::string_view hex) { return Border(t, gui::Colors::FromHex(HexToWide(hex))); }

		D& Corner(float r) { get_self().self->CornerRadius(r); return get_self(); }
		D& GlassBackdrop(gui::GlassPainter painter) { gui::Glass::SetBackdrop(*get_self().self, std::move(painter)); return get_self(); }
		D& Opacity(float o) { return Opacity(o, gui::PseudoClass::None); }
		D& Opacity(float o, gui::PseudoClass state)
		{
			const auto &control = get_self().self;
			if (gui::PseudoClassContains(state, gui::PseudoClass::Disabled)) control->OpacityDisabled(o);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::Pressed)) control->OpacityPressed(o);
			else if (gui::PseudoClassContains(state, gui::PseudoClass::PointerOver)) control->OpacityPointerOver(o);
			else control->Opacity(o);
			return get_self();
		}
		D& Visible(bool v) { get_self().self->Visibility(v ? gui::Visibility::Visible : gui::Visibility::Collapsed); return get_self(); }
		D& Enabled(bool e) { get_self().self->IsEnabled(e); return get_self(); }
		D& HitTestVisible(bool v) { get_self().self->IsHitTestVisible(v); return get_self(); }
		template <class T = D> requires requires(T& node) { node.self->ClipToBounds(true); }
		D& ClipToBounds(bool v) { get_self().self->ClipToBounds(v); return get_self(); }
		D& Name(std::wstring n) { get_self().self->Name(std::move(n)); return get_self(); }

		//==================== 视觉效果 ====================

		/// 悬停时弹簧缩放到 factor（例如 1.03），底层是附加属性 HoverAnimation
		D& HoverScale(float factor)
		{
			gui::HoverAnimation::SetScale(*get_self().self, factor);
			return get_self();
		}

		//==================== 逃生口 ====================

		/// 直接拿底层控件引用做 DSL 未镜像的设置，无需在 Dsl.h 里补方法：
		///   Button_(L"OK").With([](gui::Button& b) { b.SomeSetter(...); })
		template <class F>
		D& With(F&& fn)
		{
			fn(*get_self().self);
			return get_self();
		}
	};

	struct ControlNode : public Node<ControlNode>
	{
		std::shared_ptr<gui::Control> self = std::make_shared<gui::Control>();
	};

	struct ButtonNode : public Node<ButtonNode>
	{
		std::shared_ptr<gui::Button> self = std::make_shared<gui::Button>();

		ButtonNode& Text(const std::wstring& s)
		{
			self->Text(s); return *this;
		}

		// 字体相关：仅 TextBlock
		ButtonNode& FontSize(float v)
		{
			self->FontSize(v); return *this;
		}

		ButtonNode& FontWeight(gui::FontWeight v)
		{
			self->FontWeight(v); return *this;
		}

		/// 强调按钮（WinUI AccentButtonStyle）
		ButtonNode& Accent(bool v = true)
		{
			self->Accent(v); return *this;
		}

		ButtonNode& FontFamily(const std::wstring& v)
		{
			self->FontFamily(v); return *this;
		}


		ButtonNode& Foreground(gui::Color c)
		{
			self->Foreground(c); return *this;
		}

		ButtonNode& Foreground(std::wstring_view hex)
		{
			return Foreground(gui::Colors::FromHex(std::wstring(hex)));
		}

		ButtonNode& Foreground(std::string_view hex)
		{
			return Foreground(gui::Colors::FromHex(HexToWide(hex)));
		}

		// 点击：仅 Button
		ButtonNode& OnClick(winrt::delegate<> cb)
		{
			self->Click(std::move(cb)); return *this;
		}
	};

	struct GlassButtonNode : public Node<GlassButtonNode>
	{
		std::shared_ptr<gui::GlassButton> self = std::make_shared<gui::GlassButton>();
		GlassButtonNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		GlassButtonNode& FontSize(float v) { self->FontSize(v); return *this; }
		GlassButtonNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		GlassButtonNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }
		GlassButtonNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		GlassButtonNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		GlassButtonNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }
		GlassButtonNode& Accent(bool v = true) { self->Accent(v); return *this; }
		GlassButtonNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
		GlassButtonNode& OnClick(winrt::delegate<> cb) { self->Click(std::move(cb)); return *this; }
	};

	struct CheckBoxNode : public Node<CheckBoxNode>
	{
		std::shared_ptr<gui::CheckBox> self = std::make_shared<gui::CheckBox>();

		CheckBoxNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		CheckBoxNode& IsChecked(bool v) { self->IsChecked(v); return *this; }

		CheckBoxNode& FontSize(float v) { self->FontSize(v); return *this; }
		CheckBoxNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		CheckBoxNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		CheckBoxNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		CheckBoxNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		CheckBoxNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		CheckBoxNode& OnCheckedChanged(winrt::delegate<bool> cb)
		{
			self->CheckedChanged(std::move(cb)); return *this;
		}
	};

	struct GlassCheckBoxNode : public Node<GlassCheckBoxNode>
	{
		std::shared_ptr<gui::GlassCheckBox> self = std::make_shared<gui::GlassCheckBox>();

		GlassCheckBoxNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		GlassCheckBoxNode& IsChecked(bool v) { self->IsChecked(v); return *this; }

		GlassCheckBoxNode& FontSize(float v) { self->FontSize(v); return *this; }
		GlassCheckBoxNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		GlassCheckBoxNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		GlassCheckBoxNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		GlassCheckBoxNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		GlassCheckBoxNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		GlassCheckBoxNode& OnCheckedChanged(winrt::delegate<bool> cb)
		{
			self->CheckedChanged(std::move(cb)); return *this;
		}

		GlassCheckBoxNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
	};

	struct RadioButtonNode : public Node<RadioButtonNode>
	{
		std::shared_ptr<gui::RadioButton> self = std::make_shared<gui::RadioButton>();

		RadioButtonNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		RadioButtonNode& IsChecked(bool v) { self->IsChecked(v); return *this; }
		/// 组名：同一父容器下同名单选框互斥
		RadioButtonNode& GroupName(const std::wstring& v) { self->GroupName(v); return *this; }

		RadioButtonNode& FontSize(float v) { self->FontSize(v); return *this; }
		RadioButtonNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		RadioButtonNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		RadioButtonNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		RadioButtonNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		RadioButtonNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		RadioButtonNode& OnCheckedChanged(winrt::delegate<bool> cb)
		{
			self->CheckedChanged(std::move(cb)); return *this;
		}
	};

	struct GlassRadioButtonNode : public Node<GlassRadioButtonNode>
	{
		std::shared_ptr<gui::GlassRadioButton> self = std::make_shared<gui::GlassRadioButton>();

		GlassRadioButtonNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		GlassRadioButtonNode& IsChecked(bool v) { self->IsChecked(v); return *this; }
		/// 组名：同一父容器下同名单选框互斥
		GlassRadioButtonNode& GroupName(const std::wstring& v) { self->GroupName(v); return *this; }

		GlassRadioButtonNode& FontSize(float v) { self->FontSize(v); return *this; }
		GlassRadioButtonNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		GlassRadioButtonNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		GlassRadioButtonNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		GlassRadioButtonNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		GlassRadioButtonNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		GlassRadioButtonNode& OnCheckedChanged(winrt::delegate<bool> cb)
		{
			self->CheckedChanged(std::move(cb)); return *this;
		}

		GlassRadioButtonNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
	};

	struct SwitchNode : public Node<SwitchNode>
	{
		std::shared_ptr<gui::Switch> self = std::make_shared<gui::Switch>();
		SwitchNode& Text(const std::wstring& value) { self->Text(value); return *this; }
		SwitchNode& IsChecked(bool v) { self->IsChecked(v); return *this; }
		SwitchNode& OnCheckedChanged(winrt::delegate<bool> cb) { self->CheckedChanged(std::move(cb)); return *this; }
		SwitchNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		SwitchNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		SwitchNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }
	};

	inline SwitchNode Switch_(const std::wstring& label = {})
	{
		SwitchNode node;
		node.self->Text(label);
		return node;
	}

	struct GlassSwitchNode : public Node<GlassSwitchNode>
	{
		std::shared_ptr<gui::GlassSwitch> self = std::make_shared<gui::GlassSwitch>();
		GlassSwitchNode& Text(const std::wstring& value) { self->Text(value); return *this; }
		GlassSwitchNode& IsChecked(bool v) { self->IsChecked(v); return *this; }
		GlassSwitchNode& OnCheckedChanged(winrt::delegate<bool> cb) { self->CheckedChanged(std::move(cb)); return *this; }
		GlassSwitchNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		GlassSwitchNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		GlassSwitchNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }
		GlassSwitchNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
	};

	inline GlassSwitchNode GlassSwitch_(const std::wstring& label = {}, gui::GlassMaterial material = {})
	{
		GlassSwitchNode node;
		node.self->Text(label);
		node.self->Material(material);
		return node;
	}

	struct SliderNode : public Node<SliderNode>
	{
		std::shared_ptr<gui::Slider> self = std::make_shared<gui::Slider>();

		SliderNode& Minimum(double v) { self->Minimum(v); return *this; }
		SliderNode& Maximum(double v) { self->Maximum(v); return *this; }
		SliderNode& Value(double v) { self->Value(v); return *this; }
		SliderNode& StepFrequency(double v) { self->StepFrequency(v); return *this; }

		SliderNode& OnValueChanged(winrt::delegate<double> cb)
		{
			self->ValueChanged(std::move(cb)); return *this;
		}
	};

	struct GlassSliderNode : public Node<GlassSliderNode>
	{
		std::shared_ptr<gui::GlassSlider> self = std::make_shared<gui::GlassSlider>();
		GlassSliderNode& Minimum(double v) { self->Minimum(v); return *this; }
		GlassSliderNode& Maximum(double v) { self->Maximum(v); return *this; }
		GlassSliderNode& Value(double v) { self->Value(v); return *this; }
		GlassSliderNode& StepFrequency(double v) { self->StepFrequency(v); return *this; }
		GlassSliderNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
		GlassSliderNode& OnValueChanged(winrt::delegate<double> cb) { self->ValueChanged(std::move(cb)); return *this; }
	};

	struct StepperNode : public Node<StepperNode>
	{
		std::shared_ptr<gui::Stepper> self = std::make_shared<gui::Stepper>();

		StepperNode& Minimum(double v) { self->Minimum(v); return *this; }
		StepperNode& Maximum(double v) { self->Maximum(v); return *this; }
		StepperNode& Value(double v) { self->Value(v); return *this; }
		StepperNode& Step(double v) { self->Step(v); return *this; }

		StepperNode& OnValueChanged(winrt::delegate<double> cb)
		{
			self->ValueChanged(std::move(cb)); return *this;
		}
	};

	struct GlassStepperNode : public Node<GlassStepperNode>
	{
		std::shared_ptr<gui::GlassStepper> self = std::make_shared<gui::GlassStepper>();

		GlassStepperNode& Minimum(double v) { self->Minimum(v); return *this; }
		GlassStepperNode& Maximum(double v) { self->Maximum(v); return *this; }
		GlassStepperNode& Value(double v) { self->Value(v); return *this; }
		GlassStepperNode& Step(double v) { self->Step(v); return *this; }
		GlassStepperNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }

		GlassStepperNode& OnValueChanged(winrt::delegate<double> cb)
		{
			self->ValueChanged(std::move(cb)); return *this;
		}
	};

	struct ColorPickerNode : public Node<ColorPickerNode>
	{
		std::shared_ptr<gui::ColorPicker> self = std::make_shared<gui::ColorPicker>();

		ColorPickerNode& Color(gui::Color c) { self->Color(c); return *this; }
		ColorPickerNode& Color(std::wstring_view hex) { return Color(gui::Colors::FromHex(std::wstring(hex))); }
		ColorPickerNode& Color(std::string_view hex) { return Color(gui::Colors::FromHex(HexToWide(hex))); }

		ColorPickerNode& IsAlphaEnabled(bool v) { self->IsAlphaEnabled(v); return *this; }

		ColorPickerNode& OnColorChanged(winrt::delegate<gui::Color> cb)
		{
			self->ColorChanged(std::move(cb)); return *this;
		}
	};

	struct CalendarViewNode : public Node<CalendarViewNode>
	{
		std::shared_ptr<gui::CalendarView> self = std::make_shared<gui::CalendarView>();

		CalendarViewNode& SelectedDate(std::optional<gui::Date> v) { self->SelectedDate(v); return *this; }
		CalendarViewNode& SelectedDate(gui::Date v) { self->SelectedDate(v); return *this; }
		CalendarViewNode& SelectedDate(int year, int month, int day)
		{
			return SelectedDate(gui::Date{ year, month, day });
		}

		CalendarViewNode& MinDate(std::optional<gui::Date> v) { self->MinDate(v); return *this; }
		CalendarViewNode& MaxDate(std::optional<gui::Date> v) { self->MaxDate(v); return *this; }

		/// 每周第一天：0 = 周日（默认）
		CalendarViewNode& FirstDayOfWeek(int v) { self->FirstDayOfWeek(v); return *this; }
		/// 显示到指定年月
		CalendarViewNode& DisplayedDate(gui::Date v) { self->DisplayedDate(v); return *this; }

		CalendarViewNode& OnSelectedDateChanged(winrt::delegate<std::optional<gui::Date>> cb)
		{
			self->SelectedDateChanged(std::move(cb)); return *this;
		}
	};

	struct DatePickerNode : public Node<DatePickerNode>
	{
		std::shared_ptr<gui::DatePicker> self = std::make_shared<gui::DatePicker>();

		DatePickerNode& Date(std::optional<gui::Date> v) { self->Date(v); return *this; }
		DatePickerNode& Date(gui::Date v) { self->Date(v); return *this; }
		DatePickerNode& Date(int year, int month, int day) { return Date(gui::Date{ year, month, day }); }

		DatePickerNode& PlaceholderText(std::wstring v) { self->PlaceholderText(std::move(v)); return *this; }
		DatePickerNode& MinDate(std::optional<gui::Date> v) { self->MinDate(v); return *this; }
		DatePickerNode& MaxDate(std::optional<gui::Date> v) { self->MaxDate(v); return *this; }

		DatePickerNode& OnDateChanged(winrt::delegate<std::optional<gui::Date>> cb)
		{
			self->DateChanged(std::move(cb)); return *this;
		}
	};

	struct TimePickerNode : public Node<TimePickerNode>
	{
		std::shared_ptr<gui::TimePicker> self = std::make_shared<gui::TimePicker>();

		TimePickerNode& Time(std::optional<gui::TimeOfDay> v) { self->Time(v); return *this; }
		TimePickerNode& Time(gui::TimeOfDay v) { self->Time(v); return *this; }
		TimePickerNode& Time(int hour, int minute) { return Time(gui::TimeOfDay{ hour, minute }); }

		TimePickerNode& PlaceholderText(std::wstring v) { self->PlaceholderText(std::move(v)); return *this; }
		TimePickerNode& Use24Hour(bool v) { self->Use24Hour(v); return *this; }

		TimePickerNode& OnTimeChanged(winrt::delegate<std::optional<gui::TimeOfDay>> cb)
		{
			self->TimeChanged(std::move(cb)); return *this;
		}
	};

	struct TabViewNode : public Node<TabViewNode>
	{
		std::shared_ptr<gui::TabView> self = std::make_shared<gui::TabView>();

		/// 追加一个标签：标题 + 内容控件
		TabViewNode& Tab(std::wstring title, std::shared_ptr<gui::Control> content)
		{
			self->AddItem(std::move(title), std::move(content)); return *this;
		}

		/// 当前选中下标，-1 表示不选中
		TabViewNode& SelectedIndex(int v) { self->SelectedIndex(v); return *this; }
		TabViewNode& HeaderHeight(double v) { self->HeaderHeight(static_cast<float>(v)); return *this; }

		TabViewNode& OnSelectionChanged(winrt::delegate<int> cb)
		{
			self->SelectionChanged(std::move(cb)); return *this;
		}
	};

	struct VirtualListNode : public Node<VirtualListNode>
	{
		std::shared_ptr<gui::VirtualListView> self = std::make_shared<gui::VirtualListView>();

		VirtualListNode& RowHeight(float v) { self->RowHeight(v); return *this; }

		/// data：只给项数，列表按索引向渲染器取项
		VirtualListNode& Data(std::function<int()> count)
		{
			self->ItemCount(std::move(count));
			return *this;
		}

		/// renderItem：index → 该行的视觉对象（可用 DSL 构建）
		VirtualListNode& RenderItem(std::function<std::shared_ptr<gui::Control>(int, bool)> renderer)
		{
			self->RenderItem(std::move(renderer));
			return *this;
		}

		/// renderItem + bindItem：启用行复用。
		///   create 只在回收池没有同类型行时调用；
		///   bind 复用滚出视口的旧行，把 index 的数据写进 view
		VirtualListNode& RenderItem(
			std::function<std::shared_ptr<gui::Control>(int, bool)> create,
			std::function<void(gui::Control&, int, bool)> bind)
		{
			self->RenderItem(std::move(create), std::move(bind));
			return *this;
		}

		/// viewType：index → 视图类型；不同类型之间不互相复用（例如分组头与普通行）
		VirtualListNode& ItemViewType(std::function<int(int)> provider)
		{
			self->ItemViewType(std::move(provider));
			return *this;
		}

		/// itemHeight：index → 该项高度；不设置则统一用 RowHeight()
		VirtualListNode& ItemHeight(std::function<float(int)> height)
		{
			self->ItemHeight(std::move(height));
			return *this;
		}

		VirtualListNode& SelectedIndex(int v) { self->SelectedIndex(v); return *this; }
		VirtualListNode& ScrollToIndex(int v) { self->ScrollToIndex(v); return *this; }

		VirtualListNode& OnSelectionChanged(winrt::delegate<int> cb)
		{
			self->SelectionChanged(std::move(cb));
			return *this;
		}
	};

	struct TreeViewNode : public Node<TreeViewNode>
	{
		std::shared_ptr<gui::TreeView> self = std::make_shared<gui::TreeView>();

		TreeViewNode& RowHeight(float v) { self->RowHeight(v); return *this; }
		TreeViewNode& Indent(float v) { self->Indent(v); return *this; }

		/// renderNode：节点 → 该行的视觉对象（可用 DSL 构建）
		TreeViewNode& RenderNode(
			std::function<std::shared_ptr<gui::Control>(gui::TreeViewNode&, int, bool)> renderer)
		{
			self->RenderNode(std::move(renderer));
			return *this;
		}

		/// renderNode + bindNode：启用行复用
		TreeViewNode& RenderNode(
			std::function<std::shared_ptr<gui::Control>(gui::TreeViewNode&, int, bool)> create,
			std::function<void(gui::Control&, gui::TreeViewNode&, int, bool)> bind)
		{
			self->RenderNode(std::move(create), std::move(bind));
			return *this;
		}

		TreeViewNode& Roots(std::initializer_list<std::shared_ptr<gui::TreeViewNode>> roots)
		{
			self->SetRoots(std::vector<std::shared_ptr<gui::TreeViewNode>>(roots));
			return *this;
		}

		TreeViewNode& SelectedNode(gui::TreeViewNode *v) { self->SelectedNode(v); return *this; }
		TreeViewNode& ScrollIntoView(gui::TreeViewNode *v) { self->ScrollIntoView(v); return *this; }
		TreeViewNode& ExpandAll() { self->ExpandAll(); return *this; }
		TreeViewNode& CollapseAll() { self->CollapseAll(); return *this; }

		TreeViewNode& OnSelectionChanged(winrt::delegate<gui::TreeViewNode *> cb)
		{
			self->SelectionChanged(std::move(cb));
			return *this;
		}
	};

	struct ImageViewNode : public Node<ImageViewNode>
	{
		std::shared_ptr<gui::ImageView> self = std::make_shared<gui::ImageView>();

		/// 图片路径（png / jpg / bmp / gif 首帧 / svg）
		ImageViewNode& Source(const std::wstring& path)
		{
			self->Source(path); return *this;
		}

		ImageViewNode& Stretch(gui::Stretch v)
		{
			self->Stretch(v); return *this;
		}
	};

	struct ScrollViewNode : public Node<ScrollViewNode>
	{
		std::shared_ptr<gui::ScrollView> self = std::make_shared<gui::ScrollView>();

		/// 唯一内容子元素（FlexNode / TextBlockNode 等会自动转成 shared_ptr<Control>）
		ScrollViewNode& Content(std::shared_ptr<gui::Control> c)
		{
			self->Content(std::move(c)); return *this;
		}

		ScrollViewNode& HorizontalScrollMode(gui::ScrollMode v) { self->HorizontalScrollMode(v); return *this; }
		ScrollViewNode& VerticalScrollMode(gui::ScrollMode v) { self->VerticalScrollMode(v); return *this; }

		ScrollViewNode& HorizontalScrollBarVisibility(gui::ScrollBarVisibility v)
		{
			self->HorizontalScrollBarVisibility(v); return *this;
		}
		ScrollViewNode& VerticalScrollBarVisibility(gui::ScrollBarVisibility v)
		{
			self->VerticalScrollBarVisibility(v); return *this;
		}

		ScrollViewNode& ScrollTo(double h, double v) { self->ScrollTo(h, v); return *this; }

		ScrollViewNode& OnViewChanged(winrt::delegate<double, double> cb)
		{
			self->ViewChanged(std::move(cb)); return *this;
		}
	};

	struct SplitContainerNode : public Node<SplitContainerNode>
	{
		std::shared_ptr<gui::SplitContainer> self = std::make_shared<gui::SplitContainer>();

		/// 排列方向：Horizontal（左右）/ Vertical（上下）
		SplitContainerNode& Direction(gui::Orientation v) { self->Orientation(v); return *this; }
		SplitContainerNode& SplitOffset(float v) { self->SplitOffset(v); return *this; }
		SplitContainerNode& SplitterWidth(float v) { self->SplitterWidth(v); return *this; }
		SplitContainerNode& MinPane1Length(float v) { self->MinPane1Length(v); return *this; }
		SplitContainerNode& MinPane2Length(float v) { self->MinPane2Length(v); return *this; }

		SplitContainerNode& Pane1(std::shared_ptr<gui::Control> c)
		{
			self->Pane1(std::move(c)); return *this;
		}
		SplitContainerNode& Pane2(std::shared_ptr<gui::Control> c)
		{
			self->Pane2(std::move(c)); return *this;
		}
	};

	struct TextBlockNode : public Node<TextBlockNode>
	{
		std::shared_ptr<gui::TextBlock> self = std::make_shared<gui::TextBlock>();

		TextBlockNode& Text(const std::wstring& s)
		{
			self->Text(s); return *this;
		}

		// 字体相关：仅 TextBlock
		TextBlockNode& FontSize(float v)
		{
			self->FontSize(v); return *this;
		}

		TextBlockNode& FontWeight(gui::FontWeight v)
		{
			self->FontWeight(v); return *this;
		}

		/// Fluent 文本档位：Caption / Body / BodyStrong / Subtitle / Title / TitleLarge / Display
		TextBlockNode& TextStyle(gui::fluent::TextStyle style)
		{
			const auto spec = gui::fluent::TextStyleSpecOf(style);
			self->FontSize(spec.fontSize);
			self->FontWeight(spec.fontWeight);
			return *this;
		}

		TextBlockNode& FontFamily(const std::wstring& v)
		{
			self->FontFamily(v); return *this;
		}

		TextBlockNode& Foreground(gui::Color c)
		{
			self->Foreground(c); return *this;
		}

		TextBlockNode& Foreground(std::wstring_view hex)
		{
			return Foreground(gui::Colors::FromHex(std::wstring(hex)));
		}

		TextBlockNode& Foreground(std::string_view hex)
		{
			return Foreground(gui::Colors::FromHex(HexToWide(hex)));
		}
	};


	struct TextBoxNode : public Node<TextBoxNode>
	{
		std::shared_ptr<gui::TextBox> self = std::make_shared<gui::TextBox>();

		TextBoxNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		TextBoxNode& OnTextChanged(winrt::delegate<> cb) { self->TextChanged(std::move(cb)); return *this; }
		TextBoxNode& Placeholder(const std::wstring& s) { self->Placeholder(s); return *this; }

		// 字体 / 文案颜色：仅 TextBox
		TextBoxNode& FontSize(float v) { self->FontSize(v); return *this; }
		TextBoxNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		TextBoxNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		TextBoxNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		TextBoxNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		TextBoxNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		TextBoxNode& PlaceholderColor(gui::Color c) { self->PlaceholderColor(c); return *this; }
		TextBoxNode& PlaceholderColor(std::wstring_view hex) { return PlaceholderColor(gui::Colors::FromHex(std::wstring(hex))); }
		TextBoxNode& PlaceholderColor(std::string_view hex) { return PlaceholderColor(gui::Colors::FromHex(HexToWide(hex))); }

		TextBoxNode& CaretColor(gui::Color c) { self->CaretColor(c); return *this; }
		TextBoxNode& CaretColor(std::wstring_view hex) { return CaretColor(gui::Colors::FromHex(std::wstring(hex))); }
		TextBoxNode& CaretColor(std::string_view hex) { return CaretColor(gui::Colors::FromHex(HexToWide(hex))); }

		TextBoxNode& SelectionBgColor(gui::Color c) { self->SelectionBgColor(c); return *this; }
		TextBoxNode& SelectionBgColor(std::wstring_view hex) { return SelectionBgColor(gui::Colors::FromHex(std::wstring(hex))); }
		TextBoxNode& SelectionBgColor(std::string_view hex) { return SelectionBgColor(gui::Colors::FromHex(HexToWide(hex))); }

		/// 全选（需要控件已挂到窗口并聚焦）
		TextBoxNode& SelectAll() { self->SelectAll(); return *this; }
		TextBoxNode& Focus() { self->Focus(); return *this; }
		TextBoxNode& Blur() { self->Blur(); return *this; }
	};

	struct GlassTextBoxNode : public Node<GlassTextBoxNode>
	{
		std::shared_ptr<gui::GlassTextBox> self = std::make_shared<gui::GlassTextBox>();

		GlassTextBoxNode& Text(const std::wstring& s) { self->Text(s); return *this; }
		GlassTextBoxNode& OnTextChanged(winrt::delegate<> cb) { self->TextChanged(std::move(cb)); return *this; }
		GlassTextBoxNode& Placeholder(const std::wstring& s) { self->Placeholder(s); return *this; }

		GlassTextBoxNode& FontSize(float v) { self->FontSize(v); return *this; }
		GlassTextBoxNode& FontWeight(gui::FontWeight v) { self->FontWeight(v); return *this; }
		GlassTextBoxNode& FontFamily(const std::wstring& v) { self->FontFamily(v); return *this; }

		GlassTextBoxNode& Foreground(gui::Color c) { self->Foreground(c); return *this; }
		GlassTextBoxNode& Foreground(std::wstring_view hex) { return Foreground(gui::Colors::FromHex(std::wstring(hex))); }
		GlassTextBoxNode& Foreground(std::string_view hex) { return Foreground(gui::Colors::FromHex(HexToWide(hex))); }

		GlassTextBoxNode& PlaceholderColor(gui::Color c) { self->PlaceholderColor(c); return *this; }
		GlassTextBoxNode& PlaceholderColor(std::wstring_view hex) { return PlaceholderColor(gui::Colors::FromHex(std::wstring(hex))); }
		GlassTextBoxNode& PlaceholderColor(std::string_view hex) { return PlaceholderColor(gui::Colors::FromHex(HexToWide(hex))); }

		GlassTextBoxNode& CaretColor(gui::Color c) { self->CaretColor(c); return *this; }
		GlassTextBoxNode& CaretColor(std::wstring_view hex) { return CaretColor(gui::Colors::FromHex(std::wstring(hex))); }
		GlassTextBoxNode& CaretColor(std::string_view hex) { return CaretColor(gui::Colors::FromHex(HexToWide(hex))); }

		GlassTextBoxNode& SelectionBgColor(gui::Color c) { self->SelectionBgColor(c); return *this; }
		GlassTextBoxNode& SelectionBgColor(std::wstring_view hex) { return SelectionBgColor(gui::Colors::FromHex(std::wstring(hex))); }
		GlassTextBoxNode& SelectionBgColor(std::string_view hex) { return SelectionBgColor(gui::Colors::FromHex(HexToWide(hex))); }

		GlassTextBoxNode& SelectAll() { self->SelectAll(); return *this; }
		GlassTextBoxNode& Focus() { self->Focus(); return *this; }
		GlassTextBoxNode& Blur() { self->Blur(); return *this; }

		GlassTextBoxNode& Material(gui::GlassMaterial v) { self->Material(v); return *this; }
	};

	struct D3DViewNode : public Node<D3DViewNode>
	{
		std::shared_ptr<gui::D3DView> self = std::make_shared<gui::D3DView>();
		D3DViewNode& Shader(std::string_view hlsl) { self->Compile(hlsl); return *this; }
		D3DViewNode& Time(float t) { self->Time(t); return *this; }
		D3DViewNode& Parameters(std::array<float, 4> p) { self->Parameters(p); return *this; }
	};

	struct ClockNode : public Node<ClockNode>
	{
		std::shared_ptr<gui::Clock> self = std::make_shared<gui::Clock>();
		// 表盘配色（Color / 宽串 hex / 窄串 hex）
		ClockNode& DialColor(gui::Color c) { self->DialColor(c); return *this; }
		ClockNode& DialColor(std::wstring_view hex) { return DialColor(gui::Colors::FromHex(std::wstring(hex))); }
		ClockNode& DialColor(std::string_view hex) { return DialColor(gui::Colors::FromHex(HexToWide(hex))); }

		ClockNode& TickColor(gui::Color c) { self->TickColor(c); return *this; }
		ClockNode& TickColor(std::wstring_view hex) { return TickColor(gui::Colors::FromHex(std::wstring(hex))); }
		ClockNode& TickColor(std::string_view hex) { return TickColor(gui::Colors::FromHex(HexToWide(hex))); }

		ClockNode& HandColor(gui::Color c) { self->HandColor(c); return *this; }
		ClockNode& HandColor(std::wstring_view hex) { return HandColor(gui::Colors::FromHex(std::wstring(hex))); }
		ClockNode& HandColor(std::string_view hex) { return HandColor(gui::Colors::FromHex(HexToWide(hex))); }

		ClockNode& SecondHandColor(gui::Color c) { self->SecondHandColor(c); return *this; }
		ClockNode& SecondHandColor(std::wstring_view hex) { return SecondHandColor(gui::Colors::FromHex(std::wstring(hex))); }
		ClockNode& SecondHandColor(std::string_view hex) { return SecondHandColor(gui::Colors::FromHex(HexToWide(hex))); }

		ClockNode& ShowSecondHand(bool v) { self->ShowSecondHand(v); return *this; }
		ClockNode& RefreshInterval(uint32_t ms) { self->RefreshInterval(ms); return *this; }
	};

	/// 容器布局预设：只描述 flex 容器属性，由 Panel_ 应用到底层 Panel。
	struct LayoutSpec
	{
		FlexDirection direction = FlexDirection::Column;
		float rowGap = 0.0f;
		float columnGap = 0.0f;
	};

	struct PanelNode : public Node<PanelNode>
	{
		std::shared_ptr<gui::Panel> self = std::make_shared<gui::Panel>();

		PanelNode &Children(std::initializer_list<std::shared_ptr<gui::Control>> kids)
		{
			for (const auto &k : kids)
			{
				if (k) self->AddChild(k);
			}
			return *this;
		}

		//==================== flex 容器属性 ====================

		PanelNode &FlexDirection(gui::FlexDirection v) { self->FlexDirection(v); return *this; }
		PanelNode &Wrap(FlexWrap v) { self->Wrap(v); return *this; }
		PanelNode &JustifyContent(FlexJustify v) { self->JustifyContent(v); return *this; }
		PanelNode &AlignItems(FlexAlign v) { self->AlignItems(v); return *this; }
		PanelNode &AlignContent(FlexAlign v) { self->AlignContent(v); return *this; }
		PanelNode &RowGap(float v) { self->RowGap(v); return *this; }
		PanelNode &ColumnGap(float v) { self->ColumnGap(v); return *this; }
		/// 行间距与列间距一起设置
		PanelNode &Gap(float v) { self->RowGap(v); self->ColumnGap(v); return *this; }
	};

	//==================================================================
	// Flex 专用节点（与 PanelNode / Node 解耦）
	//==================================================================

	/// Flex 子项：只承载 flex 属性，加入容器时写到控件自身。
	/// 任意 DSL 节点（Rect_ / Button_ / Panel_ / Flex_ ...）都能隐式转成 FlexItem；
	/// 需要设 flex 属性时显式包一层：
	///   FlexItem(Rect_()).Grow(1).Basis(120).AlignSelf(FlexAlign::End)
	struct FlexItem
	{
		std::shared_ptr<gui::Control> control;

		FlexItem(std::shared_ptr<gui::Control> c) : control(std::move(c)) {}

		/// 任意带 public self 成员的 DSL 节点 → FlexItem
		template <class T, class = std::enable_if_t<
			std::is_convertible_v<decltype(std::declval<T>().self), std::shared_ptr<gui::Control>>>>
		FlexItem(T &&node) : control(std::forward<T>(node).self) {}

		/// 主轴剩余空间的放大比例，默认 0（不放大）；设置后自动变为可收缩（flex:1 语义）
		FlexItem &Grow(float value) { grow = value; shrink = 1.0f; return *this; }
		/// 空间不足时的收缩比例，默认 0（不收缩）
		FlexItem &Shrink(float value) { shrink = value; return *this; }
		/// 主轴基准尺寸（像素），默认 auto（由子元素自身尺寸决定）
		FlexItem &Basis(float pixels) { basis = pixels; return *this; }
		/// 主轴基准尺寸恢复为 auto
		FlexItem &BasisAuto() { basis = -1.0f; return *this; }
		/// 交叉轴对齐覆盖；Auto 表示沿用子元素自身的对齐方式
		FlexItem &AlignSelf(FlexAlign value) { alignSelf = value; return *this; }

		/// 把属性写给控件（FlexNode 在添加子项时调用）
		void Apply() const
		{
			if (!control) return;
			control->FlexGrow(grow);
			control->FlexShrink(shrink);
			if (basis >= 0.0f) control->FlexBasis(gui::DimensionValue::Point(basis));
			else control->FlexBasis(gui::DimensionValue::Auto());
			control->AlignSelf(alignSelf);
		}

		float grow = 0.0f;
		float shrink = 0.0f;
		float basis = -1.0f; ///< < 0 表示 auto
		FlexAlign alignSelf = FlexAlign::Auto;
	};

	/// Flex 容器节点：自带 Panel（Panel 本身即 flex 容器）。
	///
	///   Flex_(FlexDirection::Row, 12)
	///       .JustifyContent(FlexJustify::SpaceBetween)
	///       .Children({
	///           Rect_().Background("#FF4F6BED"),           // 隐式转成默认 FlexItem
	///           FlexItem(Rect_()).Grow(1).Basis(120),      // 需要 flex 属性时包一层
	///       })
	struct FlexNode : public Node<FlexNode>
	{
		std::shared_ptr<gui::Panel> self = std::make_shared<gui::Panel>();

		FlexNode(gui::FlexDirection direction = gui::FlexDirection::Row,
			float rowGap = 0.0f, float columnGap = 0.0f)
		{
			self->FlexDirection(direction);
			self->RowGap(rowGap);
			self->ColumnGap(columnGap);
		}

		//==================== 容器属性 ====================

		FlexNode &FlexDirection(gui::FlexDirection value) { self->FlexDirection(value); return *this; }
		FlexNode &Wrap(FlexWrap value) { self->Wrap(value); return *this; }
		FlexNode &JustifyContent(FlexJustify value) { self->JustifyContent(value); return *this; }
		FlexNode &AlignItems(FlexAlign value) { self->AlignItems(value); return *this; }
		FlexNode &AlignContent(FlexAlign value) { self->AlignContent(value); return *this; }
		FlexNode &RowGap(float value) { self->RowGap(value); return *this; }
		FlexNode &ColumnGap(float value) { self->ColumnGap(value); return *this; }
		/// 行间距与列间距一起设置
		FlexNode &Gap(float value) { self->RowGap(value); self->ColumnGap(value); return *this; }

		//==================== 子项 ====================

		FlexNode &Child(const FlexItem &item)
		{
			item.Apply();
			if (item.control) self->AddChild(item.control);
			return *this;
		}

		FlexNode &Children(std::initializer_list<FlexItem> items)
		{
			for (const FlexItem &item : items) Child(item);
			return *this;
		}
	};

	//==================================================================
	// Card 专用节点（单内容容器；内容用 Panel 承载，叠加投影 / 毛玻璃）
	//==================================================================

	/// 卡片容器节点：底层是单内容容器 gui::Card，内容是一个 flex Panel，
	/// 因此对使用者而言仍可像 FlexNode 一样挂多个子项。
	struct CardNode : public Node<CardNode>
	{
		std::shared_ptr<gui::Card> self = std::make_shared<gui::Card>();
		std::shared_ptr<gui::Panel> content = std::make_shared<gui::Panel>();

		CardNode(gui::FlexDirection direction = gui::FlexDirection::Row,
			float rowGap = 0.0f, float columnGap = 0.0f)
		{
			content->FlexDirection(direction);
			content->RowGap(rowGap);
			content->ColumnGap(columnGap);
			self->Content(content);
		}

		//==================== 容器属性 ====================

		CardNode &FlexDirection(gui::FlexDirection value) { content->FlexDirection(value); return *this; }
		CardNode &Wrap(FlexWrap value) { content->Wrap(value); return *this; }
		CardNode &JustifyContent(FlexJustify value) { content->JustifyContent(value); return *this; }
		CardNode &AlignItems(FlexAlign value) { content->AlignItems(value); return *this; }
		CardNode &AlignContent(FlexAlign value) { content->AlignContent(value); return *this; }
		CardNode &RowGap(float value) { content->RowGap(value); return *this; }
		CardNode &ColumnGap(float value) { content->ColumnGap(value); return *this; }
		/// 行间距与列间距一起设置
		CardNode &Gap(float value) { content->RowGap(value); content->ColumnGap(value); return *this; }

		//==================== 子项 ====================

		CardNode &Child(const FlexItem &item)
		{
			item.Apply();
			if (item.control) content->AddChild(item.control);
			return *this;
		}

		CardNode &Children(std::initializer_list<FlexItem> items)
		{
			for (const FlexItem &item : items) Child(item);
			return *this;
		}

		//==================== 合成特效 ====================

		/// 投影：模糊半径 / 不透明度 / Y 偏移
		CardNode &Shadow(float blurRadius, float opacity = 0.22f, float offsetY = 4.0f)
		{
			self->Shadow(blurRadius, opacity, offsetY);
			return *this;
		}
		CardNode &ClearShadow() { self->Shadow(gui::ShadowStyle{}); return *this; }
		/// 毛玻璃：模糊控件背后的内容（需配合半透明 Background）
		CardNode &BackdropBlur(float radius) { self->BackdropBlur(radius); return *this; }
		CardNode &ClearBackdropBlur() { self->BackdropBlur(0.0f); return *this; }
	};

	struct GlassCardNode : public Node<GlassCardNode>
	{
		std::shared_ptr<gui::GlassCard> self = std::make_shared<gui::GlassCard>();
		std::shared_ptr<gui::Panel> content = std::make_shared<gui::Panel>();
		GlassCardNode(gui::FlexDirection direction = gui::FlexDirection::Row, float rowGap = 0.f, float columnGap = 0.f)
		{
			content->FlexDirection(direction);
			content->RowGap(rowGap);
			content->ColumnGap(columnGap);
			self->Content(content);
		}
		GlassCardNode& FlexDirection(gui::FlexDirection v) { content->FlexDirection(v); return *this; }
		GlassCardNode& Wrap(FlexWrap v) { content->Wrap(v); return *this; }
		GlassCardNode& JustifyContent(FlexJustify v) { content->JustifyContent(v); return *this; }
		GlassCardNode& AlignItems(FlexAlign v) { content->AlignItems(v); return *this; }
		GlassCardNode& AlignContent(FlexAlign v) { content->AlignContent(v); return *this; }
		GlassCardNode& RowGap(float v) { content->RowGap(v); return *this; }
		GlassCardNode& ColumnGap(float v) { content->ColumnGap(v); return *this; }
		GlassCardNode& Gap(float v) { content->RowGap(v); content->ColumnGap(v); return *this; }
		GlassCardNode& Child(const FlexItem& item)
		{
			item.Apply();
			if (item.control) content->AddChild(item.control);
			return *this;
		}
		GlassCardNode& Children(std::initializer_list<FlexItem> items)
		{
			for (const auto& item : items) Child(item);
			return *this;
		}
		GlassCardNode& Shadow(float blur, float opacity = .22f, float offsetY = 4.f)
		{ self->Shadow(blur, opacity, offsetY); return *this; }
		GlassCardNode& ClearShadow() { self->Shadow(gui::ShadowStyle{}); return *this; }
		GlassCardNode& Material(gui::GlassMaterial value) { self->Material(value); return *this; }
	};

	//==================================================================
	// 工厂函数
	//==================================================================

	/// 纯色块 / 矩形（底层就是 Control）
	inline ControlNode Rect_() { return {}; }

	/// 容器默认 Column，可传 Stack_ 预设。叠放由子项的 Position 和 Inset 指定。
	inline PanelNode Panel_(LayoutSpec spec = {})
	{
		PanelNode n;
		n.self->FlexDirection(spec.direction);
		n.self->RowGap(spec.rowGap);
		n.self->ColumnGap(spec.columnGap);
		return n;
	}

	/// 按钮
	inline ButtonNode Button_(std::wstring text = L"")
	{
		ButtonNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		return n;
	}

	inline GlassButtonNode GlassButton_(std::wstring text = L"", gui::GlassMaterial material = {})
	{
		GlassButtonNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		n.self->Material(material);
		return n;
	}

	/// 复选框
	inline CheckBoxNode CheckBox_(std::wstring text = L"")
	{
		CheckBoxNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		return n;
	}

	/// 单选框
	inline RadioButtonNode RadioButton_(std::wstring text = L"")
	{
		RadioButtonNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		return n;
	}

	inline GlassCheckBoxNode GlassCheckBox_(std::wstring text = L"", gui::GlassMaterial material = {})
	{
		GlassCheckBoxNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		n.self->Material(material);
		return n;
	}

	inline GlassRadioButtonNode GlassRadioButton_(std::wstring text = L"", gui::GlassMaterial material = {})
	{
		GlassRadioButtonNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		n.self->Material(material);
		return n;
	}

	/// 图片（位图 / SVG）
	inline ImageViewNode ImageView_(std::wstring source = L"", gui::Stretch stretch = gui::Stretch::Uniform)
	{
		ImageViewNode n;
		n.self->Stretch(stretch);
		if (!source.empty()) n.self->Source(std::move(source));
		return n;
	}

	/// 滑块
	inline SliderNode Slider_() { return {}; }
	inline GlassSliderNode GlassSlider_(gui::GlassMaterial material = {})
	{
		GlassSliderNode node;
		node.self->Material(material);
		return node;
	}

	/// 步进器（[-] 数值 [+]）
	inline StepperNode Stepper_() { return {}; }
	inline GlassStepperNode GlassStepper_(gui::GlassMaterial material = {})
	{
		GlassStepperNode node;
		node.self->Material(material);
		return node;
	}

	/// 取色器（色域 + 色相 / 透明度滑条）
	inline ColorPickerNode ColorPicker_() { return {}; }

	/// 月历
	inline CalendarViewNode CalendarView_() { return {}; }
	/// 日期选择器（输入框 + 月历浮层）
	inline DatePickerNode DatePicker_() { return {}; }
	/// 时间选择器（输入框 + 时 / 分列选择浮层）
	inline TimePickerNode TimePicker_() { return {}; }
	/// 选项卡容器
	inline TabViewNode TabView_() { return {}; }

	/// 虚拟化列表
	inline VirtualListNode VirtualList_() { return {}; }
	/// 树形视图
	inline TreeViewNode TreeView_() { return {}; }
	inline ScrollViewNode ScrollView_() { return {}; }
	/// 两栏分隔容器
	inline SplitContainerNode SplitContainer_() { return {}; }

	/// 文本块
	inline TextBlockNode Text_(std::wstring text = L"")
	{
		TextBlockNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		return n;
	}

	/// 多行文本输入框
	inline TextBoxNode TextBox_(std::wstring text = L"")
	{
		TextBoxNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		return n;
	}

	inline GlassTextBoxNode GlassTextBox_(std::wstring text = L"", gui::GlassMaterial material = {})
	{
		GlassTextBoxNode n;
		if (!text.empty()) n.self->Text(std::move(text));
		n.self->Material(material);
		return n;
	}

	/// 模拟指针时钟（挂到窗口后自走时）
	inline ClockNode Clock_() { return {}; }
	inline D3DViewNode D3DView_() { return {}; }

	//==================== 布局工厂 ====================

	/// 堆叠布局预设：orient 默认 Vertical，spacing 默认 0
	inline LayoutSpec Stack_(gui::Orientation orient = gui::Orientation::Vertical, float spacing = 0.0f)
	{
		LayoutSpec spec;
		spec.direction = (orient == gui::Orientation::Vertical)
			? FlexDirection::Column : FlexDirection::Row;
		spec.rowGap = spacing;
		spec.columnGap = spacing;
		return spec;
	}

	/// Flex 容器节点：direction 默认 Row；gap 同时作为行间距与列间距
	inline FlexNode Flex_(gui::FlexDirection direction = gui::FlexDirection::Row, float gap = 0.0f)
	{
		return FlexNode(direction, gap, gap);
	}

	/// Flex 容器节点：分别指定行间距与列间距
	inline FlexNode Flex_(gui::FlexDirection direction, float rowGap, float columnGap)
	{
		return FlexNode(direction, rowGap, columnGap);
	}

	/// 卡片容器节点：默认 Row 方向的 flex 容器；gap 同时作为行间距与列间距
	inline CardNode Card_(gui::FlexDirection direction = gui::FlexDirection::Row, float gap = 0.0f)
	{
		return CardNode(direction, gap, gap);
	}

	/// 卡片容器节点：分别指定行间距与列间距
	inline CardNode Card_(gui::FlexDirection direction, float rowGap, float columnGap)
	{
		return CardNode(direction, rowGap, columnGap);
	}

	inline GlassCardNode GlassCard_(gui::FlexDirection direction = gui::FlexDirection::Row, float gap = 0.f,
		gui::GlassMaterial material = {})
	{
		GlassCardNode node(direction, gap, gap);
		node.self->Material(material);
		return node;
	}

	inline GlassCardNode GlassCard_(gui::FlexDirection direction, float rowGap, float columnGap,
		gui::GlassMaterial material = {})
	{
		GlassCardNode node(direction, rowGap, columnGap);
		node.self->Material(material);
		return node;
	}

} // namespace gui::ui
