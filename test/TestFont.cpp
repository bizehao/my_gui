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
#include <gui/Rendering/D2D.h>

#include <windows.ui.composition.interop.h>
#include <winrt/windows.ui.composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>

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
	wnd.SetSize(600, 600);
	wnd.SetCenter();
	//wnd.Acrylic(true);
	wnd.Show(nCmdShow);

	float dpiScale = 120 / 96.0;

	//way1
	auto root_visual = wnd.GetRootVisual();
	{
		auto visual = root_visual.Compositor().CreateSpriteVisual();
		root_visual.Children().InsertAtTop(visual);


		//visual.Scale({ dpiScale, dpiScale, 1.0f });

		//visual.Brush(root_visual.Compositor().CreateColorBrush(winrt::Windows::UI::Color{ 0xFF, 0xFF, 0x97, 0x86 }));

		auto d2d = gui::D2D::Get();
		auto format = d2d.GetTextFormat(L"");
		auto m_textLayout = gui::D2D::MakeTextLayout(L"初始文本字符数用鼠标拖动选中一段文字", format);
		m_textLayout->SetFontSize(20, { 0, INT_MAX });
		m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(gui::FontWeight::Normal), { 0, INT_MAX });


		DWRITE_TEXT_METRICS m;
		m_textLayout->GetMetrics(&m);
		
		auto width = static_cast<float>(std::ceil(m.width) * dpiScale);
		auto height = static_cast<float>(std::ceil(m.height) * dpiScale);

		visual.Size({ width, height });

		winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };

		m_surface = gui::D2D::Get().CreateDrawingSurface(visual.Compositor(), std::round(width), std::round(height));
		auto visualBrush = visual.Compositor().CreateSurfaceBrush(m_surface);
		visualBrush.Stretch(winrt::Windows::UI::Composition::CompositionStretch::None);
		visual.Brush(visualBrush);
		auto interop = m_surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>();
		POINT offset{};
		Microsoft::WRL::ComPtr<ID2D1DeviceContext> m_context;
		interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext),
			reinterpret_cast<void**>(m_context.GetAddressOf()), &offset);

		//m_context->SetDpi(96, 96);
		m_context->SetTransform(
			D2D1::Matrix3x2F::Scale(dpiScale, dpiScale) *
			D2D1::Matrix3x2F::Translation(static_cast<float>(offset.x), static_cast<float>(offset.y)));

		// surface 只画内容，背景由容器视觉负责
		m_context->Clear(0);


		Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
		gui::Color m_color{ gui::Colors::Black() };
		m_context->CreateSolidColorBrush(gui::Colors::ToD2DColor(m_color), brush.GetAddressOf());
		//// metric = surface 尺寸，从 (0,0) 起画即可
		m_context->DrawTextLayout({ 0.f, 0.f }, m_textLayout.Get(), brush.Get());

		m_color = gui::Color{ gui::Colors::Red() };
		m_context->CreateSolidColorBrush(gui::Colors::ToD2DColor(m_color), brush.GetAddressOf());

		// 定义矩形区域 (left, top, right, bottom)
		D2D1_RECT_F rect = D2D1::RectF(10.0f, 10.0f, 110.0f, 110.0f);
		// 绘制轮廓，最后一个参数 1.0f 是线宽（可选）
		m_context->DrawRectangle(rect, brush.Get(), 1.0f);
		interop->EndDraw();
	}

	//way2
	{
		auto visual = root_visual.Compositor().CreateSpriteVisual();
		root_visual.Children().InsertAtTop(visual);
		//visual.RelativeSizeAdjustment({ 1.0,1.0 });
		//visual.Brush(root_visual.Compositor().CreateColorBrush(winrt::Windows::UI::Color{ 0xFF, 0xFF, 0x97, 0x86 }));

		visual.Offset({ 0.0f, 200.0f, 0.0f });


		auto d2d = gui::D2D::Get();
		auto format = d2d.GetTextFormat(L"");
		auto m_textLayout = gui::D2D::MakeTextLayout(L"初始文本字符数用鼠标拖动选中一段文字", format);
		m_textLayout->SetFontSize(16 * dpiScale, { 0, INT_MAX });
		m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(gui::FontWeight::Normal), { 0, INT_MAX });

		DWRITE_TEXT_METRICS m;
		m_textLayout->GetMetrics(&m);

		auto width = static_cast<float>(std::ceil(m.width));
		auto height = static_cast<float>(std::ceil(m.height));
		visual.Size({ width, height });

		winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
		gui::D2D::SurfaceDrawScope draw(m_surface, visual, width, height, 120 / 96.0);

		Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
		gui::Color m_color{ gui::Colors::Black() };
		draw->CreateSolidColorBrush(gui::Colors::ToD2DColor(m_color), brush.GetAddressOf());
		//// metric = surface 尺寸，从 (0,0) 起画即可
		draw->DrawTextLayout({ 0.f, 0.f }, m_textLayout.Get(), brush.Get());

		m_color = gui::Color{ gui::Colors::Red() };
		draw->CreateSolidColorBrush(gui::Colors::ToD2DColor(m_color), brush.GetAddressOf());

		// 定义矩形区域 (left, top, right, bottom)
		D2D1_RECT_F rect = D2D1::RectF(10.0f, 10.0f, 110.0f, 110.0f);
		// 绘制轮廓，最后一个参数 1.0f 是线宽（可选）
		draw->DrawRectangle(rect, brush.Get(), 1.0f);
	}


#if 0
	wnd.RootPanel()->AddChild(
		Panel_(Stack_(gui::Orientation::Vertical, 10))
		.Padding(10)
		.Center()
		.Border(2, "#9649F2")
		.Children({
			//CheckBox_(L"记住我")
			//	.IsChecked(true)
			//	.OnCheckedChanged([](bool v) {
			//		std::wcout << L"checkBox: " << (v ? L"on" : L"off") << L"\n";
			//		}),
			//RadioButton_(L"选项 A").GroupName(L"demo").IsChecked(true),
			//RadioButton_(L"选项 B").GroupName(L"demo")
			//	.OnCheckedChanged([](bool v) {
			//		std::wcout << L"radio B: " << (v ? L"on" : L"off") << L"\n";
			//		}),
			//CheckBox_(L"禁用复选框").IsChecked(true).Enabled(false),
			//RadioButton_(L"禁用单选框").GroupName(L"demo2").Enabled(false),
			//Button_(L"button1")
			//	.OnClick([] -> IAsyncAction {
			//		std::wcout << L"button1 clicked\n";
			//		co_await 2s; // 内置字面量，等待2秒
			//		std::wcout << L"111111111111111\n";
			//		}),
			//Rect_().Size(60, 60).Center().Background("#FF46FF"),
			Text_(L"初始文本字符数用鼠标拖动选中一段文字").Foreground("#FF000000").FontSize(13).Center().BorderColor("#E53935").BorderThickness(2),
			//Clock_()
			//	.Size(180, 180)
			//	.Center()
			//	.DialColor("#FFFFFF")      // 也支持 L"#fff" / Color
			//	.TickColor("#444444")
			//	.HandColor("#222222")
			//	.SecondHandColor("#E53935")
			//	.ShowSecondHand(true)
			//	.RefreshInterval(100),     // 毫秒
			TextBox_(L"字符数初始文本")
				.Placeholder(L"字符数请输入…")
				.Size(240, 96)
				.FontSize(13)
				.Foreground("#FF000000")
				.Background("#FFFFFFFF")
				.Border(1, "#33000000")
				.Corner(4)
				.PlaceholderColor("#99000000")
				.With([](gui::TextBox& tb) { tb.Focus(); })
			})
	);

#endif


	int exitCode = app.Run();

	restore_wcout();

	return exitCode;
}
