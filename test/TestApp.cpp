// Demo：App 管消息循环，Window 只管窗口本身。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Util/Util.h>
#include <winrt/base.h>
#include <gui/Util/Colors.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Layout/StackLayout.h>
#include <gui/Controls/Button.h>
#include <gui/Dsl.h>
#include <iostream>
#include <winrt/Windows.Foundation.h>
#include <chrono>

// 自定义 streambuf，转发到 OutputDebugStringW
class DebugOutBuf : public std::wstreambuf
{
protected:
	// 溢出时调用
	int_type overflow(int_type c) override
	{
		if (c != WEOF)
		{
			wchar_t ch = static_cast<wchar_t>(c);
			buf += ch;
			// 遇到换行就输出，也可以改成满缓冲区输出
			if (ch == L'\n')
			{
				flush();
			}
		}
		return c;
	}

	// 同步刷新
	int sync() override
	{
		flush();
		return 0;
	}

private:
	std::wstring buf;
	void flush()
	{
		if (!buf.empty())
		{
			OutputDebugStringW(buf.c_str());
			buf.clear();
		}
	}
};

// 全局实例
static DebugOutBuf g_debug_buf;

// 接管 wcout
void hook_wcout_to_debug()
{
	std::wcout.rdbuf(&g_debug_buf);
}

// 恢复原始 wcout（可选）
std::wstreambuf* g_original_wcout_buf = nullptr;
void restore_wcout()
{
	if (g_original_wcout_buf)
	{
		std::wcout.rdbuf(g_original_wcout_buf);
	}
}

int WINAPI wWinMain(HINSTANCE hInstance,
	HINSTANCE hPrevInstance,
	PWSTR lpCmdLine,
	int nCmdShow)
{
	// 先保存原始缓冲区，方便恢复
	g_original_wcout_buf = std::wcout.rdbuf();
	hook_wcout_to_debug();

	gui::App::Init();
	gui::App& app = gui::App::Get();
	app.AddFonts({ L"IDR_ICON_FONT" });
	//todo:
	//gui::D2D::Get().AddFonts({ L"IDR_ICON_FONT" });

	// 注册成功后，即可用 ttf 内部字体名创建 HFONT / DirectWrite 字体，
	// 例如 CreateFontW(..., L"<字体内部名称>", ...) 绘制图标字形。

	gui::Window wnd(L"my_gui WTL Demo - Close to exit");
	//wnd.SetSize(600, 600);
	wnd.SetCenter();
	wnd.Show(nCmdShow);

	/*wnd.RootPanel()->BorderThickness(gui::Thickness{ 2.0 });
	wnd.RootPanel()->BorderColor(gui::Colors::FromRgb(0x46, 0x46, 0xFF));
	wnd.RootPanel()->Background(gui::Colors::FromArgb(0xFF, 0x46, 0xFF, 0x26));*/

	/*auto button = std::make_shared<gui::Control>();
	button->PreferredWidth(60);
	button->PreferredHeight(60);
	button->HorizontalAlignment(gui::HorizontalAlignment::Center);
	button->VerticalAlignment(gui::VerticalAlignment::Center);

	button->BorderThickness(gui::Thickness{ 2.0 });
	button->BorderColor(gui::Colors::FromRgb(0x75, 0x19, 0xF5));
	button->Background(gui::Colors::FromRgb(0xFF, 0x46, 0x46));*/

	/*auto button = std::make_shared<gui::TextBlock>();
	button->HorizontalAlignment(gui::HorizontalAlignment::Center);
	button->VerticalAlignment(gui::VerticalAlignment::Center);
	button->Text(L"hello world");
	button->FontSize(20);
	button->Foreground(gui::Colors::FromHex(L"#D00AFF"));*/


	//wnd.RootPanel()->AddChild(button);

#if 0
	auto stackPanel = std::make_shared<gui::Panel>();
	auto stacklayout = std::make_shared<gui::StackLayout>();
	stacklayout->Spacing(10.0f);
	stackPanel->Layout(stacklayout);
	stackPanel->HorizontalAlignment(gui::HorizontalAlignment::Center);
	stackPanel->VerticalAlignment(gui::VerticalAlignment::Center);
	stackPanel->Padding(gui::Thickness{ 10 });
	stackPanel->Background(gui::Colors::FromArgb(0x77, 0x56, 0x55, 0x96));

	stackPanel->BorderThickness(gui::Thickness{ 2.0 });
	stackPanel->BorderColor(gui::Colors::FromRgb(0x96, 0x49, 0xF2));

	{
		auto button = std::make_shared<gui::Control>();
		button->PreferredWidth(60);
		button->PreferredHeight(60);
		button->HorizontalAlignment(gui::HorizontalAlignment::Center);
		button->VerticalAlignment(gui::VerticalAlignment::Center);

		button->Background(gui::Colors::FromRgb(0xFF, 0x86, 0x75));

		stackPanel->AddChild(button);
	}

	{
		auto button = std::make_shared<gui::Control>();
		button->PreferredWidth(60);
		button->PreferredHeight(60);
		button->HorizontalAlignment(gui::HorizontalAlignment::Center);
		button->VerticalAlignment(gui::VerticalAlignment::Center);

		button->Background(gui::Colors::FromRgb(0x18, 0xFF, 0x72));

		stackPanel->AddChild(button);
	}

	{
		auto button = std::make_shared<gui::Button>();
		button->PreferredWidth(60);
		button->PreferredHeight(60);
		button->HorizontalAlignment(gui::HorizontalAlignment::Center);
		button->VerticalAlignment(gui::VerticalAlignment::Center);

		button->Background(gui::Colors::FromRgb(0xFF, 0x46, 0xFF));
		button->Foreground(gui::Colors::FromRgb(0x12, 0x57, 0xFF));
		button->Text(L"button1");

		stackPanel->AddChild(button);
	}

	{
		auto button = std::make_shared<gui::Control>();
		button->PreferredWidth(60);
		button->PreferredHeight(60);
		button->HorizontalAlignment(gui::HorizontalAlignment::Center);
		button->VerticalAlignment(gui::VerticalAlignment::Center);

		button->Background(gui::Colors::FromRgb(0xFF, 0x46, 0xFF));

		stackPanel->AddChild(button);
	}

	wnd.RootPanel()->AddChild(stackPanel);

#endif
	using namespace gui::ui;
	using namespace winrt;
	using namespace winrt::Windows::Foundation;
	using namespace std::chrono_literals;

	//wnd.RootPanel()->AddChild(Rect_());

	wnd.Acrylic(false);

	wnd.RootPanel()->AddChild(
		Panel_(Stack_(gui::Orientation::Vertical, 10))
		.Center()
		.Padding(10)
		.Background("#77565596")
		.Border(2, "#9649F2")
		.Children({
			Rect_().Size(60, 60).Center().Background("#FF8675"),
			Rect_().Size(60, 60).Center().Background("#18FF72"),
			Button_(L"button1")
				.OnClick([] -> IAsyncAction {
					std::wcout << L"button1 clicked\n";
					co_await 2s; // 内置字面量，等待2秒
					std::wcout << L"111111111111111\n";
					}),
			Rect_().Size(60, 60).Center().Background("#FF46FF"),
			Text_(L"ABC毕泽浩").FontSize(18).Center().Foreground("#FF1470").Background("#91C3FF"),
			Clock_()
				.Size(180, 180)
				.Center()
				.DialColor("#FFFFFF")      // 也支持 L"#fff" / Color
				.TickColor("#444444")
				.HandColor("#222222")
				.SecondHandColor("#E53935")
				.ShowSecondHand(true)
				.RefreshInterval(100),     // 毫秒
			TextBox_(L"初始文本")
				.Placeholder(L"请输入…")
				.Size(240, 96)
				.Padding(2)
				.Background("#FFFFFFFF")
				.Border(1, "#33000000")
				.Corner(4)
				.PlaceholderColor("#99000000")
				.With([](gui::TextBox& tb) { tb.Focus(); }),
			CheckBox_(L"记住我")
				.IsChecked(true)
				.OnCheckedChanged([](bool v) {
					std::wcout << L"checkBox: " << (v ? L"on" : L"off") << L"\n";
					}),
			RadioButton_(L"选项 A").GroupName(L"demo").IsChecked(true),
			RadioButton_(L"选项 B").GroupName(L"demo")
				.OnCheckedChanged([](bool v) {
					std::wcout << L"radio B: " << (v ? L"on" : L"off") << L"\n";
					}),
			CheckBox_(L"禁用复选框").IsChecked(true).Enabled(false),
			RadioButton_(L"禁用单选框").GroupName(L"demo2").Enabled(false)

			})
	);




	int exitCode = app.Run();

	restore_wcout();

	return exitCode;
}
