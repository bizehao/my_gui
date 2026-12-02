#include "gui/Core/Window.h"

#include "gui/Core/App.h"
#include <windowsx.h>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    Window::Window(const wchar_t *title, HWND parent, DWORD style)
        : m_title(title ? title : L"my_gui Window"),
          m_style(style)
    {
        HWND hWnd = ATL::CWindowImpl<Window>::Create(
            parent,
            nullptr,                    // rect → CW_USEDEFAULT
            m_title.c_str(),
            m_style,
            0,                          // 扩展样式
            0U,                         // 无菜单
            nullptr);
		assert(hWnd != nullptr);    
    }

    Window::~Window()
    {
        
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

    void Window::Close()
    {
        // 走 WM_CLOSE → DefWindowProc → DestroyWindow 的正常关闭路径，
        // 而不是直接 DestroyWindow，便于以后加 OnClose 拦截
        PostMessage(WM_CLOSE, 0, 0);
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
        // w / h 是客户区尺寸；换算成含边框的窗口尺寸再设置，
        // 这样布局拿到的客户区正好等于请求值
        RECT rc{ 0, 0, static_cast<LONG>(w), static_cast<LONG>(h) };
        ::AdjustWindowRectEx(&rc, GetStyle(), FALSE, GetExStyle());
        SetWindowPos(nullptr, 0, 0,
                       rc.right - rc.left, rc.bottom - rc.top,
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

    winrt::event_token Window::Cursor(winrt::delegate<bool *> e)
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

    LRESULT Window::OnCreateMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        App::Get().AddWindow();
        OnCreate();
        return 0;
    }

    LRESULT Window::OnSizeMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const UINT w = LOWORD(lParam);
        const UINT h = HIWORD(lParam);

        // 更新客户区尺寸并请求重绘（根面板的 measure 脏标由 OnSize 钩子负责）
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

    LRESULT Window::OnMoveMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        onMoved();
        return 0;
    }

    LRESULT Window::OnGetMinMaxInfoMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        // setMinSize 没设置过就交回默认处理
        if (m_minSize.Width <= 0.0f && m_minSize.Height <= 0.0f)
        {
            bHandled = FALSE;
            return 0;
        }

        // 记录的是客户区尺寸，换算成含边框的窗口尺寸才能作为拖动下限
        RECT rc{ 0, 0,
                 static_cast<LONG>(m_minSize.Width),
                 static_cast<LONG>(m_minSize.Height) };
        ::AdjustWindowRectEx(&rc, GetStyle(), FALSE, GetExStyle());

        auto mmi = reinterpret_cast<MINMAXINFO *>(lParam);
        mmi->ptMinTrackSize.x = rc.right - rc.left;
        mmi->ptMinTrackSize.y = rc.bottom - rc.top;
        bHandled = TRUE;
        return 0;
    }

    LRESULT Window::OnDestroyMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_destroyed = true;
        m_host.HandleDestroy();
        OnDestroy();
        onDestroy();
        App::Get().RemoveWindow();
        return 0;
    }

    LRESULT Window::OnEraseBkGndMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        return m_host.HandleEraseBkgnd();
    }

    LRESULT Window::OnPaintMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandlePaint();
        return 0;
    }

    //------------------------------ 鼠标 ------------------------------

    LRESULT Window::OnMouseMoveMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        onMouseMove(pt);

        // 控件指针输入分发（命中测试 + 按下捕获）收敛到 CompositionHost
        m_host.HandleMouseMove(wParam, lParam);
        return 0;
    }

    LRESULT Window::OnMouseDownMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        // 左键 / 右键共用本处理函数，按消息号区分（暂不区分中键）
        const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const bool right = (uMsg == WM_RBUTTONDOWN);
        onMouseDown(pt, right);

        m_host.HandleMouseDown(uMsg, lParam);
        return 0;
    }

    LRESULT Window::OnMouseUpMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const bool right = (uMsg == WM_RBUTTONUP);
        onMouseUp(pt, right);

        m_host.HandleMouseUp(uMsg, lParam);
        return 0;
    }

    LRESULT Window::OnMouseWheelMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        // 滚轮消息给的是屏幕坐标，统一转成客户端坐标，与其余鼠标事件保持一致
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(&pt);
        const float delta =
            static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA;
        onMouseWheel(pt, delta);
        return 0;
    }

    LRESULT Window::OnSetCursorMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        // 只在客户区询问光标；边框、标题栏等交回默认处理
        if (LOWORD(lParam) != HTCLIENT)
        {
            bHandled = FALSE;
            return 0;
        }
        bool handled = false;
        onCursor(&handled);
        bHandled = handled ? TRUE : FALSE;
        return handled ? TRUE : 0;
    }

    //------------------------------ 键盘 ------------------------------

    LRESULT Window::OnKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        // 不吞消息：保留系统默认处理（Alt+F4、Tab 导航、菜单快捷键等）
        bHandled = FALSE;
        onKeyDown(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Window::OnKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = FALSE;
        onKeyUp(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Window::OnCharMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        onChar(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Window::OnImeStartMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        // 必须交回默认处理，否则输入法的组字窗口建不出来
        bHandled = FALSE;
        onIME();
        return 0;
    }

    //------------------------------ 焦点 / 定时器 / DPI ------------------------------

    LRESULT Window::OnFocusMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        onFocus();
        return 0;
    }

    LRESULT Window::OnBlurMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        onBlur();
        return 0;
    }

    LRESULT Window::OnTimerMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        // 控件（如 Clock）登记的定时器优先；其余 id 交给窗口的 Timer 事件
        if (!m_host.HandleTimer(static_cast<uintptr_t>(wParam)))
        {
            onTimer(static_cast<UINT>(wParam));
        }
        return 0;
    }

    LRESULT Window::OnDpiChangedMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        // 不接管：让默认处理按 suggested rect 调整窗口，否则跨屏拖动后尺寸不对
        bHandled = FALSE;
        onDpiChanged();
        return 0;
    }

    //====================================================================
    // 生命周期
    //====================================================================

    void Window::OnCreate()
    {
        m_host.InitComposition(m_hWnd);
    }

    void Window::OnSize(UINT, UINT)
    {
        // WM_SIZE → 根面板 MeasureDirty（客户区变了，所有子元素 finalRect 可能变）
        if (auto *p = m_host.RootPanel())
        {
            p->MarkMeasureDirty();
        }
    }

    void Window::OnDestroy()
    {
        // 不再需要清理定时器：ScheduleFrame 改成了 InvalidateRect，窗口销毁后系统自动作废无效区域
    }

} // namespace gui
