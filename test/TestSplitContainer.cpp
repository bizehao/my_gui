//====================================================================
//  SplitContainer 演示：左右 / 上下两栏，拖动中间分隔条调整比例
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

using namespace gui::ui;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"my_gui SplitContainer 演示");
	wnd.SetSize(960, 640);
	wnd.SetCenter();

	auto leftPane = Flex_(gui::FlexDirection::Column, 8)
		.Background("#FFFFFFFF")
		.Padding(16)
		.Children({
			Text_(L"第一栏").FontSize(16).Foreground("#FF111827"),
			Text_(L"拖动中间的分隔条调整两栏宽度").FontSize(12).Foreground("#FF6B7280"),
		});

	auto rightPane = Flex_(gui::FlexDirection::Column, 8)
		.Background("#FFE8F0FF")
		.Padding(16)
		.Children({
			Text_(L"第二栏").FontSize(16).Foreground("#FF111827"),
			Text_(L"剩余空间自动填满").FontSize(12).Foreground("#FF6B7280"),
		});

	auto split = SplitContainer_()
		.Direction(gui::Orientation::Horizontal)
		.SplitOffset(260)
		.SplitterWidth(4)
		.MinPane1Length(120)
		.MinPane2Length(160)
		.Pane1(leftPane)
		.Pane2(rightPane);

	auto toggle = Button_(L"切换方向").OnClick([split] {
		const gui::Orientation next =
			split.self->Orientation() == gui::Orientation::Horizontal
			? gui::Orientation::Vertical
			: gui::Orientation::Horizontal;
		split.self->Orientation(next);
	});

	auto root = Flex_(gui::FlexDirection::Column, 12)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Flex_(gui::FlexDirection::Row, 12)
				.AlignItems(gui::FlexAlign::Center)
				.Children({
					Text_(L"SplitContainer").FontSize(22).Foreground("#FF111827"),
					toggle,
				}),
			FlexItem(split).Grow(1),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
