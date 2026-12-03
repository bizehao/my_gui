// FlexLayout 示例：一个「仪表盘」界面，覆盖 FlexLayout 的主要能力：
//
//   * Direction        —— 整页用 Column，局部用 Row / Column 嵌套
//   * JustifyContent   —— 顶栏 / 底栏 SpaceBetween，对齐条 SpaceEvenly
//   * AlignItems       —— 柱状图 End（柱子贴底）、其余 Center / Stretch
//   * AlignContent     —— Wrap 标签云按 Start 排列
//   * Wrap             —— 热门标签放不下自动换行
//   * RowGap/ColumnGap —— 各层容器统一用 gap，不再手动塞 Margin
//   * SetGrow          —— 主体、指标卡、柱状图区按比例分配剩余空间
//   * SetBasis         —— 侧栏固定 220、侧栏内的弹性占位、进度条填充段
//   * SetAlignSelf     —— 底部三个色块分别 Start / 默认 / End
//
// 点击顶栏「切换侧栏」会隐藏左栏，可以直接看到 flex 如何把空间重新分给右侧。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Layout/FlexLayout.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/Button.h>
#include <gui/Dsl.h>

#include <memory>
#include <string>

namespace
{
	using namespace gui::ui;

	using gui::FlexAlign;
	using gui::FlexDirection;
	using gui::FlexJustify;
	using gui::FlexWrap;

	//====================================================================
	// 小工具
	//====================================================================

	/// 创建一个 FlexLayout，并同时设置主轴方向与行 / 列 gap
	std::shared_ptr<gui::FlexLayout> Flex(FlexDirection direction, float gap = 0.0f)
	{
		auto layout = std::make_shared<gui::FlexLayout>();
		layout->Direction(direction);
		layout->RowGap(gap);
		layout->ColumnGap(gap);
		return layout;
	}

	/// 白底圆角卡片（统一的内边距 / 描边）
	PanelNode Card(std::shared_ptr<gui::Layout> layout)
	{
		return Panel_(std::move(layout))
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#14000000")
			.Padding(14);
	}

	/// 次要说明文字
	TextBlockNode Caption(std::wstring text, float size = 12.0f)
	{
		return Text_(std::move(text)).FontSize(size).Foreground("#FF6B7280");
	}

	//====================================================================
	// 顶栏：左右两组子项，SpaceBetween 把它们推到两端
	//====================================================================
	PanelNode MakeHeader(winrt::delegate<> toggleSidebar)
	{
		auto brandLayout = Flex(FlexDirection::Row, 12);
		brandLayout->AlignItems(FlexAlign::Center);

		auto brand = Panel_(brandLayout).Children({
			Rect_().Size(44, 44).Corner(12).Background("#FF4F6BED"),
			Panel_(Flex(FlexDirection::Column, 2)).Children({
				Text_(L"FlexLayout 演示").FontSize(20).Foreground("#FF1B2333"),
				Caption(L"grow / basis / gap / wrap / align-self"),
			}),
		});

		auto actionLayout = Flex(FlexDirection::Row, 8);
		actionLayout->AlignItems(FlexAlign::Center);

		auto actions = Panel_(actionLayout).Children({
			Button_(L"切换侧栏").OnClick(std::move(toggleSidebar)),
			Button_(L"设置"),
			Button_(L"帮助"),
		});

		auto headerLayout = Flex(FlexDirection::Row, 12);
		headerLayout->AlignItems(FlexAlign::Center);
		headerLayout->JustifyContent(FlexJustify::SpaceBetween);

		return Panel_(headerLayout).Height(64).Children({ brand, actions });
	}

	//====================================================================
	// 侧栏：Column 方向，底部用 grow 占位把版本号压到最下方
	//====================================================================
	PanelNode MakeSidebar()
	{
		auto layout = Flex(FlexDirection::Column, 10);
		auto sidebar = Card(layout);

		sidebar->AddChild(Caption(L"导航"));

		const wchar_t* items[] = { L"仪表盘", L"组件", L"布局", L"主题", L"关于" };
		for (int i = 0; i < 5; ++i)
		{
			auto button = Button_(items[i]).Height(38).Corner(8).FontSize(13);
			if (i == 0)
			{
				button.Background("#FF4F6BED").Foreground("#FFFFFFFF");
			}
			else
			{
				button.Background("#FFF3F5FB").Foreground("#FF374151");
			}
			sidebar->AddChild(button);
		}

		// 弹性占位：grow = 1，吃掉侧栏剩余高度
		auto spacer = Rect_().Background("#00000000");
		layout->SetGrow(*spacer, 1);
		sidebar->AddChild(spacer);

		sidebar->AddChild(Caption(L"v0.1 · Yoga"));

		return sidebar;
	}

	//====================================================================
	// 指标行：三张卡片 grow 都是 1 → 永远等宽
	//====================================================================
	PanelNode MakeStats()
	{
		struct Stat
		{
			const wchar_t* label;
			const wchar_t* value;
			const wchar_t* color;
		};
		const Stat stats[] = {
			{ L"今日访问", L"12,846", L"#FF4F6BED" },
			{ L"转化率", L"3.72%", L"#FF16A34A" },
			{ L"平均耗时", L"182 ms", L"#FFEA580C" },
		};

		auto rowLayout = Flex(FlexDirection::Row, 14);
		auto row = Panel_(rowLayout).Height(112);

		for (const Stat& stat : stats)
		{
			auto cardLayout = Flex(FlexDirection::Column, 6);
			cardLayout->JustifyContent(FlexJustify::Center);

			auto card = Card(cardLayout).Children({
				Caption(stat.label),
				Text_(stat.value).FontSize(26).Foreground(stat.color),
			});

			rowLayout->SetGrow(*card, 1);
			row->AddChild(card);
		}

		return row;
	}

	//====================================================================
	// 柱状图卡片：柱子高度固定，容器 AlignItems = End 让它们贴底
	//====================================================================
	PanelNode MakeChart()
	{
		auto cardLayout = Flex(FlexDirection::Column, 10);
		auto card = Card(cardLayout);

		card->AddChild(Text_(L"每周活跃度").FontSize(14).Foreground("#FF1B2333"));

		auto barsLayout = Flex(FlexDirection::Row, 14);
		barsLayout->AlignItems(FlexAlign::End);
		barsLayout->JustifyContent(FlexJustify::SpaceBetween);

		auto bars = Panel_(barsLayout);
		cardLayout->SetGrow(*bars, 1); // 占满标题以下的全部高度

		const float heights[] = { 45.0f, 78.0f, 62.0f, 104.0f, 70.0f, 122.0f, 96.0f };
		for (int i = 0; i < 7; ++i)
		{
			bars->AddChild(
				Rect_()
					.Width(24)
					.Height(heights[i])
					.Corner(6)
					.Background(i == 5 ? "#FF4F6BED" : "#FFB6C4F8"));
		}

		card->AddChild(bars);
		return card;
	}

	//====================================================================
	// 标签云：Wrap 换行 + AlignContent 控制行的分布
	//====================================================================
	PanelNode MakeTagCard()
	{
		auto cardLayout = Flex(FlexDirection::Column, 10);
		auto card = Card(cardLayout);

		card->AddChild(Text_(L"热门标签").FontSize(14).Foreground("#FF1B2333"));

		auto tagsLayout = Flex(FlexDirection::Row, 8);
		tagsLayout->Wrap(FlexWrap::Wrap);
		tagsLayout->AlignContent(FlexAlign::Start);
		tagsLayout->AlignItems(FlexAlign::Center);

		auto tags = Panel_(tagsLayout);
		cardLayout->SetGrow(*tags, 1);

		const wchar_t* names[] = {
			L"C++23", L"WinUI", L"Composition", L"Yoga", L"Direct2D",
			L"布局", L"Flex", L"动画", L"DWrite", L"性能",
		};
		for (const wchar_t* name : names)
		{
			tags->AddChild(
				Button_(name)
					.Height(32)
					.Corner(16)
					.FontSize(12)
					.Background("#FFE8EDFD")
					.Foreground("#FF3B4FD8"));
		}

		card->AddChild(tags);
		return card;
	}

	//====================================================================
	// 任务进度：进度条内部用 basis 固定填充段，grow 吃掉剩余部分
	//====================================================================
	PanelNode MakeTaskCard()
	{
		auto cardLayout = Flex(FlexDirection::Column, 12);
		auto card = Card(cardLayout);

		card->AddChild(Text_(L"任务进度").FontSize(14).Foreground("#FF1B2333"));

		struct Task
		{
			const wchar_t* name;
			float percent;
			const wchar_t* color;
		};
		const Task tasks[] = {
			{ L"布局引擎", 0.78f, L"#FF4F6BED" },
			{ L"渲染管线", 0.56f, L"#FF16A34A" },
			{ L"输入系统", 0.34f, L"#FFEA580C" },
		};

		for (const Task& task : tasks)
		{
			auto rowLayout = Flex(FlexDirection::Row, 12);
			rowLayout->AlignItems(FlexAlign::Center);

			auto row = Panel_(rowLayout).Height(20);
			row->AddChild(Caption(task.name));
			row->AddChild(
				Text_(std::to_wstring(static_cast<int>(task.percent * 100)) + L"%")
					.FontSize(12)
					.Foreground("#FF6B7280"));

			auto trackLayout = Flex(FlexDirection::Row, 0);
			auto track = Panel_(trackLayout)
				.Height(8)
				.Corner(4)
				.Background("#FFE8ECF4")
				.ClipToBounds(true);
			rowLayout->SetGrow(*track, 1); // 轨道填满名字与百分比之间的空隙

			auto fill = Rect_().Height(8).Corner(4).Background(task.color);
			trackLayout->SetBasis(*fill, task.percent * 160.0f); // 固定像素宽度
			auto rest = Rect_().Background("#00000000");
			trackLayout->SetGrow(*rest, 1);

			track->AddChild(fill);
			track->AddChild(rest);

			row->AddChild(track);
			card->AddChild(row);
		}

		return card;
	}

	//====================================================================
	// align-self 演示：容器 AlignItems = Center，三个色块各自覆写
	//====================================================================
	PanelNode MakeAlignSelfStrip()
	{
		auto layout = Flex(FlexDirection::Row, 16);
		layout->AlignItems(FlexAlign::Center);
		layout->JustifyContent(FlexJustify::SpaceEvenly);

		auto strip = Card(layout).Height(90);
		strip->AddChild(Caption(L"align-self 演示"));

		auto top = Rect_().Size(64, 20).Corner(6).Background("#FF9FB3F7");
		auto middle = Rect_().Size(64, 40).Corner(6).Background("#FF4F6BED");
		auto bottom = Rect_().Size(64, 56).Corner(6).Background("#FF243B8F");

		layout->SetAlignSelf(*top, FlexAlign::Start);
		layout->SetAlignSelf(*bottom, FlexAlign::End);
		// middle 保持 Auto → 沿用容器 AlignItems（Center）

		strip->AddChild(top);
		strip->AddChild(middle);
		strip->AddChild(bottom);
		return strip;
	}

	//====================================================================
	// 底栏
	//====================================================================
	PanelNode MakeFooter()
	{
		auto layout = Flex(FlexDirection::Row, 12);
		layout->JustifyContent(FlexJustify::SpaceBetween);
		layout->AlignItems(FlexAlign::Center);

		return Panel_(layout).Height(24).Children({
			Caption(L"提示：拖动窗口边缘，观察 grow / basis 如何重新分配空间"),
			Caption(L"FlexLayout + Yoga"),
		});
	}

	//====================================================================
	// 组装整页
	//====================================================================
	void BuildUi(gui::Panel& host)
	{
		auto rootLayout = Flex(FlexDirection::Column, 14);
		auto root = Panel_(rootLayout)
			.Padding(18)
			.Background("#99EEF2F7");

		auto sidebar = MakeSidebar();
		auto sidebarControl = static_cast<std::shared_ptr<gui::Control>>(sidebar);

		auto header = MakeHeader([sidebarControl]
		{
			sidebarControl->Visibility(
				sidebarControl->Visibility() == gui::Visibility::Visible
					? gui::Visibility::Collapsed
					: gui::Visibility::Visible);
		});

		// ---- 主体：左固定侧栏 + 右自适应内容区 ----
		auto bodyLayout = Flex(FlexDirection::Row, 14);
		auto body = Panel_(bodyLayout);
		rootLayout->SetGrow(*body, 1);           // 吃掉窗口剩余高度

		bodyLayout->SetBasis(*sidebar, 220);     // 主轴（水平）基准 220，不参与伸缩
		bodyLayout->SetShrink(*sidebar, 0);      // 窗口太窄时也不压缩侧栏

		auto mainLayout = Flex(FlexDirection::Column, 14);
		auto main = Panel_(mainLayout);
		bodyLayout->SetGrow(*main, 1);

		main->AddChild(MakeStats());

		// ---- 中间行：图表 grow 2，右列 grow 1 ----
		auto midLayout = Flex(FlexDirection::Row, 14);
		auto mid = Panel_(midLayout);
		mainLayout->SetGrow(*mid, 1);

		auto chart = MakeChart();
		midLayout->SetGrow(*chart, 2);

		auto rightLayout = Flex(FlexDirection::Column, 14);
		auto right = Panel_(rightLayout);
		midLayout->SetGrow(*right, 1);

		auto tags = MakeTagCard();
		auto tasks = MakeTaskCard();
		rightLayout->SetGrow(*tags, 1);          // 两张卡片各占右列一半高度
		rightLayout->SetGrow(*tasks, 1);

		right->AddChild(tags);
		right->AddChild(tasks);

		mid->AddChild(chart);
		mid->AddChild(right);

		main->AddChild(mid);
		main->AddChild(MakeAlignSelfStrip());

		body->AddChild(sidebar);
		body->AddChild(main);

		root->AddChild(header);
		root->AddChild(body);
		root->AddChild(MakeFooter());

		host.AddChild(root);
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App& app = gui::App::Get();

	gui::Window wnd(L"FlexLayout 演示 —— 拖动窗口观察弹性布局");
	wnd.SetMinSize(900, 600);
	wnd.SetSize(1240, 820);
	wnd.SetCenter();
	wnd.Acrylic(true);   // 根面板是半透明的，能看到窗口背后的亚克力模糊

	BuildUi(*wnd.RootPanel());

	wnd.Show(nCmdShow);
	return app.Run();
}
