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
#include <gui/Core/ContentControl.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <gui/Util/Colors.h>

#include <cmath>
#include <format>
#include <functional>
#include <memory>
#include <random>
#include <span>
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

		gui::Size MeasureOverride(gui::Size) override
		{
			++g_measureCount;
			return gui::Size{ kBoxWidth, kBoxHeight };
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
		}

	private:
		int m_seq = 0;
	};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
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
			const gui::Size desired = child->DesiredSize();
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

		const gui::Size contentSize = container->DesiredSize();
		std::wstring text = std::format(
			L"控件 {}   measure {}   layout {}   render {}   当前脏 {}\n"
			L"Desired 异常 {}   Bounds 异常 {}   容器内容 {:.0f} x {:.0f}",
			children.size(), g_measureCount, g_layoutCount, g_renderCount, dirty,
			badDesired, badBounds, contentSize.Width, contentSize.Height);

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
