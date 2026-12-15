// 与 TestLayout.cpp 完全相同的「仪表盘」效果，但整棵树都用 gui::ui DSL 构建：
//
//   Flex_(方向, gap)                     —— FlexNode：自带 Panel + FlexLayout
//       .JustifyContent / .AlignItems ...  —— 容器属性
//       .Children({ ... })                 —— 子项列表
//       FlexItem(node).Grow(1)             —— 子项 flex 属性
//
// 覆盖：FlexDirection / Wrap / JustifyContent / AlignItems / AlignContent /
//       RowGap / ColumnGap / grow / shrink / basis / align-self。
//
// 点击顶栏「切换侧栏」会隐藏左栏，可以直接看到 flex 如何把空间重新分给右侧。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <memory>
#include <string>

namespace
{
	using namespace gui::ui;

	//====================================================================
	// 小工具
	//====================================================================

	/// 白底圆角卡片（Card 容器 + 统一的内边距 / 描边 / 投影）
	CardNode Card(FlexDirection direction = FlexDirection::Column, float gap = 0.0f)
	{
		return Card_(direction, gap)
			.Padding(14)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#14000000")
			.Shadow(18.0f, 0.22f, 6.0f);
	}

	/// 次要说明文字
	TextBlockNode Caption(std::wstring text, float size = 12.0f)
	{
		return Text_(std::move(text)).FontSize(size).Foreground("#FF6B7280");
	}

	/// 标签按钮的四态样式：悬停 / 按下的背景交给样式层，文字颜色是控件自身属性
	gui::ControlStyle TagStyle()
	{
		gui::ControlStyle style;
		style.normal.Background(gui::Colors::FromHex(L"#FFE8EDFD"));
		style.pointerOver.Background(gui::Colors::FromHex(L"#FFD8E0FB"));
		style.pressed.Background(gui::Colors::FromHex(L"#FFC6D3FA"));
		return style;
	}

	//====================================================================
	// 顶栏：SpaceBetween 把两组子项推到两端
	//====================================================================
	FlexNode MakeHeader(winrt::delegate<> toggleSidebar)
	{
		auto brand = Flex_(FlexDirection::Row, 12)
			.AlignItems(FlexAlign::Center)
			.Children({
				Rect_().Size(44, 44).Corner(12).Background("#FF4F6BED"),
				Flex_(FlexDirection::Column, 2).Children({
					Text_(L"FlexLayout 演示")
						.TextStyle(gui::fluent::TextStyle::Subtitle)
						.Foreground("#FF1B2333"),
					Caption(L"grow / basis / gap / wrap / align-self"),
				}),
			});

		auto actions = Flex_(FlexDirection::Row, 8)
			.AlignItems(FlexAlign::Center)
			.Children({
				Button_(L"切换侧栏").FontSize(15).Accent().OnClick(std::move(toggleSidebar)),
				Button_(L"导入").FontSize(14).Foreground("#000000").Background("#FFFFFF"),
				Button_(L"导出").FontSize(14).Foreground("#000000").Background("#FFFFFF"),
			});

		return Flex_(FlexDirection::Row, 12)
			.AlignItems(FlexAlign::Center)
			.JustifyContent(FlexJustify::SpaceBetween)
			.Height(64)
			.Children({
				FlexItem(brand),
				FlexItem(actions),
			});
	}

	//====================================================================
	// 侧栏：Column 方向，底部用 grow 占位把版本号压到最下方
	//====================================================================
	CardNode MakeSidebar()
	{
		auto sidebar = Card(FlexDirection::Column, 10)
			.Background("#D9FFFFFF")
			.BackdropBlur(24.0f);

		sidebar.Child(Caption(L"导航"));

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
			sidebar.Child(button);
		}

		// 弹性占位：grow = 1，吃掉侧栏剩余高度
		sidebar.Child(FlexItem(Rect_().Background("#00000000")).Grow(1));

		sidebar.Child(Caption(L"v0.1 · Yoga"));

		return sidebar;
	}

	//====================================================================
	// 指标行：三张卡片 grow 都是 1 → 永远等宽
	//====================================================================
	FlexNode MakeStats()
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

		auto row = Flex_(FlexDirection::Row, 14).Height(112);

		for (const Stat& stat : stats)
		{
			auto card = Card(FlexDirection::Column, 6)
				.JustifyContent(FlexJustify::Center)
				.Children({
					Caption(stat.label),
					Text_(stat.value).FontSize(26).Foreground(stat.color),
				});

			row.Child(FlexItem(card).Grow(1));
		}

		return row;
	}

	//====================================================================
	// 柱状图卡片：柱子高度固定，容器 AlignItems = End 让它们贴底
	//====================================================================
	CardNode MakeChart()
	{
		auto bars = Flex_(FlexDirection::Row, 14)
			.AlignItems(FlexAlign::End)
			.JustifyContent(FlexJustify::SpaceBetween);

		const float heights[] = { 45.0f, 78.0f, 62.0f, 104.0f, 70.0f, 122.0f, 96.0f };
		for (int i = 0; i < 7; ++i)
		{
			bars.Child(
				Rect_()
					.Width(24)
					.Height(heights[i])
					.Corner(6)
					.Background(i == 5 ? "#FF4F6BED" : "#FFB6C4F8"));
		}

		return Card(FlexDirection::Column, 10).Children({
			Text_(L"每周活跃度").FontSize(14).Foreground("#FF1B2333"),
			FlexItem(bars).Grow(1), // 占满标题以下的全部高度
		});
	}

	//====================================================================
	// 标签云：Wrap 换行 + AlignContent 控制行的分布
	//====================================================================
	CardNode MakeTagCard()
	{
		auto tags = Flex_(FlexDirection::Row, 8)
			.Wrap(FlexWrap::Wrap)
			.AlignContent(FlexAlign::Start)
			.AlignItems(FlexAlign::Center);

		const wchar_t* names[] = {
			L"C++23", L"WinUI", L"Composition", L"Yoga", L"Direct2D",
			L"布局", L"Flex", L"动画", L"DWrite", L"性能",
		};
		for (const wchar_t* name : names)
		{
			tags.Child(
				Button_(name)
					.Style(TagStyle())
					.Foreground("#FF3B4FD8")
					.Height(32)
					.FontSize(12)
					.Corner(16));
		}

		return Card(FlexDirection::Column, 10).Children({
			Text_(L"热门标签").FontSize(14).Foreground("#FFFFFF"),
			FlexItem(tags).Grow(1),
		});
	}

	//====================================================================
	// 任务进度：进度条内部用 basis 固定填充段，grow 吃掉剩余部分
	//====================================================================
	CardNode MakeTaskCard()
	{
		auto card = Card(FlexDirection::Column, 12);
		card.Child(Text_(L"任务进度").FontSize(14).Foreground("#FF1B2333"));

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
			auto track = Flex_(FlexDirection::Row, 0)
				.Height(8)
				.Corner(4)
				.Background("#FFE8ECF4")
				.ClipToBounds(true)
				.Children({
					// 填充段：固定像素宽度
					FlexItem(Rect_().Height(8).Corner(4).Background(task.color))
						.Basis(task.percent * 160.0f),
					// 剩余部分：grow 吃掉
					FlexItem(Rect_().Background("#00000000")).Grow(1),
				});

			auto row = Flex_(FlexDirection::Row, 12)
				.AlignItems(FlexAlign::Center)
				.Height(20)
				.Children({
					Caption(task.name),
					Text_(std::to_wstring(static_cast<int>(task.percent * 100)) + L"%")
						.FontSize(12)
						.Foreground("#FF6B7280"),
					FlexItem(track).Grow(1), // 轨道填满名字与百分比之间的空隙
				});

			card.Child(row);
		}

		return card;
	}

	//====================================================================
	// align-self 演示：容器 AlignItems = Center，三个色块各自覆写
	//====================================================================
	CardNode MakeAlignSelfStrip()
	{
		return Card(FlexDirection::Row, 16)
			.AlignItems(FlexAlign::Center)
			.JustifyContent(FlexJustify::SpaceEvenly)
			.Height(90)
			.Children({
				Caption(L"align-self 演示"),
				FlexItem(Rect_().Size(64, 20).Corner(6).Background("#FF9FB3F7"))
					.AlignSelf(FlexAlign::Start),
				// 不写 AlignSelf，保持 Auto → 沿用容器 AlignItems（Center）
				FlexItem(Rect_().Size(64, 40).Corner(6).Background("#FF4F6BED")),
				FlexItem(Rect_().Size(64, 56).Corner(6).Background("#FF243B8F"))
					.AlignSelf(FlexAlign::End),
			});
	}

	//====================================================================
	// 底栏
	//====================================================================
	FlexNode MakeFooter()
	{
		return Flex_(FlexDirection::Row, 12)
			.JustifyContent(FlexJustify::SpaceBetween)
			.AlignItems(FlexAlign::Center)
			.Height(24)
			.Children({
				Caption(L"提示：拖动窗口边缘，观察 grow / basis 如何重新分配空间"),
				Caption(L"FlexLayout + Yoga"),
			});
	}

	//====================================================================
	// 组装整页
	//====================================================================
	void BuildUi(gui::Panel& host)
	{
		auto sidebar = MakeSidebar();
		auto sidebarControl = static_cast<std::shared_ptr<gui::Control>>(sidebar.self);

		auto header = MakeHeader([sidebarControl]
		{
			sidebarControl->Visibility(
				sidebarControl->Visibility() == gui::Visibility::Visible
					? gui::Visibility::Collapsed
					: gui::Visibility::Visible);
		});

		// ---- 主体：左固定侧栏 + 右自适应内容区 ----
		auto body = Flex_(FlexDirection::Row, 14);
		body.Child(FlexItem(sidebar).Basis(220).Shrink(0)); // 固定 220，不参与伸缩

		auto main = Flex_(FlexDirection::Column, 14);
		body.Child(FlexItem(main).Grow(1));

		main.Child(MakeStats());

		// ---- 中间行：图表 grow 2，右列 grow 1 ----
		auto mid = Flex_(FlexDirection::Row, 14);
		mid.Child(FlexItem(MakeChart()).Grow(2));

		auto right = Flex_(FlexDirection::Column, 14);
		right.Child(FlexItem(MakeTagCard()).Grow(1).Basis(1));  // 两张卡片各占右列一半高度
		right.Child(FlexItem(MakeTaskCard()).Grow(1).Basis(1));

		mid.Child(FlexItem(right).Grow(1));

		main.Child(FlexItem(mid).Grow(1));
		main.Child(MakeAlignSelfStrip());

		auto root = Flex_(FlexDirection::Column, 14)
			.Grow(1).Basis(0)
			.Padding(18)
			.Background("#99EEF2F7");

		root.Child(header);
		root.Child(FlexItem(body).Grow(1)); // 主体吃掉窗口剩余高度
		root.Child(MakeFooter());
		host.AddChild(root);
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App& app = gui::App::Get();

	gui::Window wnd(L"FlexLayout DSL 演示 —— 拖动窗口观察弹性布局");
	wnd.SetMinSize(900, 600);
	wnd.SetSize(1240, 820);
	wnd.SetCenter();
	//wnd.Acrylic(true);   // 根面板是半透明的，能看到窗口背后的亚克力模糊

	BuildUi(*wnd.RootPanel());

	wnd.Show(nCmdShow);
	return app.Run();
}
