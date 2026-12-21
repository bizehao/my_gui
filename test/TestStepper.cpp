//====================================================================
//  Stepper 演示：整数 / 小数步进 / 自定义范围 / 禁用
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

	FlexNode StepperRow(StepperNode stepper, TextBlockNode valueText)
	{
		return Flex_(gui::FlexDirection::Row, 12)
			.AlignItems(gui::FlexAlign::Center)
			.Children({
				stepper,
				valueText,
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"Stepper 演示");
	wnd.SetMinSize(560, 420);
	wnd.SetSize(720, 470);
	wnd.SetCenter();

	// 整数步进
	auto basicText = Text_(L"3").FontSize(14).Foreground("#FF111827");
	auto basic = Stepper_()
		.Minimum(0)
		.Maximum(10)
		.Value(3)
		.OnValueChanged([basicText](double v)
		{
			basicText.self->Text(std::format(L"{:.0f}", v));
		});

	// 小数步进：步长同时决定显示的小数位数
	auto decimalText = Text_(L"1.5").FontSize(14).Foreground("#FF111827");
	auto decimal = Stepper_()
		.Minimum(0)
		.Maximum(10)
		.Step(0.5)
		.Value(1.5)
		.OnValueChanged([decimalText](double v)
		{
			decimalText.self->Text(std::format(L"{:.1f}", v));
		});

	// 自定义范围与步长
	auto rangeText = Text_(L"40").FontSize(14).Foreground("#FF111827");
	auto range = Stepper_()
		.Minimum(0)
		.Maximum(100)
		.Step(5)
		.Value(40)
		.OnValueChanged([rangeText](double v)
		{
			rangeText.self->Text(std::format(L"{:.0f}", v));
		});

	// 禁用
	auto disabledText = Text_(L"6").FontSize(14).Foreground("#FF9CA3AF");
	auto disabled = Stepper_()
		.Minimum(0)
		.Maximum(10)
		.Value(6)
		.Enabled(false);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"Stepper").FontSize(22).Foreground("#FF111827"),
			Text_(L"点击左右按钮按步长增减，超出范围自动钳制").FontSize(12).Foreground("#FF6B7280"),

			Card().Children({
				Text_(L"整数步进").FontSize(14).Foreground("#FF111827"),
				StepperRow(basic, basicText),
				Text_(L"Minimum = 0，Maximum = 10，Step = 1").FontSize(12).Foreground("#FF6B7280"),
			}),

			Card().Children({
				Text_(L"小数步进").FontSize(14).Foreground("#FF111827"),
				StepperRow(decimal, decimalText),
				Text_(L"Step = 0.5，数值显示一位小数").FontSize(12).Foreground("#FF6B7280"),
			}),

			Card().Children({
				Text_(L"自定义范围").FontSize(14).Foreground("#FF111827"),
				StepperRow(range, rangeText),
				Text_(L"Step = 5").FontSize(12).Foreground("#FF6B7280"),
			}),

			Card().Children({
				Text_(L"禁用").FontSize(14).Foreground("#FF111827"),
				StepperRow(disabled, disabledText),
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
