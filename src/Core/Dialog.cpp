#include "gui/Core/Dialog.h"

#include <dwmapi.h>

#include <cmath>

namespace gui
{
    //====================================================================
    // 内存 DLGTEMPLATE 构建
    //====================================================================
    //
    // DLGTEMPLATE 内存布局（无扩展，无子控件）：
    //   DLGTEMPLATE header (style, exStyle, cdit=0, x,y,cx,cy)
    //   WORD  menu        = 0        (无菜单)
    //   WORD  class       = 0        (默认 "#32770")
    //   WORD  title[]     = L"...\0" (标题)
    //   WORD  font_point  = 0        (不设字体，走默认)
    //
    // 注意：DLGTEMPLATE 的坐标是对话框单位（DLU），不是像素。
    // 模板里 cx/cy 填 0，实际像素尺寸在 OnInitDialog 里用 SetWindowPos 设置。

    std::vector<BYTE> Dialog::BuildDialogTemplate() const
    {
        // 先预留，再按需截断
        std::vector<BYTE> buf;

        auto push = [&](const void *data, size_t n) {
            const BYTE *p = static_cast<const BYTE *>(data);
            buf.insert(buf.end(), p, p + n);
        };
        auto pushW = [&](WORD v) { push(&v, sizeof(v)); };
        auto pushDW = [&](DWORD v) { push(&v, sizeof(v)); };
        auto pushS = [&](short v) { push(&v, sizeof(v)); };

        //--- DLGTEMPLATE header ---
        DLGTEMPLATE tmpl{};
        tmpl.style      = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
        // 内容完全由 DirectComposition 绘制：不要重定向位图，客户区才能透明，
        // DWM 系统背景 / HostBackdropBrush 也才有东西可采样（与 Window 一致）。
        tmpl.dwExtendedStyle = WS_EX_NOREDIRECTIONBITMAP;
        tmpl.cdit       = 0;      // 无子控件
        tmpl.x = 0; tmpl.y = 0;
        tmpl.cx = 0; tmpl.cy = 0; // 实际尺寸在 OnInitDialog 里设
        push(&tmpl, sizeof(tmpl));

        //--- menu: 无 ---
        pushW(0);

        //--- class: 默认对话框类（#32770），用空字符串表示 ---
        pushW(0);

        //--- title: 宽字符串 + 结尾 0 ---
        for (wchar_t c : m_title) pushW(static_cast<WORD>(c));
        pushW(0);

        return buf;
    }

    //====================================================================
    // 构造 / 析构
    //====================================================================

    Dialog::Dialog(const wchar_t *title, int width, int height)
        : m_title(title ? title : L"my_gui Dialog"),
          m_width(width),
          m_height(height)
    {
    }

    Dialog::~Dialog()
    {
        // 非模态未手动 Destroy 时兜底
        if (m_hWnd != nullptr && !m_modal && !m_destroyed)
        {
            ::DestroyWindow(m_hWnd);
        }
        // 合成对象都是引用计数，随对象析构释放
    }

    //====================================================================
    // 对外方法
    //====================================================================

    INT_PTR Dialog::DoModal(HWND parent, LPARAM initParam)
    {
        if (m_hWnd != nullptr) return -1;

        // 不用 DialogBoxIndirectParam：它的内部消息循环会把发给对话框自身的
        // WM_CHAR 交给 IsDialogMessage 处理，后者会直接吞掉字符消息，
        // 导致自绘输入控件（TextBox）在对话框里永远收不到字符。
        // 这里非模态创建后自己跑模态循环，只把非字符消息交给对话框管理器。
        m_modal = true;
        m_modalResult = 0;
        if (!Create(parent, initParam))
        {
            m_modal = false;
            return -1;
        }

        ::ShowWindow(m_hWnd, SW_SHOW);
        ::UpdateWindow(m_hWnd);

        // 模态语义：禁用所有者窗口
        HWND owner = parent ? parent : ::GetWindow(m_hWnd, GW_OWNER);
        if (owner)
        {
            ::EnableWindow(owner, FALSE);
        }

        bool quitReceived = false;
        MSG msg{};
        while (!m_destroyed && ::IsWindow(m_hWnd))
        {
            const BOOL got = ::GetMessageW(&msg, nullptr, 0, 0);
            if (got == 0)
            {
                // 模态期间收到 WM_QUIT：关掉对话框，循环结束后再把退出消息投回去
                quitReceived = true;
                ::DestroyWindow(m_hWnd);
                break;
            }
            if (got == -1) break;

            // 字符消息绕开对话框管理器，直接分发到焦点窗口（即对话框自身）；
            // 其余消息仍交给 IsDialogMessage 处理 Tab / Enter / ESC 等默认行为。
            const bool charMsg = msg.message == WM_CHAR || msg.message == WM_IME_CHAR;
            if (!charMsg && ::IsDialogMessageW(m_hWnd, &msg))
            {
                continue;
            }

            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }

        if (owner)
        {
            ::EnableWindow(owner, TRUE);
            if (::IsWindow(owner))
            {
                ::SetActiveWindow(owner);
            }
        }

        const INT_PTR result = m_modalResult;
        m_modal = false;
        if (quitReceived)
        {
            ::PostQuitMessage(static_cast<int>(msg.wParam));
        }
        return result;
    }

    BOOL Dialog::EndDialog(int nRetCode)
    {
        if (!m_hWnd) return FALSE;
        if (!m_modal) return FALSE;
        m_modalResult = nRetCode;
        return ::DestroyWindow(m_hWnd);
    }

    HWND Dialog::Create(HWND parent, LPARAM initParam)
    {
        if (m_hWnd != nullptr) return nullptr;

        BOOL ok = this->m_thunk.Init(nullptr, nullptr);
        if (!ok)
        {
            ::SetLastError(ERROR_OUTOFMEMORY);
            return nullptr;
        }
        _AtlWinModule.AddCreateWndData(&this->m_thunk.cd, this);

        m_destroyed = false;
        auto tmpl = BuildDialogTemplate();

        HWND hWnd = ::CreateDialogIndirectParamW(
            _AtlBaseModule.GetResourceInstance(),
            reinterpret_cast<LPCDLGTEMPLATEW>(tmpl.data()),
            parent,
            (DLGPROC)&Dialog::StartDialogProc,
            initParam);

        return hWnd;
    }

    BOOL Dialog::Destroy()
    {
        if (!m_hWnd || m_modal) return FALSE;
        return ::DestroyWindow(m_hWnd);
    }

    void Dialog::Show(int nCmdShow)
    {
        ShowWindow(nCmdShow);
        UpdateWindow();
    }

    void Dialog::Hide()
    {
        ShowWindow(SW_HIDE);
    }

    void Dialog::SetSize(float w, float h)
    {
        if (!m_hWnd)
        {
            // 尚未创建：改写下次 OnInitDialog 使用的初始尺寸（DIP）
            m_width = static_cast<int>(std::lround(w));
            m_height = static_cast<int>(std::lround(h));
            return;
        }

        // w / h 是 DIP 客户区尺寸；先换算成物理像素，再加上当前 DPI 下的非客户区边框
        RECT rc{ 0, 0,
            MulDiv(static_cast<LONG>(std::lround(w)), static_cast<int>(m_dpi), 96),
            MulDiv(static_cast<LONG>(std::lround(h)), static_cast<int>(m_dpi), 96) };
        ::AdjustWindowRectExForDpi(&rc, GetStyle(), FALSE, GetExStyle(), m_dpi);
        SetWindowPos(nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    void Dialog::SetPosition(int x, int y)
    {
        SetWindowPos(nullptr, x, y, 0, 0,
            SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
    }

    void Dialog::SetCenter()
    {
        CenterWindow();
    }

    void Dialog::Acrylic(bool enable)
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
        }
        else
        {
            DWM_SYSTEMBACKDROP_TYPE type = DWMSBT_NONE;
            ::DwmSetWindowAttribute(m_hWnd, DWMWA_SYSTEMBACKDROP_TYPE, &type, sizeof(type));
        }

        // 系统背景成功时只要把合成层变透明；失败则由 Host 用 HostBackdropBrush 兜底
        m_host.SetBackdrop(enable, systemAcrylic);
    }

    //====================================================================
    // 消息分发 → 虚函数钩子 / 渲染帧 / 指针输入
    //====================================================================

    LRESULT Dialog::OnInitDialogMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;

        // 构造参数是 DIP 客户区尺寸；系统窗口尺寸使用物理像素，并包含非客户区边框
        const UINT dpi = ::GetDpiForWindow(m_hWnd);
        m_dpi = dpi;
        RECT rc{ 0, 0, MulDiv(m_width, dpi, 96), MulDiv(m_height, dpi, 96) };
        ::AdjustWindowRectExForDpi(&rc, GetStyle(), FALSE, GetExStyle(), dpi);
        SetWindowPos(nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        // 模态对话框默认居中于父窗口；无父窗口时交给模板的 DS_CENTER（屏幕居中）
        if (HWND owner = GetParent())
        {
            CenterWindow(owner);
        }

        // 建立 Composition 渲染管线 + 根 Panel，然后请求首帧
        m_host.InitComposition(m_hWnd);

        return OnInitDialog() ? TRUE : FALSE;
    }

    LRESULT Dialog::OnSizeMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const UINT w = LOWORD(lParam);
        const UINT h = HIWORD(lParam);

        m_host.HandleSize(static_cast<int>(w), static_cast<int>(h));

        OnSize(static_cast<int>(w), static_cast<int>(h));

        return 0;
    }

    LRESULT Dialog::OnDpiChangedMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const UINT dpi = HIWORD(wParam);
        const auto *suggested = reinterpret_cast<const RECT *>(lParam);

        m_dpi = dpi;
        m_host.HandleDpiChanged(dpi);
        // 按系统建议调整物理窗口矩形；WM_SIZE 会同步新的客户区尺寸
        SetWindowPos(nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);

        return 0;
    }

    LRESULT Dialog::OnEraseBkGndMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        return m_host.HandleEraseBkgnd();
    }

    LRESULT Dialog::OnPaintMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandlePaint();
        return 0;
    }

    LRESULT Dialog::OnTimerMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandleTimer(static_cast<uintptr_t>(wParam));
        return 0;
    }

    //------------------------------ 鼠标 ------------------------------

    LRESULT Dialog::OnMouseMoveMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;

        // 与 Window 一致：注册一次性 WM_MOUSELEAVE，鼠标移出时复位 hover
        if (!m_trackingMouseLeave)
        {
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = m_hWnd;
            m_trackingMouseLeave = ::TrackMouseEvent(&track) != FALSE;
        }

        m_host.HandleMouseMove(wParam, lParam);
        return 0;
    }

    LRESULT Dialog::OnMouseLeaveMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_trackingMouseLeave = false;
        m_host.HandleMouseLeave();
        return 0;
    }

    LRESULT Dialog::OnCaptureChangedMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandleCaptureChanged();
        return 0;
    }

    LRESULT Dialog::OnMouseDownMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandleMouseDown(uMsg, lParam);
        return 0;
    }

    LRESULT Dialog::OnMouseUpMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandleMouseUp(uMsg, lParam);
        return 0;
    }

    LRESULT Dialog::OnMouseWheelMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        // 控件级滚轮分发（ScrollView / VirtualListView 等需要）
        m_host.HandleMouseWheel(wParam, lParam);
        return 0;
    }

    LRESULT Dialog::OnSetCursorMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        // 只在客户区询问光标；边框、标题栏等交回默认处理
        if (LOWORD(lParam) != HTCLIENT)
        {
            bHandled = FALSE;
            return 0;
        }
        // 悬停 / 拖动目标声明了自定义光标（如 SplitContainer 分隔条）就用它
        if (m_host.HandleSetCursor())
        {
            bHandled = TRUE;
            return TRUE;
        }
        bHandled = FALSE;
        return 0;
    }

    //------------------------------ 键盘 / IME ------------------------------

    LRESULT Dialog::OnKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        // 不吞消息：DefDlgProc 还要处理 ESC / Tab / Enter 等对话框默认行为。
        // 例外：popup 打开时宿主会消费 Esc（关闭弹窗），否则会顺带关掉整个对话框。
        bHandled = FALSE;
        if (m_host.HandleKeyDown(static_cast<UINT>(wParam)))
        {
            bHandled = TRUE;
        }
        return 0;
    }

    LRESULT Dialog::OnKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = FALSE;
        m_host.HandleKeyUp(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Dialog::OnSysKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = FALSE;
        if (m_host.HandleKeyDown(static_cast<UINT>(wParam)))
        {
            bHandled = TRUE;
        }
        return 0;
    }

    LRESULT Dialog::OnSysKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = FALSE;
        m_host.HandleKeyUp(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Dialog::OnCharMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_host.HandleCharInput(static_cast<UINT>(wParam));
        return 0;
    }

    LRESULT Dialog::OnImeStartMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        // 必须交回默认处理，否则输入法的组字窗口建不出来
        bHandled = FALSE;
        m_host.HandleImeStart();
        return 0;
    }

    LRESULT Dialog::OnActivateMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        bHandled = FALSE;
        // 对话框没有原生子控件，DefDlgProc 不会把键盘焦点设到任何窗口上，
        // 结果为焦点为 NULL：WM_KEYDOWN 还能收到，但 TranslateMessage 生成的
        // WM_CHAR 没有焦点窗口投递，字符会被丢掉。激活时补上焦点。
        if (LOWORD(wParam) != WA_INACTIVE && ::GetFocus() == nullptr)
        {
            ::SetFocus(m_hWnd);
        }
        return 0;
    }

    LRESULT Dialog::OnKillFocusMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        // 宿主失焦：键盘目标一并失焦，清光标 / 关闪烁；默认焦点处理照常进行
        bHandled = FALSE;
        // 激活过程中焦点可能被对话框管理器重置一次又回到本窗口（GetFocus 仍是自己），
        // 这种抖动不该让正在编辑的控件失焦，否则对话框一打开输入框就“假聚焦”。
        if (::GetFocus() == m_hWnd)
        {
            return 0;
        }
        m_host.HandleHostBlur();
        return 0;
    }

    LRESULT Dialog::OnCommandMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled)
    {
        const WORD id = LOWORD(wParam);
        const WORD code = HIWORD(wParam);

        // 自定义控件不是原生按钮，IDOK / IDCANCEL 通常由 ESC / Enter 或宿主主动触发；
        // 这里统一收口到 OnClose / EndDialog，避免误触发 DefDlgProc 直接结束对话框。
        if (code == BN_CLICKED && (id == IDOK || id == IDCANCEL))
        {
            bHandled = TRUE;
            if (id == IDOK)
            {
                if (m_modal)
                    EndDialog(IDOK);
                else
                    ::DestroyWindow(m_hWnd);
            }
            else
            {
                OnClose();
            }
            return 0;
        }

        bHandled = FALSE;
        return 0;
    }

    LRESULT Dialog::OnCloseMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        OnClose();
        return 0;
    }

    LRESULT Dialog::OnDestroyMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;
        m_destroyed = true;
        // 非模态对象可以被复用（关闭后再次 Create）：窗口重建后需要重新注册
        // WM_MOUSELEAVE 跟踪，否则新窗口里的 hover 在鼠标移出时不会复位。
        m_trackingMouseLeave = false;
        m_host.HandleDestroy();
        OnDestroy();
        return 0;
    }

    //====================================================================
    // 虚函数默认实现
    //====================================================================

    BOOL Dialog::OnInitDialog() { return TRUE; }

    void Dialog::OnSize(int, int) {}

    void Dialog::OnDestroy() {}

    BOOL Dialog::OnClose()
    {
        // 默认：模态 EndDialog(IDCANCEL)，非模态 DestroyWindow
        if (m_modal)
            EndDialog(IDCANCEL);
        else
            ::DestroyWindow(m_hWnd);
        return TRUE;
    }

} // namespace gui
