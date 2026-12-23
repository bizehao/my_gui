//====================================================================
//  TabView 演示
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

namespace
{
	using namespace gui::ui;

	CardNode Card()
	{
		return Card_(gui::FlexDirection::Column, 10)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.08f, 4.0f);
	}

	TextBlockNode Hint(std::wstring text)
	{
		return Text_(std::move(text)).FontSize(12).Foreground("#FF6B7280");
	}

	/// 一个简单的标签内容：几行文字
	std::shared_ptr<gui::Control> TextPage(std::wstring title, std::wstring body)
	{
		return Flex_(gui::FlexDirection::Column, 8)
			.Padding(16)
			.Children({
				Text_(std::move(title)).FontSize(16).Foreground("#FF111827"),
				Text_(std::move(body)).FontSize(13).Foreground("#FF4B5563"),
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"TabView 演示");
	wnd.SetMinSize(760, 620);
	wnd.SetSize(1000, 880);
	wnd.SetCenter();

	auto status = Text_(L"当前选中：1").FontSize(12).Foreground("#FF374151");

	//==================== 基本用法 ====================

	auto tabs = TabView_()
		.Tab(L"概述", TextPage(L"概述", L"TabView 负责标签条绘制与内容切换；只有当前标签的内容挂在控件树里。"))
		.Tab(L"布局", TextPage(L"布局", L"内容区从标签条下方开始，按普通流式子元素参与 Yoga 布局。"))
		.Tab(L"关于", TextPage(L"关于", L"标签条是 D2D 自绘的：悬停、按下、选中下划线与底部细线都在同一张绘制表面上。"))
		.OnSelectionChanged([status](int index) mutable
		{
			status.self->Text(index < 0 ? L"当前选中：无" : L"当前选中：" + std::to_wstring(index));
		})
		.SelectedIndex(1);

	//==================== 带交互内容的标签 ====================

	auto pickerPage = Flex_(gui::FlexDirection::Column, 12)
		.Padding(16)
		.Children({
			Text_(L"标签里可以放任意控件").FontSize(14).Foreground("#FF111827"),
			ColorPicker_().Width(220),
		});

	auto formPage = Flex_(gui::FlexDirection::Column, 12)
		.Padding(16)
		.Children({
			Text_(L"表单控件同样按需挂载").FontSize(14).Foreground("#FF111827"),
			DatePicker_().Date(2026, 12, 23),
			TimePicker_().Time(9, 30),
		});

	auto richTabs = TabView_()
		.Tab(L"取色", pickerPage)
		.Tab(L"日期时间", formPage)
		.HeaderHeight(44);

	//==================== 空标签 ====================

	auto emptyTabs = TabView_()
		.Tab(L"空内容", nullptr)
		.Tab(L"另一个空标签", nullptr);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"TabView").FontSize(22).Foreground("#FF111827"),
			Hint(L"点击标签切换内容；选中标签带强调色下划线，悬停有浅色反馈"),

			Flex_(gui::FlexDirection::Row, 16)
				.Grow(1).Basis(0)
				.AlignItems(gui::FlexAlign::Stretch)
				.Children({
					Card()
						.Grow(1).Basis(0)
						.Children({
							Text_(L"文字内容").FontSize(14).Foreground("#FF111827"),
							tabs,
							status,
						}),
					Card()
						.Grow(1).Basis(0)
						.Children({
							Text_(L"含交互控件的标签").FontSize(14).Foreground("#FF111827"),
							richTabs,
						}),
				}),

			Card().Children({
				Text_(L"空内容标签 / 默认尺寸").FontSize(14).Foreground("#FF111827"),
				Hint(L"内容为 nullptr 时只显示标签条；高度不足时由 MinHeight 撑开"),
				emptyTabs,
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
