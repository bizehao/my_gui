#include "gui/Core/Dialog.h"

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
        tmpl.dwExtendedStyle = 0;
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

        // thunk 初始化（CDialogImpl::DoModal 里会做，这里自己调）
        BOOL ok = this->m_thunk.Init(nullptr, nullptr);
        if (!ok)
        {
            ::SetLastError(ERROR_OUTOFMEMORY);
            return -1;
        }
        _AtlWinModule.AddCreateWndData(&this->m_thunk.cd, this);

        m_modal = true;
        auto tmpl = BuildDialogTemplate();

        INT_PTR ret = ::DialogBoxIndirectParamW(
            _AtlBaseModule.GetResourceInstance(),
            reinterpret_cast<LPCDLGTEMPLATEW>(tmpl.data()),
            parent,
            (DLGPROC)&Dialog::StartDialogProc,
            initParam);

        m_modal = false;
        return ret;
    }

    BOOL Dialog::EndDialog(int nRetCode)
    {
        if (!m_hWnd || !m_modal) return FALSE;
        return ::EndDialog(m_hWnd, nRetCode);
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

    //====================================================================
    // 消息分发 → 虚函数钩子 / 渲染帧 / 指针输入
    //====================================================================

    LRESULT Dialog::OnInitDialogMsg(UINT, WPARAM, LPARAM, BOOL &bHandled)
    {
        bHandled = TRUE;

        // 构造参数是 DIP 客户区尺寸；系统窗口尺寸使用物理像素，并包含非客户区边框
        const UINT dpi = ::GetDpiForWindow(m_hWnd);
        RECT rc{ 0, 0, MulDiv(m_width, dpi, 96), MulDiv(m_height, dpi, 96) };
        ::AdjustWindowRectExForDpi(&rc, GetStyle(), FALSE, GetExStyle(), dpi);
        SetWindowPos(nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        // 建立 Composition 渲染管线 + 根 Panel，然后请求首帧
        m_host.InitComposition(m_hWnd);

        return OnInitDialog() ? TRUE : FALSE;
    }

    LRESULT Dialog::OnSizeMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const UINT w = LOWORD(lParam);
        const UINT h = HIWORD(lParam);

        // 更新客户区尺寸并请求重绘（根面板的 measure 脏标由 OnSize 钩子负责）
        m_host.HandleSize(static_cast<int>(w), static_cast<int>(h));

        OnSize(static_cast<int>(w), static_cast<int>(h));

        return 0;
    }

    LRESULT Dialog::OnDpiChangedMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled)
    {
        bHandled = TRUE;
        const UINT dpi = HIWORD(wParam);
        const auto *suggested = reinterpret_cast<const RECT *>(lParam);

        // 按系统建议调整物理窗口矩形；WM_SIZE 会同步新的客户区尺寸
        SetWindowPos(nullptr, suggested->left, suggested->top,
                     suggested->right - suggested->left, suggested->bottom - suggested->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);

        // 更新根视觉缩放，并按新 DPI 重跑布局、以物理像素重画所有 surface
        m_host.HandleDpiChanged(dpi);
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
        m_host.HandleDestroy();
        OnDestroy();
        return 0;
    }

    //====================================================================
    // 虚函数默认实现
    //====================================================================

    BOOL Dialog::OnInitDialog() { return TRUE; }

    void Dialog::OnSize(int, int)
    {
        // WM_SIZE → 根面板 MeasureDirty（客户区变了，所有子元素 finalRect 可能变）
        if (auto *p = m_host.RootPanel())
        {
            p->InvalidateMeasure();
        }
    }

    void Dialog::OnDestroy() {}

    BOOL Dialog::OnClose()
    {
        // 默认：模态 EndDialog(IDCANCEL)，非模态 DestroyWindow
        if (m_modal)
            ::EndDialog(m_hWnd, IDCANCEL);
        else
            ::DestroyWindow(m_hWnd);
        return TRUE;
    }

} // namespace gui
