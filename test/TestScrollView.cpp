//====================================================================
//  ScrollView 演示：长列表内容 + 视口裁剪 + 滚动条 / 滚轮 / 拖拽
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <format>

namespace
{
	using namespace gui::ui;

	gui::ui::FlexNode MakeSection(int index)
	{
		return Flex_(gui::FlexDirection::Column, 6)
			.Padding(gui::Thickness{ 16, 12, 16, 12 })
			.Background("#FFFFFFFF")
			.Corner(10)
			.Border(1, "#FFE5E7EB")
			.Children({
				Text_(std::format(L"第 {} 节 · 滚动内容", index + 1)).FontSize(15).Foreground("#FF111827"),
				Text_(std::format(L"这是第 {} 段说明文字，用来撑出可滚动的纵向内容。", index + 1))
					.FontSize(12).Foreground("#FF6B7280"),
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"ScrollView 演示");
	wnd.SetMinSize(640, 480);
	wnd.SetSize(860, 660);
	wnd.SetCenter();

	auto info = Text_(L"offset = 0 px").FontSize(12).Foreground("#FF6B7280");

	// 内容：30 张卡片，总高度远超视口
	auto content = Flex_(gui::FlexDirection::Column, 10);
	content.Padding(20);
	content.self->Name(L"content");
	for (int i = 0; i < 30; ++i)
	{
		content.Child(FlexItem(MakeSection(i)));
	}

	auto scrollNode = ScrollView_()
		.VerticalScrollMode(gui::ScrollMode::Enabled)
		.VerticalScrollBarVisibility(gui::ScrollBarVisibility::Auto)
		.Content(content)
		.OnViewChanged([info](double, double verticalOffset)
		{
			info.self->Text(std::format(L"offset = {:.0f} px", verticalOffset));
		});
	scrollNode.self->Name(L"scroll");

	auto headerRow = Flex_(gui::FlexDirection::Row, 12)
		.AlignItems(gui::FlexAlign::Center)
		.Children({
			Text_(L"ScrollView").FontSize(22).Foreground("#FF111827"),
			info,
		});
	headerRow.self->Name(L"header");

	auto footer = Text_(L"滚轮滚动 / 拖动右侧滚动条 / 点击轨道翻页").FontSize(12).Foreground("#FF9CA3AF");
	footer.self->Name(L"footer");

	auto root = Flex_(gui::FlexDirection::Column, 12)
		.Padding(20)
		.Background("#FFF3F5F9")
		.Children({
			headerRow,
			FlexItem(scrollNode).Grow(1),
			//footer,
		});
	root.self->Name(L"root");

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
