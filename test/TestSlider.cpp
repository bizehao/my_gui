//====================================================================
//  Slider 演示：连续 / 步进 / 禁用
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <format>

namespace
{
	using namespace gui::ui;

	CardNode Card()
	{
		return Card_(gui::FlexDirection::Column, 8)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.08f, 4.0f);
	}

	FlexNode SliderRow(SliderNode slider, TextBlockNode valueText)
	{
		return Flex_(gui::FlexDirection::Row, 12)
			.AlignItems(gui::FlexAlign::Center)
			.Children({
				FlexItem(slider).Grow(1),
				valueText,
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"Slider 演示");
	wnd.SetMinSize(560, 420);
	wnd.SetSize(720, 470);
	wnd.SetCenter();

	// 连续取值
	auto continuousText = Text_(L"40").FontSize(14).Foreground("#FF111827");
	auto continuous = Slider_()
		.Minimum(0)
		.Maximum(100)
		.Value(40)
		.OnValueChanged([continuousText](double v)
		{
			continuousText.self->Text(std::format(L"{:.0f}", v));
		});

	// 步进 10
	auto stepText = Text_(L"30").FontSize(14).Foreground("#FF111827");
	auto stepped = Slider_()
		.Minimum(0)
		.Maximum(100)
		.Value(30)
		.StepFrequency(10)
		.OnValueChanged([stepText](double v)
		{
			stepText.self->Text(std::format(L"{:.0f}", v));
		});

	// 禁用
	auto disabledText = Text_(L"60").FontSize(14).Foreground("#FF9CA3AF");
	auto disabled = Slider_()
		.Minimum(0)
		.Maximum(100)
		.Value(60)
		.Enabled(false);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"Slider").FontSize(22).Foreground("#FF111827"),
			Text_(L"WinUI 风格的轨道、进度与滑块").FontSize(12).Foreground("#FF6B7280"),

			Card().Children({
				Text_(L"连续取值").FontSize(14).Foreground("#FF111827"),
				SliderRow(continuous, continuousText),
				Text_(L"按下轨道任意位置即可跳转并拖动").FontSize(12).Foreground("#FF6B7280"),
			}),

			Card().Children({
				Text_(L"步进 10").FontSize(14).Foreground("#FF111827"),
				SliderRow(stepped, stepText),
				Text_(L"StepFrequency = 10").FontSize(12).Foreground("#FF6B7280"),
			}),

			Card().Children({
				Text_(L"禁用").FontSize(14).Foreground("#FF111827"),
				SliderRow(disabled, disabledText),
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
