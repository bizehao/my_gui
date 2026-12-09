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
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <winrt/base.h>

#include "gui/Core/Control.h"
#include "gui/Core/Panel.h"
#include "gui/Core/Types.h"
#include "gui/Animation/HoverAnimation.h"
#include "gui/Controls/Button.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/Clock.h"
#include "gui/Controls/ScrollView.h"
#include "gui/Controls/Slider.h"
#include "gui/Controls/VirtualListView.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TextBox.h"
#include "gui/Controls/CheckBox.h"
#include "gui/Controls/RadioButton.h"
#include "gui/Theme/Fluent.h"
#include "gui/Layout/FlexLayout.h"
#include "gui/Layout/FrameLayout.h"
#include "gui/Layout/GridLayout.h"
#include "gui/Layout/StackLayout.h"
#include "gui/Util/Colors.h"

namespace gui::ui
{
	// -- 短别名，避免 gui::HorizontalAlignment:: 长前缀 --
	using HAlign = gui::HorizontalAlignment;
	using VAlign = gui::VerticalAlignment;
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

		D& Width(double v) { get_self().self->PreferredWidth(v); return get_self(); }
		D& Height(double v) { get_self().self->PreferredHeight(v); return get_self(); }
		D& Size(double w, double h) { get_self().self->PreferredWidth(w); get_self().self->PreferredHeight(h); return get_self(); }

		D& MinWidth(double v) { get_self().self->MinWidth(v); return get_self(); }
		D& MinHeight(double v) { get_self().self->MinHeight(v); return get_self(); }
		D& MinSize(double w, double h) { get_self().self->MinWidth(w); get_self().self->MinHeight(h); return get_self(); }

		D& MaxWidth(double v) { get_self().self->MaxWidth(v); return get_self(); }
		D& MaxHeight(double v) { get_self().self->MaxHeight(v); return get_self(); }
		D& MaxSize(double w, double h) { get_self().self->MaxWidth(w); get_self().self->MaxHeight(h); return get_self(); }

		//==================== 对齐 / 边距 ====================

		D& Align(HAlign h, VAlign v) { get_self().self->HorizontalAlignment(h); get_self().self->VerticalAlignment(v); return get_self(); }
		D& HAlign_(HAlign h) { get_self().self->HorizontalAlignment(h); return get_self(); }
		D& VAlign_(VAlign v) { get_self().self->VerticalAlignment(v); return get_self(); }

		// 常用对齐快捷方式
		D& Center() { return Align(HAlign::Center, VAlign::Center); }
		D& Stretch() { return Align(HAlign::Stretch, VAlign::Stretch); }
		D& Left() { return HAlign_(HAlign::Left); }
		D& Right() { return HAlign_(HAlign::Right); }
		D& Top() { return VAlign_(VAlign::Top); }
		D& Bottom() { return VAlign_(VAlign::Bottom); }

		D& Margin(gui::Thickness m) { get_self().self->Margin(m); return get_self(); }
		D& Margin(float v) { return Margin(gui::Thickness{ v }); }
		D& Padding(gui::Thickness p) { get_self().self->Padding(p); return get_self(); }
		D& Padding(float v) { return Padding(gui::Thickness{ v }); }

		//==================== 样式 ====================

		/// 编辑指定伪类状态的样式项（None 即 normal）。
		/// 第二个参数省略的快捷方式（Background / BorderColor / Opacity）都走 normal。
		template <class F>
		D& UpdateStyle(gui::PseudoClass state, F&& update)
		{
			auto style = get_self().self->Style();
			update(gui::StateStyle(style, state));
			get_self().self->Style(std::move(style));
			return get_self();
		}

		/// 只编辑 Normal；状态样式未声明的项也会回退到这里。
		template <class F>
		D& UpdateNormalStyle(F&& update)
		{
			return UpdateStyle(gui::PseudoClass::None, std::forward<F>(update));
		}

		D& Background(gui::Color c) { return UpdateNormalStyle([c](gui::PseudoStyle& s) { s.Background(c); }); }
		D& Background(gui::Color c, gui::PseudoClass state) { return UpdateStyle(state, [c](gui::PseudoStyle& s) { s.Background(c); }); }
		D& Background(std::wstring_view hex) { return Background(gui::Colors::FromHex(std::wstring(hex))); }
		D& Background(std::wstring_view hex, gui::PseudoClass state) { return Background(gui::Colors::FromHex(std::wstring(hex)), state); }
		D& Background(std::string_view hex) { return Background(gui::Colors::FromHex(HexToWide(hex))); }
		D& Background(std::string_view hex, gui::PseudoClass state) { return Background(gui::Colors::FromHex(HexToWide(hex)), state); }

		D& BorderColor(gui::Color c) { return UpdateNormalStyle([c](gui::PseudoStyle& s) { s.BorderColor(c); }); }
		D& BorderColor(gui::Color c, gui::PseudoClass state) { return UpdateStyle(state, [c](gui::PseudoStyle& s) { s.BorderColor(c); }); }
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
		D& Opacity(float o) { return UpdateNormalStyle([o](gui::PseudoStyle& s) { s.Opacity(o); }); }
		D& Opacity(float o, gui::PseudoClass state) { return UpdateStyle(state, [o](gui::PseudoStyle& s) { s.Opacity(o); }); }
		D& Visible(bool v) { get_self().self->Visibility(v ? gui::Visibility::Visible : gui::Visibility::Collapsed); return get_self(); }
		D& Enabled(bool e) { get_self().self->IsEnabled(e); return get_self(); }
		D& HitTestVisible(bool v) { get_self().self->IsHitTestVisible(v); return get_self(); }
		D& ClipToBounds(bool v) { get_self().self->ClipToBounds(v); return get_self(); }
		D& Name(std::wstring n) { get_self().self->Name(std::move(n)); return get_self(); }

		/// 替换四态样式表；需要再改单项时，把 Background / Corner 等放在 Style 后面。
		D& Style(gui::ControlStyle s) { get_self().self->Style(std::move(s)); return get_self(); }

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

	struct VirtualListNode : public Node<VirtualListNode>
	{
		std::shared_ptr<gui::VirtualListView> self = std::make_shared<gui::VirtualListView>();

		VirtualListNode& RowHeight(float v) { self->RowHeight(v); return *this; }

		VirtualListNode& Items(std::function<int()> count, std::function<gui::ListItem(int)> row)
		{
			self->SetItems(std::move(count), std::move(row));
			return *this;
		}

		VirtualListNode& SelectedIndex(int v) { self->SelectedIndex(v); return *this; }
		VirtualListNode& ScrollToRow(int v) { self->ScrollToRow(v); return *this; }

		VirtualListNode& OnSelectionChanged(winrt::delegate<int> cb)
		{
			self->SelectionChanged(std::move(cb));
			return *this;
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

	struct PanelNode : public Node<PanelNode>
	{
		std::shared_ptr<gui::Panel> self = std::make_shared<gui::Panel>();

		PanelNode& Children(std::initializer_list<std::shared_ptr<gui::Control>> kids)
		{
			for (const auto& k : kids)
			{
				if (k) self->AddChild(k);
			}
			return *this;
		}

		PanelNode& Layout(std::shared_ptr<gui::Layout> l)
		{
			self->Layout(std::move(l)); return *this;
		}
	};

	//==================================================================
	// Flex 专用节点（与 PanelNode / Node 解耦）
	//==================================================================

	/// Flex 子项：只承载 flex 附加属性，不改变控件本身。
	/// 由 FlexNode::Children 接收，加入容器时把属性写给 FlexLayout。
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

		/// 主轴剩余空间的放大比例，默认 0（不放大）
		FlexItem &Grow(float value) { grow = value; return *this; }
		/// 空间不足时的收缩比例，默认 1
		FlexItem &Shrink(float value) { shrink = value; return *this; }
		/// 主轴基准尺寸（像素），默认 auto（由子元素自身尺寸决定）
		FlexItem &Basis(float pixels) { basis = pixels; return *this; }
		/// 主轴基准尺寸恢复为 auto
		FlexItem &BasisAuto() { basis = -1.0f; return *this; }
		/// 交叉轴对齐覆盖；Auto 表示沿用子元素自身的对齐方式
		FlexItem &AlignSelf(FlexAlign value) { alignSelf = value; return *this; }

		/// 把属性写给容器（FlexNode 在添加子项时调用）
		void AttachTo(gui::FlexLayout &flex) const
		{
			if (!control) return;
			flex.SetGrow(*control, grow);
			flex.SetShrink(*control, shrink);
			if (basis >= 0.0f) flex.SetBasis(*control, basis);
			else flex.SetBasisAuto(*control);
			flex.SetAlignSelf(*control, alignSelf);
		}

		float grow = 0.0f;
		float shrink = 1.0f;
		float basis = -1.0f; ///< < 0 表示 auto
		FlexAlign alignSelf = FlexAlign::Auto;
	};

	/// Flex 容器节点：自带 Panel + FlexLayout。
	/// 容器属性、子项属性都收敛在这里，PanelNode / Node 不需要知道 flex 的存在。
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
		std::shared_ptr<gui::FlexLayout> layout = std::make_shared<gui::FlexLayout>();

		FlexNode(gui::FlexDirection direction = gui::FlexDirection::Row,
			float rowGap = 0.0f, float columnGap = 0.0f)
		{
			layout->Direction(direction);
			layout->RowGap(rowGap);
			layout->ColumnGap(columnGap);
			self->Layout(layout);
		}

		//==================== 容器属性 ====================

		FlexNode &Direction(FlexDirection value) { layout->Direction(value); return *this; }
		FlexNode &Wrap(FlexWrap value) { layout->Wrap(value); return *this; }
		FlexNode &JustifyContent(FlexJustify value) { layout->JustifyContent(value); return *this; }
		FlexNode &AlignItems(FlexAlign value) { layout->AlignItems(value); return *this; }
		FlexNode &AlignContent(FlexAlign value) { layout->AlignContent(value); return *this; }
		FlexNode &RowGap(float value) { layout->RowGap(value); return *this; }
		FlexNode &ColumnGap(float value) { layout->ColumnGap(value); return *this; }
		/// 行间距与列间距一起设置
		FlexNode &Gap(float value) { layout->RowGap(value); layout->ColumnGap(value); return *this; }

		//==================== 子项 ====================

		FlexNode &Child(const FlexItem &item)
		{
			item.AttachTo(*layout);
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
	// Card 专用节点（单内容容器；内容默认用 FlexLayout 承载，叠加投影 / 毛玻璃）
	//==================================================================

	/// 卡片容器节点：底层是单内容容器 gui::Card，内容是一个 FlexLayout 的 Panel，
	/// 因此对使用者而言仍可像 FlexNode 一样挂多个子项。
	struct CardNode : public Node<CardNode>
	{
		std::shared_ptr<gui::Card> self = std::make_shared<gui::Card>();
		std::shared_ptr<gui::Panel> content = std::make_shared<gui::Panel>();
		std::shared_ptr<gui::FlexLayout> layout = std::make_shared<gui::FlexLayout>();

		CardNode(gui::FlexDirection direction = gui::FlexDirection::Row,
			float rowGap = 0.0f, float columnGap = 0.0f)
		{
			layout->Direction(direction);
			layout->RowGap(rowGap);
			layout->ColumnGap(columnGap);
			content->Layout(layout);
			self->Content(content);
		}

		//==================== 容器属性 ====================

		CardNode &Direction(FlexDirection value) { layout->Direction(value); return *this; }
		CardNode &Wrap(FlexWrap value) { layout->Wrap(value); return *this; }
		CardNode &JustifyContent(FlexJustify value) { layout->JustifyContent(value); return *this; }
		CardNode &AlignItems(FlexAlign value) { layout->AlignItems(value); return *this; }
		CardNode &AlignContent(FlexAlign value) { layout->AlignContent(value); return *this; }
		CardNode &RowGap(float value) { layout->RowGap(value); return *this; }
		CardNode &ColumnGap(float value) { layout->ColumnGap(value); return *this; }
		/// 行间距与列间距一起设置
		CardNode &Gap(float value) { layout->RowGap(value); layout->ColumnGap(value); return *this; }

		//==================== 子项 ====================

		CardNode &Child(const FlexItem &item)
		{
			item.AttachTo(*layout);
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

	//==================================================================
	// Grid 专用节点
	//==================================================================

	using gui::GridLength;

	/// Grid 子项：承载 Row / Column / RowSpan / ColumnSpan 附加属性。
	struct GridItem
	{
		std::shared_ptr<gui::Control> control;
		int row = 0;
		int column = 0;
		int rowSpan = 1;
		int columnSpan = 1;

		GridItem(std::shared_ptr<gui::Control> c) : control(std::move(c)) {}

		template <class T, class = std::enable_if_t<
			std::is_convertible_v<decltype(std::declval<T>().self), std::shared_ptr<gui::Control>>>>
		GridItem(T &&node) : control(std::forward<T>(node).self) {}

		GridItem &Row(int value) { row = value; return *this; }
		GridItem &Column(int value) { column = value; return *this; }
		GridItem &RowSpan(int value) { rowSpan = value; return *this; }
		GridItem &ColumnSpan(int value) { columnSpan = value; return *this; }

		/// 把属性写给容器（GridNode 在添加子项时调用）
		void AttachTo(gui::GridLayout &grid) const
		{
			if (!control) return;
			grid.SetRow(*control, row);
			grid.SetColumn(*control, column);
			grid.SetRowSpan(*control, rowSpan);
			grid.SetColumnSpan(*control, columnSpan);
		}
	};

	/// Grid 容器节点：自带 Panel + GridLayout。
	struct GridNode : public Node<GridNode>
	{
		std::shared_ptr<gui::Panel> self = std::make_shared<gui::Panel>();
		std::shared_ptr<gui::GridLayout> layout = std::make_shared<gui::GridLayout>();

		GridNode()
		{
			self->Layout(layout);
		}

		GridNode &Columns(std::initializer_list<gui::GridLength> definitions)
		{
			layout->ColumnDefinitions(std::vector<gui::GridLength>(definitions));
			return *this;
		}

		GridNode &Rows(std::initializer_list<gui::GridLength> definitions)
		{
			layout->RowDefinitions(std::vector<gui::GridLength>(definitions));
			return *this;
		}

		GridNode &RowSpacing(float value) { layout->RowSpacing(value); return *this; }
		GridNode &ColumnSpacing(float value) { layout->ColumnSpacing(value); return *this; }
		GridNode &Spacing(float value)
		{
			layout->RowSpacing(value);
			layout->ColumnSpacing(value);
			return *this;
		}

		GridNode &Child(const GridItem &item)
		{
			item.AttachTo(*layout);
			if (item.control) self->AddChild(item.control);
			return *this;
		}

		GridNode &Children(std::initializer_list<GridItem> items)
		{
			for (const GridItem &item : items) Child(item);
			return *this;
		}
	};

	//==================================================================
	// 工厂函数
	//==================================================================

	/// 纯色块 / 矩形（底层就是 Control）
	inline ControlNode Rect_() { return {}; }

	/// 容器；不传布局时默认 FrameLayout（子元素叠加 + 按对齐定位），保证子元素能被排列
	inline PanelNode Panel_(std::shared_ptr<gui::Layout> layout = nullptr)
	{
		PanelNode n;
		if (!layout)
		{
			layout = std::make_shared<gui::FrameLayout>();
		}
		n.self->Layout(std::move(layout));
		return n;
	}

	/// 按钮
	inline ButtonNode Button_(std::wstring text = L"")
	{
		ButtonNode n;
		if (!text.empty()) n.self->Text(std::move(text));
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

	/// 滑块
	inline SliderNode Slider_() { return {}; }

	/// 虚拟化列表
	inline VirtualListNode VirtualList_() { return {}; }
	inline ScrollViewNode ScrollView_() { return {}; }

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

	/// 模拟指针时钟（挂到窗口后自走时）
	inline ClockNode Clock_() { return {}; }

	//==================== 布局工厂 ====================

	/// 堆叠布局：orient 默认 Vertical，spacing 默认 0
	inline std::shared_ptr<gui::StackLayout> Stack_(gui::Orientation orient = gui::Orientation::Vertical, float spacing = 0.0f)
	{
		auto l = std::make_shared<gui::StackLayout>();
		l->Orientation(orient);
		l->Spacing(spacing);
		return l;
	}

	/// 叠层布局（子元素共享整块空间，按对齐定位）
	inline std::shared_ptr<gui::FrameLayout> Frame_()
	{
		return std::make_shared<gui::FrameLayout>();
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

	/// 卡片容器节点：默认 FlexLayout；gap 同时作为行间距与列间距
	inline CardNode Card_(gui::FlexDirection direction = gui::FlexDirection::Row, float gap = 0.0f)
	{
		return CardNode(direction, gap, gap);
	}

	/// 卡片容器节点：分别指定行间距与列间距
	inline CardNode Card_(gui::FlexDirection direction, float rowGap, float columnGap)
	{
		return CardNode(direction, rowGap, columnGap);
	}

	/// Grid 容器节点（WinUI 语义：显式行列 + Auto/Pixel/Star）
	inline GridNode Grid_() { return {}; }

} // namespace gui::ui
