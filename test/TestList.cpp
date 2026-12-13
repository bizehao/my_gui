//====================================================================
//  VirtualListView 演示：10,000 行，只画可见行
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <format>

namespace
{
	using namespace gui::ui;

	constexpr int kRowCount = 10000;

	gui::ListItem MakeRow(int index)
	{
		static const gui::Color kPalette[] = {
			{ 0xFF, 0x60, 0xA5, 0xFA },
			{ 0xFF, 0x34, 0xD3, 0x99 },
			{ 0xFF, 0xF5, 0x9E, 0x0B },
			{ 0xFF, 0xA7, 0x8B, 0xFA },
			{ 0xFF, 0xFB, 0x71, 0x85 },
			{ 0xFF, 0x22, 0xD3, 0xEE },
		};

		gui::ListItem item;
		item.title = std::format(L"资源文件 {:05}.dat", index + 1);
		item.subtitle = std::format(
			L"项目 / 素材 / 2026 Q3  ·  {:.1f} KB  ·  2026-12-02",
			12.0 + static_cast<double>(index % 900) * 1.7);
		item.iconColor = kPalette[index % 6];
		return item;
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"VirtualListView 演示");
	wnd.SetMinSize(620, 460);
	wnd.SetSize(820, 640);
	wnd.SetCenter();

	auto info = Text_(L"未选择").FontSize(13).Foreground("#FF6B7280");

	auto list = VirtualList_()
		.RowHeight(52.0f)
		.Items(
			[] { return kRowCount; },
			[](int index) { return MakeRow(index); })
		.OnSelectionChanged([info](int index)
		{
			info.self->Text(index < 0
				? std::wstring(L"未选择")
				: std::format(L"已选择第 {} 行", index + 1));
		});

	auto card = Card_(gui::FlexDirection::Column, 0)
		.Background("#FFFFFFFF")
		.Corner(12)
		.Border(1, "#FFE5E7EB")
		.Shadow(16.0f, 0.10f, 5.0f)
		.Children({
			Flex_(gui::FlexDirection::Row, 12)
				.AlignItems(gui::FlexAlign::Center)
				.Padding(gui::LengthThickness{
					gui::LengthValue::Point(16), gui::LengthValue::Point(12),
					gui::LengthValue::Point(16), gui::LengthValue::Point(12) })
				.Children({
					Text_(L"文件").FontSize(14).Foreground("#FF111827"),
					info,
				}),
			FlexItem(list).Grow(1),
		});

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Flex_(gui::FlexDirection::Column, 2)
				.Children({
					Text_(L"VirtualListView").FontSize(22).Foreground("#FF111827"),
					Text_(L"10,000 行数据，只绘制视口内的行").FontSize(12).Foreground("#FF6B7280"),
				}),
			FlexItem(card).Grow(1),
			Text_(L"滚轮滚动 / 拖动右侧滚动条 / 点击行选择").FontSize(12).Foreground("#FF9CA3AF"),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
