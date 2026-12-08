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

#include <atlapp.h>
#include <atlctrls.h>

#include <functional>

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

// 原生 WTL 按钮的宿主窗口：按钮产生的 BN_CLICKED 发到它这里，
// 再转成回调。不改动 gui::Window 的消息映射。
class CClickButtonHost : public ATL::CWindowImpl<CClickButtonHost>
{
public:
	DECLARE_WND_CLASS(L"TestVisualClickButtonHost")

	BEGIN_MSG_MAP(CClickButtonHost)
		MESSAGE_HANDLER(WM_COMMAND, OnCommand)
	END_MSG_MAP()

	std::function<void()> OnClick;

private:
	static constexpr int kButtonId = 1001;

	LRESULT OnCommand(UINT /*uMsg*/, WPARAM wParam, LPARAM /*lParam*/, BOOL& bHandled)
	{
		bHandled = FALSE;
		if (LOWORD(wParam) == kButtonId && HIWORD(wParam) == BN_CLICKED)
		{
			bHandled = TRUE;
			if (OnClick)
			{
				OnClick();
			}
		}
		return 0;
	}

public:
	static constexpr int ButtonId() { return kButtonId; }
};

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

	auto visuals = root_visual.Children();
	auto m_compositor = root_visual.Compositor();
	auto visual = m_compositor.CreateSpriteVisual();

	static float tmpPadding = 100.0f;
	static float initSize = 400.0f;

	bool n_builded = false;
	winrt::Windows::UI::Composition::SpriteVisual m_parentVisual{ nullptr };
	winrt::Windows::UI::Composition::SpriteVisual m_subVisual{ nullptr };
	winrt::Windows::UI::Composition::ExpressionAnimation m_sizeExpr{ nullptr };

	auto handle_test = [&]()
		{
			if (!n_builded)
			{
				n_builded = true;

				m_parentVisual = m_compositor.CreateSpriteVisual();

				visuals.InsertAtTop(m_parentVisual);

				auto c1 = m_compositor.CreateColorBrush();
				c1.Color({ 255, 255, 0, 0 });
				m_parentVisual.Brush(c1);
				m_parentVisual.Size({ initSize, initSize });


				m_subVisual = m_compositor.CreateSpriteVisual();

				auto c2 = m_compositor.CreateColorBrush();
				c2.Color({ 255, 0, 0, 255 });
				m_subVisual.Brush(c2);

				m_sizeExpr = m_compositor.CreateExpressionAnimation(
					L"elementVisual.Size - Vector2(insetX, insetY)");
				m_sizeExpr.SetReferenceParameter(L"elementVisual", m_parentVisual);
				m_sizeExpr.SetScalarParameter(L"insetX", tmpPadding);
				m_sizeExpr.SetScalarParameter(L"insetY", tmpPadding);

				m_subVisual.StartAnimation(L"Size", m_sizeExpr);

				m_parentVisual.Children().InsertAtTop(m_subVisual);

			}
			else
			{
				/*tmpPadding -= 10;
				m_sizeExpr.SetScalarParameter(L"insetX", tmpPadding);
				m_sizeExpr.SetScalarParameter(L"insetY", tmpPadding);
				m_subVisual.StartAnimation(L"Size", m_sizeExpr);*/
				initSize += 50;
				m_parentVisual.Size({ initSize, initSize });
			}
		};

	handle_test();

	// 原生 WTL 按钮：点击发送 BN_CLICKED 到宿主窗口，由宿主回调 handle_test。
	// 主窗口带 WS_EX_NOREDIRECTIONBITMAP（合成内容窗口），子 HWND 不会显示，
	// 所以按钮放在一个随主窗口出现的小弹出窗口里。
	RECT mainRect{};
	::GetWindowRect(wnd.Handle(), &mainRect);

	CClickButtonHost buttonHost;
	buttonHost.OnClick = handle_test;
	buttonHost.Create(wnd.Handle(), ATL::CWindow::rcDefault, nullptr, WS_POPUP | WS_VISIBLE); //
	buttonHost.SetWindowPos(nullptr, mainRect.left + 12, mainRect.top + 60, 140, 32,
		SWP_NOZORDER | SWP_NOACTIVATE);
	
	WTL::CButton button;
	button.Create(buttonHost.m_hWnd, ATL::CWindow::rcDefault, L"handle_test",
		WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, CClickButtonHost::ButtonId());
	button.MoveWindow(0, 0, 140, 32);
	//button.ShowWindow(0);
	

	 //与对话框模板（FONT 9, "Segoe UI"）一致：用系统消息字体，已按 DPI 缩放
	 HFONT uiFont = nullptr;
	 NONCLIENTMETRICSW ncm{};
	 ncm.cbSize = sizeof(ncm);
	 if (::SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
	 {
	 	uiFont = ::CreateFontIndirectW(&ncm.lfMessageFont);
	 }
	 if (uiFont)
	 {
	 	button.SetFont(uiFont, TRUE);
	 }

	int exitCode = app.Run();

	 if (uiFont)
	 {
	 	::DeleteObject(uiFont);
	 }

	restore_wcout();

	return exitCode;
}
