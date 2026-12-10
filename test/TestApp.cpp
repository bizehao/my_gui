// Demo：App 管消息循环，Window 只管窗口本身。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Util/Util.h>
#include <winrt/base.h>
#include <gui/Util/Colors.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/Button.h>
#include <gui/Dsl.h>
#include <iostream>
#include <winrt/Windows.Foundation.h>
#include <chrono>
#include <gui/Rendering/D2D.h>
#include <gui/Util/Util.h>

#include <windows.ui.composition.interop.h>
#include <winrt/windows.ui.composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.Diagnostics.h>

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

using namespace gui::ui;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace std::chrono_literals;

//struct A {};
//struct B{};

int WINAPI wWinMain(HINSTANCE hInstance,
	HINSTANCE hPrevInstance,
	PWSTR lpCmdLine,
	int nCmdShow)
{

	/*auto bptr = std::make_shared<B>();
	std::any aa = bptr;
	auto p1 = std::any_cast<std::shared_ptr<A>>(aa);*/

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
	wnd.SetSize(600, 600);
	wnd.SetCenter();
	//wnd.Acrylic(true);
	wnd.Show(nCmdShow);

	auto stackPanel = std::make_shared<gui::Panel>();
	stackPanel->FlexDirection(gui::FlexDirection::Column);
	stackPanel->RowGap(0.0f);
	stackPanel->Width(200);
	stackPanel->Height(200);
	stackPanel->Margin(gui::Thickness{20,20,20,20});
	stackPanel->Padding(gui::Thickness{ 10 });

	stackPanel->BorderThickness(10);
	//stackPanel->AlignSelf(gui::FlexAlign::Center);
	auto style = stackPanel->Style();
	style.normal.BorderColor(gui::Colors::FromHex(L"#9649F2"));
	stackPanel->Style(style);

	//auto rect = Rect_().
	//	Name(L"TestRect").
	//	Corner(4).
	//	Border(4, "#FF23F2").
	//	Margin(gui::Thickness{ 10 }).
	//	Size(40, 40).//Center().
	//	Background("#20F90000");
	//stackPanel->AddChild(rect);

	//wnd.RootPanel()->AddChild(stackPanel);

#if 1
	std::vector<std::shared_ptr<gui::Control>> vec;

	auto addBtn = Button_()
		.Corner(6)
		.Border(2, "#FF23F2")
		.Center()
		.Text(L"添加按钮")
		.Background("#FF6012", PseudoClass::None)
		.Background("#2AFF0C", PseudoClass::PointerOver)
		.Background("#9222FF", PseudoClass::Pressed)
		.OnClick([stackPanel, &vec]() {
			auto rect = Rect_().
				Corner(4).
				Border(2, "#FF23F2").
				Size(40, 40).Center().
				Background("#20F90000");
			vec.push_back(rect);
			stackPanel->AddChild(rect);
			});
	auto deleteBtn = Button_()
		.Corner(6)
		.Border(2, "#FF23F2")
		.Center()
		.Text(L"删除按钮")
		.Background("#FF6012", PseudoClass::None)
		.Background("#2AFF0C", PseudoClass::PointerOver)
		.Background("#9222FF", PseudoClass::Pressed)
		.OnClick([stackPanel, &vec]() {
			if (!vec.empty())
			{
				stackPanel->RemoveChild(vec.front().get());
				vec.erase(vec.begin());
			}
			});
	stackPanel->AddChild(addBtn);
	stackPanel->AddChild(deleteBtn);

	auto scrollview = ScrollView_()
		.Center()
		.Size(400, 800)
		.Border(2, "#93FFF2")
		.Content(stackPanel);

	wnd.RootPanel()->AddChild(scrollview);
#endif 

	//wnd.RootPanel()->AddChild(
	//	Panel_(Stack_(gui::Orientation::Vertical, 10))
	//	.Padding(0)
	//	.Center()
	//	.Corner(0)
	//	.Border(10, "#9649F2")
	//	.Children({

	//		Rect_().Corner(10).Border(10, "#FF23F2").Size(200,200).Center().Background("#20F90000"),

	//		Button_(L"注册成功后")
	//		.Accent(true)
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.OnClick([&wnd] {
	//			using namespace winrt::Windows::UI::Composition::Diagnostics;
	//			auto rootVisual = wnd.GetRootVisual();
	//			auto cp = rootVisual.Compositor();
	//			CompositionDebugSettings settings = CompositionDebugSettings::TryGetSettings(cp);
	//			CompositionDebugHeatMaps heatMaps = settings.HeatMaps();
	//			heatMaps.ShowOverdraw(rootVisual, CompositionDebugOverdrawContentKinds::All);
	//			heatMaps.ShowRedraw(rootVisual);
	//			}),

	//		Button_(L"导出")
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.FontSize(14)
	//		.Foreground("#000000")
	//		.Background("#FFFFFF"),

	//		Button_(L"导入")
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.FontSize(14)
	//		.Foreground("#000000")
	//		.Background("#FFFFFF"),
	//		 
	//		 
	//		CheckBox_(L"记住我")
	//			.IsChecked(true)
	//			.OnCheckedChanged([](bool v) {
	//				std::wcout << L"checkBox: " << (v ? L"on" : L"off") << L"\n";
	//				}),
	//		RadioButton_(L"选项 A").GroupName(L"demo").IsChecked(true),
	//		RadioButton_(L"选项 B").GroupName(L"demo")
	//			.OnCheckedChanged([](bool v) {
	//				std::wcout << L"radio B: " << (v ? L"on" : L"off") << L"\n";
	//				}),
	//		CheckBox_(L"禁用复选框").IsChecked(true).Enabled(false),
	//		RadioButton_(L"禁用单选框").GroupName(L"demo2").Enabled(false),
	//		Rect_().Size(60, 60).Center().Background("#FF46FF"),
	//		Text_(L"初始文本字符数用鼠标拖动选中一段文字").Foreground("#FF000000").FontSize(14).Center().BorderColor("#E53935").BorderThickness(2),
	//		Clock_()
	//			.Size(180, 180)
	//			.Center()
	//			.DialColor("#FFFFFF")      // 也支持 L"#fff" / Color
	//			.TickColor("#444444")
	//			.HandColor("#222222")
	//			.SecondHandColor("#E53935")
	//			.ShowSecondHand(true)
	//			.RefreshInterval(100),     // 毫秒
	//		TextBox_(L"字符数初始文本")
	//			.Placeholder(L"字符数请输入…")
	//			.Size(240, 96)
	//			.FontSize(14)
	//			.Foreground("#FF000000")
	//			.Background("#FFFFFFFF")
	//			.Border(1, "#33000000")
	//			.Corner(4)
	//			.PlaceholderColor("#99000000")
	//			.With([](gui::TextBox& tb) { tb.Focus(); })
	//		})
	//);

	int exitCode = app.Run();

	restore_wcout();

	return exitCode;
}
