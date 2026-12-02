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
#include "gui/Controls/Button.h"
#include "gui/Controls/Clock.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Layout/FlexLayout.h"
#include "gui/Layout/FrameLayout.h"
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

		D& Background(gui::Color c) { get_self().self->Background(c); return get_self(); }
		D& Background(std::wstring_view hex) { return Background(gui::Colors::FromHex(std::wstring(hex))); }
		D& Background(std::string_view hex) { return Background(gui::Colors::FromHex(HexToWide(hex))); }

		D& BorderColor(gui::Color c) { get_self().self->BorderColor(c); return get_self(); }
		D& BorderColor(std::wstring_view hex) { return BorderColor(gui::Colors::FromHex(std::wstring(hex))); }
		D& BorderColor(std::string_view hex) { return BorderColor(gui::Colors::FromHex(HexToWide(hex))); }
		D& BorderThickness(gui::Thickness t) { get_self().self->BorderThickness(t); return get_self(); }
		D& BorderThickness(float t) { return BorderThickness(gui::Thickness{ t }); }
		/// 边框厚度 + 颜色一次设置
		D& Border(gui::Thickness t, gui::Color c) { get_self().self->BorderThickness(t); get_self().self->BorderColor(c); return get_self(); }
		D& Border(float t, gui::Color c) { return Border(gui::Thickness{ t }, c); }
		D& Border(float t, std::wstring_view hex) { return Border(gui::Thickness{ t }, gui::Colors::FromHex(std::wstring(hex))); }
		D& Border(float t, std::string_view hex) { return Border(gui::Thickness{ t }, gui::Colors::FromHex(HexToWide(hex))); }

		D& Corner(float r) { get_self().self->CornerRadius(r); return get_self(); }
		D& Opacity(float o) { get_self().self->Opacity(o); return get_self(); }
		D& Visible(bool v) { get_self().self->Visibility(v ? gui::Visibility::Visible : gui::Visibility::Collapsed); return get_self(); }
		D& Enabled(bool e) { get_self().self->IsEnabled(e); return get_self(); }
		D& HitTestVisible(bool v) { get_self().self->IsHitTestVisible(v); return get_self(); }
		D& ClipToBounds(bool v) { get_self().self->ClipToBounds(v); return get_self(); }
		D& Name(std::wstring n) { get_self().self->Name(std::move(n)); return get_self(); }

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

	/// 文本块
	inline TextBlockNode Text_(std::wstring text = L"")
	{
		TextBlockNode n;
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

} // namespace gui::ui
