#include "gui/Core/Window.h"

#include "gui/Core/App.h"
#include "gui/Theme/ThemeResources.h"
#include <windowsx.h>
#include <dwmapi.h>

namespace gui
{
	namespace
	{
		/// 主题资源路径：exe 同级 res/Theme/Fluent.xml。
		/// 文件不存在时 ThemeResources 保持编译期默认值（Fluent 浅色），不影响启动。
		std::filesystem::path DefaultThemePath()
		{
			wchar_t buffer[MAX_PATH]{};
			const DWORD length = ::GetModuleFileNameW(nullptr, buffer, MAX_PATH);
			std::wstring path{ buffer, length };
			const size_t slash = path.find_last_of(L"\\/");
			const std::wstring dir = slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
			return std::filesystem::path{ dir } / L"res" / L"Theme" / L"Fluent.xml";
		}
	} // namespace

	constexpr int WINDOW_WIDTH96 = 1000;
	constexpr int WINDOW_HEIGHT96 = 700;
	//====================================================================
	// 构造 / 析构
	//====================================================================

	Window::Window(const wchar_t* title, HWND parent, DWORD style, bool countTowardQuit)
		: m_title(title ? title : L"my_gui Window"),
		m_style(style),
		m_countTowardQuit(countTowardQuit)
	{
		static const DPI_AWARENESS_CONTEXT context = DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2;
		DPI_AWARENESS_CONTEXT previousDpiContext = SetThreadDpiAwarenessContext(context);
		HWND hWnd = Create(
			parent,
			nullptr,                    // rect → CW_USEDEFAULT
			m_title.c_str(),
			m_style,
			// 内容完全由 DirectComposition 绘制：不要重定向位图，客户区才能透明，
			// DWM 系统背景 / HostBackdropBrush 也才有东西可采样
			WS_EX_NOREDIRECTIONBITMAP,
			0U,                         // 无菜单
			nullptr);
		assert(hWnd != nullptr);
		// Restore the current thread's DPI awareness context
		SetThreadDpiAwarenessContext(previousDpiContext);
	}

	Window::~Window()
	{

	}

	void Window::Acrylic(bool enable)
	{
		if (m_acrylic == enable)
		{
			return;
		}
		m_acrylic = enable;

		bool systemAcrylic = false;
		if (enable)
		{
			// Win11 22H2+：交给 DWM 的系统背景，DWMSBT_TRANSIENTWINDOW 即亚克力。
			// 旧系统这个调用会失败（E_INVALIDARG），走下面的 Composition 回退。
			DWM_SYSTEMBACKDROP_TYPE type = DWMSBT_TRANSIENTWINDOW;
			systemAcrylic = SUCCEEDED(::DwmSetWindowAttribute(
				m_hWnd, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type)));
			if (systemAcrylic)
			{
				// 亚克力窗口配圆角，和 WinUI 3 默认外观一致
				DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
				::DwmSetWindowAttribute(m_hWnd, DWMWA_WINDOW_CORNER_PREFERENCE,
					&corner, sizeof(corner));
			}
		}
		else
		{
			DWM_SYSTEMBACKDROP_TYPE type = DWMSBT_NONE;
			::DwmSetWindowAttribute(m_hWnd, DWMWA_SYSTEMBACKDROP_TYPE,
				&type, sizeof(type));
		}

		// 系统背景成功时只要把合成层变透明；失败则由 Host 用 HostBackdropBrush 兜底
		m_host.SetBackdrop(enable, systemAcrylic);
	}

	void Window::Show(int nCmdShow)
	{
		ShowWindow(nCmdShow);
		UpdateWindow();
	}

	void Window::Hide()
	{
		ShowWindow(SW_HIDE);
	}

	void Window::Destroy()
	{
		DestroyWindow();
	}

	UINT Window::GetDpi()
	{
		return m_dpi;
	}

	double Window::GetScale() const noexcept
	{
		return static_cast<double>(m_dpi) / 96.0;
	}

	void Window::Close()
	{
		DestroyWindow();
	}

	void Window::Minimize()
	{
		ShowWindow(SW_MINIMIZE);
	}

	void Window::Maximize()
	{
		ShowWindow(SW_MAXIMIZE);
	}

	void Window::Restore()
	{
		ShowWindow(SW_RESTORE);
	}

	void Window::SetSize(float w, float h)
	{
		// w / h 是 DIP 客户区尺寸；先换算成物理像素，再加上当前 DPI 下的非客户区边框
		RECT rc{ 0, 0,
			MulDiv(static_cast<LONG>(w), m_dpi, 96),
			MulDiv(static_cast<LONG>(h), m_dpi, 96) };
		::AdjustWindowRectExForDpi(&rc, GetStyle(), FALSE, GetExStyle(), m_dpi);
		SetWindowPos(nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
			SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	void Window::SetPosition(int x, int y)
	{
		SetWindowPos(nullptr, x, y, 0, 0,
			SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
	}

	void Window::SetCenter()
	{
		CenterWindow();
	}

	void Window::SetMinSize(float w, float h)
	{
		// 记录客户区最小尺寸；拖动边框时由 WM_GETMINMAXINFO 换算成窗口尺寸生效
		m_minSize = Size{ w, h };
	}

	//====================================================================
	// 事件订阅
	//====================================================================

	winrt::event_token Window::MouseMove(winrt::delegate<POINT> e)
	{
		return onMouseMove.add(e);
	}
	void Window::MouseMove(winrt::event_token token)
	{
		onMouseMove.remove(token);
	}

	winrt::event_token Window::MouseDown(winrt::delegate<POINT, bool> e)
	{
		return onMouseDown.add(e);
	}
	void Window::MouseDown(winrt::event_token token)
	{
		onMouseDown.remove(token);
	}

	winrt::event_token Window::MouseUp(winrt::delegate<POINT, bool> e)
	{
		return onMouseUp.add(e);
	}
	void Window::MouseUp(winrt::event_token token)
	{
		onMouseUp.remove(token);
	}

	winrt::event_token Window::MouseWheel(winrt::delegate<POINT, float> e)
	{
		return onMouseWheel.add(e);
	}
	void Window::MouseWheel(winrt::event_token token)
	{
		onMouseWheel.remove(token);
	}

	winrt::event_token Window::Cursor(winrt::delegate<bool*> e)
	{
		return onCursor.add(e);
	}
	void Window::Cursor(winrt::event_token token)
	{
		onCursor.remove(token);
	}

	winrt::event_token Window::KeyDown(winrt::delegate<UINT> e)
	{
		return onKeyDown.add(e);
	}
	void Window::KeyDown(winrt::event_token token)
	{
		onKeyDown.remove(token);
	}

	winrt::event_token Window::KeyUp(winrt::delegate<UINT> e)
	{
		return onKeyUp.add(e);
	}
	void Window::KeyUp(winrt::event_token token)
	{
		onKeyUp.remove(token);
	}

	winrt::event_token Window::CharInput(winrt::delegate<UINT> e)
	{
		return onChar.add(e);
	}
	void Window::CharInput(winrt::event_token token)
	{
		onChar.remove(token);
	}

	winrt::event_token Window::ImeStart(winrt::delegate<> e)
	{
		return onIME.add(e);
	}
	void Window::ImeStart(winrt::event_token token)
	{
		onIME.remove(token);
	}

	winrt::event_token Window::Focus(winrt::delegate<> e)
	{
		return onFocus.add(e);
	}
	void Window::Focus(winrt::event_token token)
	{
		onFocus.remove(token);
	}

	winrt::event_token Window::Blur(winrt::delegate<> e)
	{
		return onBlur.add(e);
	}
	void Window::Blur(winrt::event_token token)
	{
		onBlur.remove(token);
	}

	winrt::event_token Window::Timer(winrt::delegate<UINT> e)
	{
		return onTimer.add(e);
	}
	void Window::Timer(winrt::event_token token)
	{
		onTimer.remove(token);
	}

	winrt::event_token Window::SizeChanged(winrt::delegate<UINT, UINT> e)
	{
		return onSizeChanged.add(e);
	}
	void Window::SizeChanged(winrt::event_token token)
	{
		onSizeChanged.remove(token);
	}

	winrt::event_token Window::DpiChanged(winrt::delegate<> e)
	{
		return onDpiChanged.add(e);
	}
	void Window::DpiChanged(winrt::event_token token)
	{
		onDpiChanged.remove(token);
	}

	winrt::event_token Window::Destroyed(winrt::delegate<> e)
	{
		return onDestroy.add(e);
	}
	void Window::Destroyed(winrt::event_token token)
	{
		onDestroy.remove(token);
	}

	winrt::event_token Window::Maximized(winrt::delegate<> e)
	{
		return onMaximize.add(e);
	}
	void Window::Maximized(winrt::event_token token)
	{
		onMaximize.remove(token);
	}

	winrt::event_token Window::Minimized(winrt::delegate<> e)
	{
		return onMinimize.add(e);
	}
	void Window::Minimized(winrt::event_token token)
	{
		onMinimize.remove(token);
	}

	winrt::event_token Window::Restored(winrt::delegate<> e)
	{
		return onRestore.add(e);
	}
	void Window::Restored(winrt::event_token token)
	{
		onRestore.remove(token);
	}

	winrt::event_token Window::Moved(winrt::delegate<> e)
	{
		return onMoved.add(e);
	}
	void Window::Moved(winrt::event_token token)
	{
		onMoved.remove(token);
	}

	//====================================================================
	// 消息分发 → 虚函数钩子 / 事件
	//====================================================================

	LRESULT Window::OnCreateMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		if (m_countTowardQuit)
		{
			App::Get().AddWindow();
		}

		// Resize the window to account for DPI. The window might have been created
		// on a monitor that has > 96 DPI. Windows does not send a window a DPI change
		// when it is created, even if it is created on a monitor with a DPI > 96
		RECT rcWindow = {};

		// Determine the DPI to use, according to the DPI awareness mode
		DPI_AWARENESS dpiAwareness = GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext());
		switch (dpiAwareness)
		{
			// Scale the window to the system DPI
		case DPI_AWARENESS_SYSTEM_AWARE:
			m_dpi = GetDpiForSystem();
			break;

			// Scale the window to the monitor DPI
		case DPI_AWARENESS_PER_MONITOR_AWARE:
			m_dpi = GetDpiForWindow(m_hWnd);
			break;
		}

		GetWindowRect(&rcWindow);
		// 默认客户区也是 DIP：先转物理像素，再按当前 DPI 补非客户区尺寸
		RECT rcClient{ 0, 0,
			MulDiv(WINDOW_WIDTH96, m_dpi, 96),
			MulDiv(WINDOW_HEIGHT96, m_dpi, 96) };
		::AdjustWindowRectExForDpi(&rcClient, GetStyle(), FALSE, GetExStyle(), m_dpi);
		SetWindowPos(nullptr, rcWindow.left, rcWindow.top,
			rcClient.right - rcClient.left, rcClient.bottom - rcClient.top,
			SWP_NOZORDER | SWP_NOACTIVATE);

		m_host.InitComposition(m_hWnd);

		// 主题资源：库本身不自动加载文件，由宿主窗口在初始化时挂上热重载。
		// 解析成功后按当前主题（默认 Light）应用一次，颜色与改造前完全一致。
		ThemeResources::Instance().EnableHotReload(DefaultThemePath());

		// 登记到 App，供调试检视窗口枚举可检视的顶级窗口根（调试窗口自身 inspectable=false）
		App::Get().RegisterWindow(this, m_countTowardQuit);

		OnCreate();
		return 0;
	}

	LRESULT Window::OnSizeMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;
		const UINT w = LOWORD(lParam);
		const UINT h = HIWORD(lParam);

		m_host.HandleSize(static_cast<int>(w), static_cast<int>(h));

		OnSize(w, h);
		onSizeChanged(w, h);

		// 最大化 / 最小化 / 恢复都走 WM_SIZE，靠 wParam 区分
		switch (wParam)
		{
		case SIZE_MAXIMIZED: onMaximize(); break;
		case SIZE_MINIMIZED: onMinimize(); break;
		case SIZE_RESTORED:  onRestore();  break;
		default: break;
		}

		return 0;
	}

	LRESULT Window::OnMoveMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		onMoved();
		return 0;
	}

	LRESULT Window::OnGetMinMaxInfoMsg(UINT, WPARAM, LPARAM lParam, BOOL& bHandled)
	{
		// setMinSize 没设置过就交回默认处理
		if (m_minSize.Width <= 0.0f && m_minSize.Height <= 0.0f)
		{
			bHandled = FALSE;
			return 0;
		}

		// 记录的是 DIP 客户区尺寸，换算成当前 DPI 下含边框的物理窗口尺寸
		RECT rc{ 0, 0,
			MulDiv(static_cast<LONG>(m_minSize.Width), m_dpi, 96),
			MulDiv(static_cast<LONG>(m_minSize.Height), m_dpi, 96) };
		::AdjustWindowRectExForDpi(&rc, GetStyle(), FALSE, GetExStyle(), m_dpi);

		auto mmi = reinterpret_cast<MINMAXINFO*>(lParam);
		mmi->ptMinTrackSize.x = rc.right - rc.left;
		mmi->ptMinTrackSize.y = rc.bottom - rc.top;
		bHandled = TRUE;
		return 0;
	}

	LRESULT Window::OnDestroyMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		m_destroyed = true;
		App::Get().UnregisterWindow(this);
		m_host.HandleDestroy();
		OnDestroy();
		onDestroy();
		if (m_countTowardQuit)
		{
			App::Get().RemoveWindow();
		}
		return 0;
	}

	LRESULT Window::OnEraseBkGndMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		return m_host.HandleEraseBkgnd();
	}

	LRESULT Window::OnPaintMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		m_host.HandlePaint();
		return 0;
	}

	//------------------------------ 鼠标 ------------------------------

	LRESULT Window::OnMouseMoveMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;

		// 注册一次性的 WM_MOUSELEAVE 跟踪：鼠标移出窗口时宿主才能复位 hover 状态
		if (!m_trackingMouseLeave)
		{
			TRACKMOUSEEVENT track{};
			track.cbSize = sizeof(track);
			track.dwFlags = TME_LEAVE;
			track.hwndTrack = m_hWnd;
			m_trackingMouseLeave = ::TrackMouseEvent(&track) != FALSE;
		}

		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		onMouseMove(pt);

		// 控件指针输入分发（命中测试 + 按下捕获）收敛到 CompositionHost
		m_host.HandleMouseMove(wParam, lParam);
		return 0;
	}

	LRESULT Window::OnMouseLeaveMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		m_trackingMouseLeave = false;

		// 给旧悬停目标补发一次界外 move，让控件（如 ScrollView 滚动条）退出 hover
		m_host.HandleMouseLeave();
		return 0;
	}

	LRESULT Window::OnCaptureChangedMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		m_host.HandleCaptureChanged();
		return 0;
	}

	LRESULT Window::OnMouseDownMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;
		// 左键 / 右键共用本处理函数，按消息号区分（暂不区分中键）
		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONDOWN);
		onMouseDown(pt, right);

		m_host.HandleMouseDown(uMsg, lParam);
		return 0;
	}

	LRESULT Window::OnMouseUpMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;
		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONUP);
		onMouseUp(pt, right);

		m_host.HandleMouseUp(uMsg, lParam);
		return 0;
	}

	LRESULT Window::OnMouseWheelMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;
		// 滚轮消息给的是屏幕坐标，统一转成客户端坐标，与其余鼠标事件保持一致
		POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		ScreenToClient(&pt);
		const float delta =
			static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
		onMouseWheel(pt, delta);

		// 控件级滚轮分发（VirtualListView 等需要）
		m_host.HandleMouseWheel(wParam, lParam);
		return 0;
	}

	LRESULT Window::OnSetCursorMsg(UINT, WPARAM, LPARAM lParam, BOOL& bHandled)
	{
		// 只在客户区询问光标；边框、标题栏等交回默认处理
		if (LOWORD(lParam) != HTCLIENT)
		{
			bHandled = FALSE;
			return 0;
		}
		// 控件优先：悬停 / 拖动目标声明了自定义光标（如 SplitContainer 分隔条）就用它
		if (m_host.HandleSetCursor())
		{
			bHandled = TRUE;
			return TRUE;
		}
		bool handled = false;
		onCursor(&handled);
		bHandled = handled ? TRUE : FALSE;
		return handled ? TRUE : 0;
	}

	//------------------------------ 键盘 ------------------------------

	LRESULT Window::OnKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		// 不吞消息：保留系统默认处理（Alt+F4、Tab 导航、菜单快捷键等）
		bHandled = FALSE;
		onKeyDown(static_cast<UINT>(wParam));
		// 键盘目标控件（TextBox 等）可能需要处理；宿主关闭 popup 时会消费该消息
		if (m_host.HandleKeyDown(static_cast<UINT>(wParam)))
		{
			bHandled = TRUE;
		}
		return 0;
	}

	LRESULT Window::OnKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		bHandled = FALSE;
		onKeyUp(static_cast<UINT>(wParam));
		m_host.HandleKeyUp(static_cast<UINT>(wParam));
		return 0;
	}

	LRESULT Window::OnSysKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		// 不吞消息：保留系统默认处理（Alt+F4、菜单快捷键等）
		bHandled = FALSE;
		onKeyDown(static_cast<UINT>(wParam));
		if (m_host.HandleKeyDown(static_cast<UINT>(wParam)))
		{
			bHandled = TRUE;
		}
		return 0;
	}

	LRESULT Window::OnSysKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		bHandled = FALSE;
		onKeyUp(static_cast<UINT>(wParam));
		m_host.HandleKeyUp(static_cast<UINT>(wParam));
		return 0;
	}

	LRESULT Window::OnCharMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		onChar(static_cast<UINT>(wParam));
		m_host.HandleCharInput(static_cast<UINT>(wParam));
		return 0;
	}

	LRESULT Window::OnImeStartMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		// 必须交回默认处理，否则输入法的组字窗口建不出来
		bHandled = FALSE;
		onIME();
		m_host.HandleImeStart();
		return 0;
	}

	//------------------------------ 焦点 / 定时器 / DPI ------------------------------

	LRESULT Window::OnFocusMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		onFocus();
		return 0;
	}

	LRESULT Window::OnBlurMsg(UINT, WPARAM, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		onBlur();
		m_host.HandleHostBlur();
		return 0;
	}

	LRESULT Window::OnTimerMsg(UINT, WPARAM wParam, LPARAM, BOOL& bHandled)
	{
		bHandled = TRUE;
		// 控件定时器已改由 DispatcherQueueTimer 驱动，这里只派发窗口自己的 Timer 事件
		onTimer(static_cast<UINT>(wParam));
		return 0;
	}

	LRESULT Window::OnDpiChangedMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
	{
		bHandled = TRUE;

		m_dpi = HIWORD(wParam);
		m_host.HandleDpiChanged(m_dpi);
		// Resize the window
		auto lprcNewScale = reinterpret_cast<RECT*>(lParam);

		// DPI Change handler. on WM_DPICHANGE resize the window

		SetWindowPos(nullptr, lprcNewScale->left, lprcNewScale->top,
			lprcNewScale->right - lprcNewScale->left, lprcNewScale->bottom - lprcNewScale->top,
			SWP_NOZORDER | SWP_NOACTIVATE);

		onDpiChanged();
		return 0;
	}

	//====================================================================
	// 生命周期
	//====================================================================

	void Window::OnCreate()
	{

	}

	void Window::OnSize(UINT, UINT)
	{

	}

	void Window::OnDestroy()
	{
		// 不再需要清理定时器：ScheduleFrame 改成了 InvalidateRect，窗口销毁后系统自动作废无效区域
	}

} // namespace gui
