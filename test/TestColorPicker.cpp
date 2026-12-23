//====================================================================
//  ColorPicker 演示：完整取色器 / 关闭 Alpha / 禁用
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

	ControlNode Swatch()
	{
		return Rect_().Size(112, 72).Corner(8).Border(1, "#FFD1D5DB");
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"ColorPicker 演示");
	wnd.SetMinSize(640, 520);
	wnd.SetSize(780, 600);
	wnd.SetCenter();

	// 预览色块与十六进制文本跟随取色器变化
	auto swatch = Swatch();
	swatch.Background("#FF3B82F6");
	auto hex = Text_(gui::Colors::ToHex(gui::Colors::FromHex(L"#FF3B82F6")))
		.FontSize(12)
		.Foreground("#FF374151");

	auto full = ColorPicker_()
		.Color("#FF3B82F6")
		.OnColorChanged([swatch, hex](gui::Color c) mutable
		{
			swatch.Background(c);
			hex.self->Text(gui::Colors::ToHex(c));
		});

	auto noAlpha = ColorPicker_()
		.Color("#FF10B981")
		.IsAlphaEnabled(false);

	auto disabled = ColorPicker_()
		.Color("#FF6366F1")
		.Enabled(false);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"ColorPicker").FontSize(22).Foreground("#FF111827"),
			Text_(L"色域内拖动修改饱和度 / 明度，右侧滑条分别调整色相与透明度")
				.FontSize(12).Foreground("#FF6B7280"),

			Card().Children({
				Text_(L"完整取色器（含 Alpha）").FontSize(14).Foreground("#FF111827"),
				Flex_(gui::FlexDirection::Row, 16)
					.AlignItems(gui::FlexAlign::Center)
					.Children({
						full,
						Flex_(gui::FlexDirection::Column, 8)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								swatch,
								hex,
							}),
					}),
			}),

			Card().Children({
				Text_(L"关闭 Alpha / 禁用").FontSize(14).Foreground("#FF111827"),
				Flex_(gui::FlexDirection::Row, 16)
					.AlignItems(gui::FlexAlign::Start)
					.Children({
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Text_(L"IsAlphaEnabled(false)").FontSize(12).Foreground("#FF6B7280"),
								noAlpha,
							}),
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Text_(L"IsEnabled(false)").FontSize(12).Foreground("#FF6B7280"),
								disabled,
							}),
					}),
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
