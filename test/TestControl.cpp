//====================================================================
//  玻璃化控件演示
//
//  展示 Control::BackdropBlur 在不同 tint 透明度下的观感：
//    * 模糊来自系统 HostBackdropBrush，只模糊窗口背后的桌面，
//      不会模糊应用自身的内容（应用内高斯模糊需要 Win2D）。
//    * 因此桌面颜色越丰富，玻璃感越明显；桌面很暗时低透明度卡片会发灰。
//
//  三张卡片分别使用 40% / 70% / 92% 白色 tint，便于对比。
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <string>

namespace
{
	using namespace gui::ui;

	TextBlockNode Caption(std::wstring text, float size = 12.0f)
	{
		return Text_(std::move(text)).FontSize(size).Foreground("#FF6B7280");
	}

	/// 一张玻璃卡片：半透明底色 + HostBackdrop 模糊 + 投影
	FlexNode GlassCard(const wchar_t *title, const char *tint, const wchar_t *note, bool lightText = false)
	{
		const char *titleColor = lightText ? "#FFF9FAFB" : "#FF1B2333";
		const char *noteColor = lightText ? "#FFD1D5DB" : "#FF6B7280";

		return Flex_(FlexDirection::Column, 10)
			.Padding(18)
			.Background(tint)
			.Corner(16)
			.Border(1, "#40FFFFFF")
			.BackdropBlur(24.0f)
			.Shadow(18.0f, 0.16f, 6.0f)
			.Children({
				Text_(title)
					.TextStyle(gui::fluent::TextStyle::Subtitle)
					.Foreground(titleColor),
				Text_(note).FontSize(12.0f).Foreground(noteColor),
				Flex_(FlexDirection::Row, 8).Children({
					Button_(L"主要操作").Accent().HoverScale(1.04f),
					Button_(L"次要操作").HoverScale(1.04f),
				}),
				Flex_(FlexDirection::Row, 8).Children({
					Rect_().Size(44, 16).Corner(8).Background("#FF4F6BED"),
					Rect_().Size(28, 16).Corner(8).Background("#FF34D399"),
					Rect_().Size(36, 16).Corner(8).Background("#FFF59E0B"),
				}),
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"玻璃化控件演示 —— HostBackdrop 毛玻璃");
	wnd.SetMinSize(920, 560);
	wnd.SetSize(1180, 720);
	wnd.SetCenter();
	wnd.Acrylic(true);

	auto header = Flex_(FlexDirection::Column, 4).Children({
		Text_(L"玻璃化控件")
			.TextStyle(gui::fluent::TextStyle::Subtitle)
			.FontSize(22)
			.Foreground("#FF1B2333"),
		Caption(L"HostBackdropBrush 提供模糊：只模糊窗口背后的桌面，不模糊应用内内容"),
	});

	// 三档 tint 对比
	auto cards = Flex_(FlexDirection::Row, 16);
	cards.Child(FlexItem(GlassCard(L"Tint 40%", "#66FFFFFF", L"背景纹理最明显，受桌面影响最大", true)).Grow(1));
	cards.Child(FlexItem(GlassCard(L"Tint 70%", "#B3FFFFFF", L"玻璃感与可读性比较均衡", true)).Grow(1));
	cards.Child(FlexItem(GlassCard(L"Tint 92%", "#EBFFFFFF", L"接近普通卡片，只保留轻微通透")).Grow(1));

	// 玻璃工具栏：胶囊圆角 + 模糊
	auto toolbar = Flex_(FlexDirection::Row, 10)
		.AlignItems(FlexAlign::Center)
		.Padding(10)
		.Background("#B3FFFFFF")
		.Corner(999.0f)
		.Border(1, "#40FFFFFF")
		.BackdropBlur(20.0f)
		.Shadow(14.0f, 0.12f, 4.0f)
		.Children({
			Text_(L"玻璃工具栏").Foreground("#FF1B2333"),
			Button_(L"新建").Accent().HoverScale(1.04f),
			Button_(L"刷新").HoverScale(1.04f),
			Button_(L"更多").HoverScale(1.04f),
		});

	auto root = Flex_(FlexDirection::Column, 16)
		.Padding(24)
		.Background("#CCF3F5F9")
		.Children({
			header,
			FlexItem(cards).Grow(1),
			toolbar,
			Caption(L"提示：桌面内容不同，玻璃观感会变化；桌面很暗时，低透明度卡片会明显发灰。"),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
