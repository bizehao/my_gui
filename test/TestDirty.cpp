//====================================================================
//  Measure / Layout / Render 脏标记校验
//
//  演示动态增删子控件时，框架的脏标记与布局结果是否符合预期：
//    * 每个色块（ProbeBox）统计自己被 measure / layout / render 的次数
//    * 面板实时显示累计次数、当前脏控件数、Desired / Bounds 是否与内在尺寸一致
//
//  可以观察到的正确行为：
//    * 添加 1 个 → render +1（只有新控件需要首次绘制）
//    * 什么都不做点「刷新」→ render 不变（静态时没有无谓重绘）
//    * 改容器 Padding → layout 增加、render 不变（子元素只是移动，尺寸没变）
//    * 删除 → 剩余控件不被重画
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/CompositionHost.h>
#include <gui/Core/ContentControl.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>
#include <gui/Controls/ScrollView.h>
#include <gui/Controls/Slider.h>
#include <gui/Controls/VirtualListView.h>
#include <gui/Controls/SplitContainer.h>
#include <gui/Dsl.h>
#include <gui/Util/Colors.h>

#include <cmath>
#include <cstdio>
#include <format>
#include <functional>
#include <memory>
#include <random>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	using namespace gui::ui;

	constexpr float kBoxWidth = 120.0f;
	constexpr float kBoxHeight = 88.0f;

	int g_measureCount = 0;
	int g_layoutCount = 0;
	int g_renderCount = 0;

	gui::Color BoxColor(int seq)
	{
		static const gui::Color kPalette[] = {
			gui::Colors::FromHex(L"#FF60A5FA"),
			gui::Colors::FromHex(L"#FF34D399"),
			gui::Colors::FromHex(L"#FFF59E0B"),
			gui::Colors::FromHex(L"#FFA78BFA"),
			gui::Colors::FromHex(L"#FFFB7185"),
			gui::Colors::FromHex(L"#FF22D3EE"),
		};
		return kPalette[static_cast<std::size_t>(seq) % 6];
	}

	/// 探针方块：内在尺寸固定，由 MeasureOverride 提供。
	/// 必须是叶子控件（非布局容器）才会被绑定 Yoga measure 回调，
	/// 否则 Yoga 不会向它要尺寸。
	class ProbeBox final : public gui::Control
	{
	public:
		explicit ProbeBox(int seq)
		{
			CornerRadius(10.0f);

			gui::ControlStyle style;
			style.normal.Background(BoxColor(seq));
			Style(std::move(style));
		}

		int Seq() const noexcept { return m_seq; }
		int MeasureCount = 0;
		int RenderCount = 0;
		int ContentSizeChanges = 0;
		bool RedrawDuringRender = false;
		bool RelayoutDuringMeasure = false;

		void RequestRedraw() { InvalidateRender(); }
		void RequestMeasure() { InvalidateMeasure(); }

		gui::Size MeasureOverride(const MeasureConstraints&) override
		{
			++g_measureCount;
			++MeasureCount;
			if (std::exchange(RelayoutDuringMeasure, false))
			{
				InvalidateLayout();
			}
			return gui::Size{ kBoxWidth, kBoxHeight };
		}

		void OnContentSizeChanged(gui::Size) override
		{
			++ContentSizeChanges;
		}

		void OnLayoutApplied() override
		{
			++g_layoutCount;
			gui::Control::OnLayoutApplied();
		}

		void RenderOverride() override
		{
			// 背景由基类的合成层绘制，这里只统计「本控件被重画」的次数
			++g_renderCount;
			++RenderCount;
			if (std::exchange(RedrawDuringRender, false))
			{
				InvalidateRender();
			}
		}

	private:
		int m_seq = 0;
	};

	int VerifyDirty()
	{
		const HWND hwnd = ::CreateWindowExW(0, L"Static", L"", WS_POPUP, 0, 0, 800, 600,
			nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
		if (!hwnd)
		{
			std::fputs("Could not create the regression test window.\n", stderr);
			return 1;
		}

		int failures = 0;
		const auto check = [&failures](bool passed, const char* label)
		{
			if (!passed)
			{
				++failures;
				std::fprintf(stderr, "FAIL: %s\n", label);
			}
		};
		const auto closeEnough = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
		const auto pad = [](float p)
		{
			return gui::LengthThickness{ gui::LengthValue::Point(p), gui::LengthValue::Point(p),
				gui::LengthValue::Point(p), gui::LengthValue::Point(p) };
		};

		// 未挂载的 Panel 没有布局帧，属性变更也必须立即同步到 Yoga。
		gui::Panel panel;
		const auto node = panel.YogaNode();
		const auto hasDefaultFlex = [&] {
			return YGNodeStyleGetFlexDirection(node) == YGFlexDirectionColumn &&
				YGNodeStyleGetFlexWrap(node) == YGWrapNoWrap &&
				YGNodeStyleGetJustifyContent(node) == YGJustifyFlexStart &&
				YGNodeStyleGetAlignItems(node) == YGAlignStretch &&
				YGNodeStyleGetAlignContent(node) == YGAlignFlexStart &&
				YGNodeStyleGetGap(node, YGGutterRow) == 0.0f &&
				YGNodeStyleGetGap(node, YGGutterColumn) == 0.0f;
		};
		check(hasDefaultFlex(), "a new panel has the default flex styles");
		panel.Overflow(gui::Overflow::Scroll);
		check(YGNodeStyleGetOverflow(node) == YGOverflowScroll && panel.ClipToBounds(),
			"panel overflow updates its Yoga node and clips its children");
		panel.Overflow(gui::Overflow::Visible);
		check(YGNodeStyleGetOverflow(node) == YGOverflowVisible && !panel.ClipToBounds(),
			"visible panel overflow releases child clipping");
		panel.FlexDirection(gui::FlexDirection::RowReverse);
		panel.Wrap(gui::FlexWrap::WrapReverse);
		panel.JustifyContent(gui::FlexJustify::SpaceEvenly);
		panel.AlignItems(gui::FlexAlign::Center);
		panel.SetValue(gui::Panel::AlignContentProperty(), gui::FlexAlign::End);
		panel.RowGap(7.0f);
		panel.ColumnGap(13.0f);
		check(YGNodeStyleGetFlexDirection(node) == YGFlexDirectionRowReverse &&
			YGNodeStyleGetFlexWrap(node) == YGWrapWrapReverse &&
			YGNodeStyleGetJustifyContent(node) == YGJustifySpaceEvenly &&
			YGNodeStyleGetAlignItems(node) == YGAlignCenter &&
			YGNodeStyleGetAlignContent(node) == YGAlignFlexEnd &&
			YGNodeStyleGetGap(node, YGGutterRow) == 7.0f &&
			YGNodeStyleGetGap(node, YGGutterColumn) == 13.0f,
			"flex properties update Yoga before attachment");
		panel.RowGap(-1.0f);
		check(panel.RowGap() == 0.0f && YGNodeStyleGetGap(node, YGGutterRow) == 0.0f &&
			YGNodeStyleGetGap(node, YGGutterColumn) == 13.0f, "negative row gap clamps independently");
		for (const auto* property : { &gui::Panel::FlexDirectionProperty(), &gui::Panel::WrapProperty(),
			&gui::Panel::JustifyContentProperty(), &gui::Panel::AlignItemsProperty(),
			&gui::Panel::AlignContentProperty(), &gui::Panel::RowGapProperty(), &gui::Panel::ColumnGapProperty() })
		{
			panel.ClearValue(*property);
		}
		check(hasDefaultFlex(), "ClearValue restores the default flex styles");

		gui::SplitContainer split;
		check(YGNodeStyleGetFlexDirection(split.YogaNode()) == YGFlexDirectionRow &&
			YGNodeStyleGetAlignItems(split.YogaNode()) == YGAlignStretch,
			"a new split container has its default Yoga styles");
		split.Orientation(gui::Orientation::Vertical);
		check(YGNodeStyleGetFlexDirection(split.YogaNode()) == YGFlexDirectionColumn,
			"changing split orientation updates Yoga immediately");
		split.Orientation(gui::Orientation::Horizontal);
		check(YGNodeStyleGetFlexDirection(split.YogaNode()) == YGFlexDirectionRow,
			"changing split orientation back updates Yoga immediately");

		gui::CompositionHost host;
		host.InitComposition(hwnd);
		host.HandleDpiChanged(96);
		host.HandleSize(800, 600);
		auto& root = *host.RootPanel();

		const auto probe = std::make_shared<ProbeBox>(0);
		probe->RelayoutDuringMeasure = true;
		root.AddChild(probe);
		root.FlexDirection(gui::FlexDirection::Row);
		check(YGNodeStyleGetFlexDirection(root.YogaNode()) == YGFlexDirectionRow,
			"panel flex direction is ready before the first layout");
		probe->RequestMeasure();
		probe->RequestMeasure();
		host.HandlePaint();
		check(probe->MeasureCount > 0 && host.m_layoutDirty, "layout request during measure survives");
		root.FlexDirection(gui::FlexDirection::Column);
		check(YGNodeStyleGetFlexDirection(root.YogaNode()) == YGFlexDirectionColumn,
			"panel flex direction updates immediately on an attached control");
		host.HandlePaint();
		root.ColumnGap(8.0f);
		check(host.m_layoutDirty && YGNodeStyleGetGap(root.YogaNode(), YGGutterColumn) == 8.0f,
			"an attached panel updates Yoga immediately and requests layout");
		host.HandlePaint();
		root.ColumnGap(8.0f);
		check(!host.m_layoutDirty, "repeating the same gap does not request layout");
		root.ClearValue(gui::Panel::ColumnGapProperty());
		check(host.m_layoutDirty && root.ColumnGap() == 0.0f, "clearing a changed gap requests layout");
		probe->Width(gui::DimensionValue::Point(kBoxWidth));
		probe->Height(gui::DimensionValue::Point(kBoxHeight));
		probe->Position(gui::PositionType::Absolute);
		probe->Inset(gui::Edge::Left, gui::DimensionValue::Point(25.0f));
		host.HandlePaint();
		check(closeEnough(probe->ActualOffset().X, 25.0f), "normal Panel preserves absolute positioning");

		probe->RedrawDuringRender = true;
		probe->RequestRedraw();
		const int beforeRedraw = probe->RenderCount;
		host.HandlePaint();
		check(host.m_renderDirty && host.m_frameScheduled && probe->IsRenderDirty() &&
			probe->RenderCount == beforeRedraw + 1, "render request during drawing schedules another frame");
		host.HandlePaint();
		check(!probe->IsRenderDirty() && probe->RenderCount == beforeRedraw + 2, "the next frame draws the probe");
		const int beforeLayout = probe->ContentSizeChanges;
		probe->Inset(gui::Edge::Left, gui::DimensionValue::Point(32.0f));
		host.HandlePaint();
		check(closeEnough(probe->ActualOffset().X, 32.0f) && probe->RenderCount == beforeRedraw + 2 &&
			probe->ContentSizeChanges == beforeLayout, "position-only layout skips drawing and size callback");

		probe->Padding(pad(10));
		host.HandlePaint();
		check(closeEnough(probe->ActualWidth(), kBoxWidth) && closeEnough(probe->ContentSize().Width, 100.0f) &&
			probe->RenderCount == beforeRedraw + 3 &&
			probe->ContentSizeChanges == beforeLayout + 1, "padding redraws with a fixed border box");

		const auto sibling = std::make_shared<ProbeBox>(1);
		root.AddChild(sibling);
		probe->Inset(gui::Edge::Left, gui::DimensionValue::Point(41.0f));
		host.HandlePaint();
		check(closeEnough(probe->ActualOffset().X, 41.0f) && closeEnough(sibling->ActualOffset().Y, 0.0f) &&
			YGNodeStyleGetPositionType(sibling->YogaNode()) == YGPositionTypeRelative,
			"an absolute child keeps its inset and leaves its sibling in normal flow");
		probe->Position(gui::PositionType::Relative);
		host.HandlePaint();
		check(closeEnough(sibling->ActualOffset().Y, kBoxHeight),
			"returning a child to normal flow moves its sibling");
		probe->Position(gui::PositionType::Absolute);
		host.HandlePaint();
		check(closeEnough(probe->ActualOffset().X, 41.0f) && closeEnough(sibling->ActualOffset().Y, 0.0f),
			"switching back to absolute preserves the child's inset");
		root.RemoveChild(sibling.get());

		probe->Display(gui::DisplayMode::None);
		probe->Visibility(gui::Visibility::Collapsed);
		probe->Visibility(gui::Visibility::Visible);
		const int beforeHidden = probe->RenderCount;
		probe->RequestRedraw();
		host.HandlePaint();
		check(YGNodeStyleGetDisplay(probe->YogaNode()) == YGDisplayNone && probe->RenderCount == beforeHidden &&
			!probe->GetVisual().Parent().IsVisible() && !probe->HitTest({ 42.0f, 1.0f }),
			"Display(None) survives the visibility round trip and suppresses drawing and hits");
		probe->Display(gui::DisplayMode::Flex);
		host.HandlePaint();
		check(probe->RenderCount == beforeHidden + 1 && probe->GetVisual().Parent().IsVisible(),
			"showing a hidden control redraws it");

		const int beforeDpi = probe->RenderCount;
		host.HandleDpiChanged(120);
		host.HandleSize(1000, 750);
		host.HandlePaint();
		check(closeEnough(probe->ActualWidth(), kBoxWidth) && closeEnough(probe->GetVisual().Size().x, 125.0f) &&
			probe->RenderCount == beforeDpi + 1, "DPI updates visual pixels at the same logical size");

		root.RemoveChild(probe.get());
		check(!probe->Parent() && !YGNodeGetOwner(probe->YogaNode()), "removing a control clears both parent links");
		root.AddChild(probe);
		host.HandlePaint();
		check(probe->Parent() == &root && probe->RenderCount == beforeDpi + 2 &&
			YGNodeStyleGetPositionType(probe->YogaNode()) == YGPositionTypeAbsolute &&
			closeEnough(probe->ActualOffset().X, 41.0f), "reattaching redraws without changing positioning");

		root.ClearChildren();
		const auto scroll = std::make_shared<gui::ScrollView>();
		check(YGNodeStyleGetFlexDirection(scroll->YogaNode()) == YGFlexDirectionColumn &&
			YGNodeStyleGetOverflow(scroll->YogaNode()) == YGOverflowScroll,
			"a new scroll view has its default Yoga styles");
		scroll->Content(probe);
		root.AddChild(scroll);
		scroll->VerticalScrollMode(gui::ScrollMode::Disabled);
		scroll->HorizontalScrollMode(gui::ScrollMode::Enabled);
		check(YGNodeStyleGetFlexDirection(scroll->YogaNode()) == YGFlexDirectionRow &&
			YGNodeStyleGetOverflow(scroll->YogaNode()) == YGOverflowScroll,
			"scroll modes update Yoga before the first layout");
		host.HandlePaint();
		check(YGNodeStyleGetFlexDirection(scroll->YogaNode()) == YGFlexDirectionRow &&
			YGNodeStyleGetOverflow(scroll->YogaNode()) == YGOverflowScroll && !host.m_layoutDirty,
			"horizontal scrolling updates direction and overflow before layout");
		scroll->HorizontalScrollMode(gui::ScrollMode::Disabled);
		host.HandlePaint();
		check(YGNodeStyleGetFlexDirection(scroll->YogaNode()) == YGFlexDirectionColumn &&
			YGNodeStyleGetOverflow(scroll->YogaNode()) == YGOverflowHidden && !host.m_layoutDirty,
			"disabling scrolling updates layout styles without another frame");

		root.ClearChildren();
		root.Padding(pad(12));
		for (int i = 0; i < 16; ++i)
		{
			auto filler = std::make_shared<gui::Control>();
			filler->Width(gui::DimensionValue::Point(0));
			filler->Height(gui::DimensionValue::Point(0));
			root.AddChild(std::move(filler));
		}
		const auto wrapper = std::make_shared<gui::Panel>();
		wrapper->Display(gui::DisplayMode::Contents);
		wrapper->ClipToBounds(true);
		wrapper->Visibility(gui::Visibility::Collapsed);
		const auto child = std::make_shared<ProbeBox>(1);
		child->Width(gui::DimensionValue::Point(40.0f));
		child->Height(gui::DimensionValue::Point(20.0f));
		wrapper->AddChild(child);
		root.AddChild(wrapper);
		host.HandlePaint();
		check(child->RenderCount == 0 && !wrapper->GetVisual().Parent().IsVisible(), "preconfigured hidden subtree stays hidden");
		wrapper->Visibility(gui::Visibility::Visible);
		host.HandlePaint();
		const auto topLeft = child->PointToRoot({});
		check(wrapper->ActualWidth() == 0.0f && closeEnough(topLeft.X, 12.0f) && closeEnough(topLeft.Y, 12.0f) &&
			child->RenderCount == 1 && root.HitTest({ 13.0f, 13.0f }) == child.get(),
			"Contents children retain Yoga coordinates and work with the Panel hit-test index");

		root.ClearChildren();
		const auto list = std::make_shared<gui::VirtualListView>();
		list->Width(gui::DimensionValue::Point(300.0f));
		list->Height(gui::DimensionValue::Point(192.0f));
		list->ItemCount([] { return 100; });
		list->RenderItem([](int index, bool) { return std::make_shared<ProbeBox>(index); });
		root.AddChild(list);
		host.HandlePaint();
		host.HandlePaint();
		check(!list->Children().empty(), "the list mounts its visible rows");
		if (!list->Children().empty())
		{
			const auto listVisual = list->GetVisual().as<winrt::Windows::UI::Composition::SpriteVisual>();
			const auto firstRow = list->Children().front();
			const float firstY = firstRow->PointToRoot({}).Y;
			list->ScrollOffset(1.0f);
			check(!host.m_layoutDirty && !list->IsRenderDirty() && !listVisual.Brush() &&
				closeEnough(firstRow->PointToRoot({}).Y, firstY - 1.0f),
				"scrolling within the same rows only updates Composition visuals");
			list->ScrollToIndex(40);
			check(host.m_layoutDirty && !firstRow->Parent() && !YGNodeGetOwner(firstRow->YogaNode()),
				"scrolling to a new group schedules layout and detaches the old rows");
			host.HandlePaint();
			check(!list->Children().empty() && list->Children().front()->ActualHeight() > 0.0f &&
				!listVisual.Brush(), "newly mounted rows get layout without a list surface");
		}

		root.ClearChildren();
		auto slider = std::make_shared<gui::Slider>();
		slider->IsEnabled(false);
		root.AddChild(slider);
		host.HandlePaint();
		check(slider->PseudoClasses() == gui::PseudoClass::Disabled,
			"disabling before attachment sets the disabled style");
		slider->IsEnabled(true);
		check(slider->PseudoClasses() == gui::PseudoClass::None,
			"enabling does not simulate a hover or press");
		auto trackPoint = [&](float x) {
			auto pt = slider->PointToRoot({ x, 12 });
			return MAKELPARAM(int(pt.X), int(pt.Y));
		};
		host.HandleMouseDown(WM_LBUTTONDOWN, trackPoint(15));
		check(slider->HasPseudoClass(gui::PseudoClass::Pressed), "the slider starts a drag");
		const double before = slider->Value();
		slider->IsEnabled(false);
		slider->IsEnabled(true);
		host.HandleMouseMove(0, trackPoint(90));
		check(slider->Value() == before && !slider->HasPseudoClass(gui::PseudoClass::Pressed),
			"disabling a slider cancels the drag even if the release is missed");
		host.HandleMouseUp(WM_LBUTTONUP, trackPoint(90));
		host.HandleMouseDown(WM_LBUTTONDOWN, trackPoint(70));
		const double dragged = slider->Value();
		host.HandleCaptureChanged();
		check(dragged > 0 && slider->Value() == dragged && !slider->HasPseudoClass(gui::PseudoClass::Pressed),
			"losing mouse capture ends the drag without jumping to zero");
		host.HandleMouseUp(WM_LBUTTONUP, trackPoint(70));
		host.HandleMouseMove(0, trackPoint(60));
		host.HandleMouseDown(WM_LBUTTONDOWN, trackPoint(60));
		const double recycled = slider->Value();
		root.ClearChildren();
		root.AddChild(slider);
		host.HandlePaint();
		check(slider->PseudoClasses() == gui::PseudoClass::None, "recycled controls drop hover and press");
		host.HandleMouseMove(0, trackPoint(100));
		check(slider->Value() == recycled, "a recycled slider does not resume a stale drag");
		root.ClearChildren();
		auto editor = std::make_shared<gui::TextBox>();
		editor->Width(gui::DimensionValue::Point(160));
		editor->Height(gui::DimensionValue::Point(32));
		root.AddChild(editor);
		host.HandlePaint();
		int edits = 0;
		const auto token = editor->TextChanged([&] { ++edits; });
		editor->Text(L"abc");
		editor->Text(L"abc");
		editor->Focus();
		editor->SelectAll();
		host.HandleCharInput(L'歌');
		check(edits == 2 && editor->Text() == L"歌", "replacing a selection publishes only the final text");
		host.HandleKeyDown(VK_BACK);
		check(edits == 3 && editor->Text().empty(), "backspace publishes the updated text");
		editor->TextChanged(token);
		editor->Text(L"xyz");
		check(edits == 3, "text change subscriptions can be removed");
		host.HandleMouseDown(WM_LBUTTONDOWN, MAKELPARAM(280, 100));
		host.HandleMouseUp(WM_LBUTTONUP, MAKELPARAM(280, 100));
		host.HandleCharInput(L'!');
		check(!editor->IsFocused() && editor->Text() == L"xyz",
			"clicking outside the editor returns keyboard input to the window");
		editor->Focus();
		editor->IsEnabled(false);
		host.HandleCharInput(L'!');
		check(!editor->IsFocused() && editor->Text() == L"xyz",
			"disabling a focused editor stops keyboard input");

		host.HandleDestroy();
		::DestroyWindow(hwnd);
		return failures ? 1 : 0;
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int nCmdShow)
{
	gui::App::Init();
	if (std::wstring_view{ commandLine } == L"--verify")
	{
		return VerifyDirty();
	}
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"Measure / Layout / Render 校验");
	wnd.SetMinSize(900, 620);
	wnd.SetSize(1000, 720);
	wnd.SetCenter();

	//---------------- 动态容器（换行排列色块） ----------------

	auto container = std::make_shared<gui::Panel>();
	container->FlexDirection(gui::FlexDirection::Row);
	container->Wrap(gui::FlexWrap::Wrap);
	container->RowGap(12.0f);
	container->ColumnGap(12.0f);

	//---------------- 诊断输出 ----------------

	auto stat = Text_(L"").FontSize(13).Foreground("#FF374151");
	const auto statText = stat.self;

	// 文本没变就不重写，避免诊断刷新本身制造渲染噪声
	std::wstring lastText;

	std::function<void()> refresh = [container, statText, &lastText]
	{
		const auto children = container->Children();

		int badDesired = 0;
		int badBounds = 0;
		int dirty = 0;
		for (const auto &child : children)
		{
			const gui::Size desired = child->LayoutSlotSize();
			const gui::Rect bound = child->Bound();
			if (std::fabs(desired.Width - kBoxWidth) > 0.5f ||
				std::fabs(desired.Height - kBoxHeight) > 0.5f)
			{
				++badDesired;
			}
			if (std::fabs(bound.Width - kBoxWidth) > 0.5f ||
				std::fabs(bound.Height - kBoxHeight) > 0.5f)
			{
				++badBounds;
			}
			if (child->IsRenderDirty())
			{
				++dirty;
			}
		}

		const gui::Size LayoutSlotSize = container->LayoutSlotSize();
		std::wstring text = std::format(
			L"控件 {}   measure {}   layout {}   render {}   当前脏 {}\n"
			L"Desired 异常 {}   Bounds 异常 {}   容器内容 {:.0f} x {:.0f}",
			children.size(), g_measureCount, g_layoutCount, g_renderCount, dirty,
			badDesired, badBounds, LayoutSlotSize.Width, LayoutSlotSize.Height);

		if (text != lastText)
		{
			lastText = std::move(text);
			statText->Text(lastText);
		}
	};

	//---------------- 操作 ----------------

	int nextSeq = 1;
	std::mt19937 rng{ 20261214 };

	auto addBoxes = [&](int count)
	{
		for (int i = 0; i < count; ++i)
		{
			container->AddChild(std::make_shared<ProbeBox>(nextSeq++));
		}
		refresh();
	};

	auto removeLast = [&]
	{
		const auto children = container->Children();
		if (children.empty())
		{
			refresh();
			return;
		}
		// 先持有一份引用：RemoveChild 之后容器不再持有它，避免访问失效的 span
		const auto victim = children.back();
		container->RemoveChild(victim.get());
		refresh();
	};

	auto removeRandom = [&]
	{
		const auto children = container->Children();
		if (children.empty())
		{
			refresh();
			return;
		}
		std::uniform_int_distribution<std::size_t> dist(0, children.size() - 1);
		const auto victim = children[dist(rng)];
		container->RemoveChild(victim.get());
		refresh();
	};

	auto clearAll = [&]
	{
		container->ClearChildren();
		refresh();
	};

	// 改容器 padding：子元素只会移动，尺寸不变 —— 预期 layout 增加、render 不变
	bool widePadding = false;
	auto togglePadding = [&]
	{
		widePadding = !widePadding;
		const float value = widePadding ? 28.0f : 8.0f;
		container->Padding(gui::LengthThickness{
			gui::LengthValue::Point(value), gui::LengthValue::Point(value),
			gui::LengthValue::Point(value), gui::LengthValue::Point(value) });
		refresh();
	};

	// 改容器宽度：可用空间变化 → 换行结果变化 → 子元素尺寸可能跟着变
	auto toggleWidth = [&]
	{
		const auto current = wnd.RootPanel()->ActualWidth();
		container->Width(gui::DimensionValue::Point(
			container->ActualWidth() > 0.0f && container->ActualWidth() > current * 0.6f
				? current * 0.5f
				: current * 0.9f));
		refresh();
	};

	//---------------- 界面 ----------------

	auto btnAdd = Button_(L"添加 1 个").FontSize(13);
	auto btnAdd5 = Button_(L"添加 5 个").FontSize(13);
	auto btnRemoveLast = Button_(L"删除末尾").FontSize(13);
	auto btnRemoveRandom = Button_(L"随机删除").FontSize(13);
	auto btnClear = Button_(L"清空").FontSize(13);
	auto btnPadding = Button_(L"改 Padding").FontSize(13);
	auto btnRefresh = Button_(L"刷新").FontSize(13);

	btnAdd.self->Click([addBoxes] { addBoxes(1); });
	btnAdd5.self->Click([addBoxes] { addBoxes(5); });
	btnRemoveLast.self->Click([removeLast] { removeLast(); });
	btnRemoveRandom.self->Click([removeRandom] { removeRandom(); });
	btnClear.self->Click([clearAll] { clearAll(); });
	btnPadding.self->Click([togglePadding] { togglePadding(); });
	btnRefresh.self->Click([refresh] { refresh(); });

	auto toolbar = Flex_(gui::FlexDirection::Row, 8)
		.Children({
			btnAdd,
			btnAdd5,
			btnRemoveLast,
			btnRemoveRandom,
			btnClear,
			btnPadding,
			btnRefresh,
		});

	auto card = Card_(gui::FlexDirection::Column, 0)
		.Background("#FFFFFFFF")
		.Corner(12)
		.Border(1, "#FFE5E7EB")
		.Padding(gui::LengthThickness{
			gui::LengthValue::Point(16), gui::LengthValue::Point(16),
			gui::LengthValue::Point(16), gui::LengthValue::Point(16) })
		.Children({ FlexItem(container).Grow(1) });

	auto root = Flex_(gui::FlexDirection::Column, 12)
		.Grow(1).Basis(0)
		.Padding(20)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"Measure / Layout / Render 校验").FontSize(20).Foreground("#FF111827"),
			Text_(L"动态增删子控件，观察累计 measure / layout / render 次数与脏标记是否按预期变化")
				.FontSize(12).Foreground("#FF6B7280"),
			toolbar,
			stat,
			FlexItem(card).Grow(1),
			Text_(L"提示：「刷新」只采样不改状态，render 计数应保持不变；「改 Padding」只移动子元素，layout 增加但 render 不应增加")
				.FontSize(12).Foreground("#FF9CA3AF"),
		});

	wnd.RootPanel()->AddChild(root);

	// 初始放几个，便于直接观察
	addBoxes(4);

	wnd.Show(nCmdShow);

	// 每 200ms 采样一次：布局与渲染发生在帧回调里，
	// 操作刚结束时读到的还是上一帧的状态
	::SetTimer(wnd.Handle(), 1, 200, nullptr);
	wnd.Timer([refresh](UINT id)
	{
		if (id == 1)
		{
			refresh();
		}
	});

	return app.Run();
}
