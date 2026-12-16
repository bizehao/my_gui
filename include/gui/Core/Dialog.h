#pragma once

#include <atlbase.h>
#include <atlwin.h>
#include <string>
#include <vector>

#include "gui/Core/CompositionHost.h"
#include "gui/Core/Panel.h"

namespace gui
{
    /// 对话框封装（基于 ATL CDialogImpl）。
    ///
    /// 与 gui::Window 对齐：不仅是原生对话框壳子，还接入 Composition 渲染管线、
    /// 根 Panel、布局/重绘帧循环和指针输入分发，因此可以直接承载 gui 控件并正常显示、交互。
    ///
    /// 用法与 Window 类似：
    ///   * DoModal(parent) —— 模态显示，阻塞直到 EndDialog；
    ///   * Create(parent) + Show() —— 非模态，由宿主自己跑消息循环；
    ///   * RootPanel() 拿到根面板，往里 AddChild 控件。
    ///
    /// 与 Window 一样转发鼠标滚轮、自定义光标、键盘 / 字符 / IME 和宿主失焦，
    /// 因此 Dialog 里的 TextBox 等输入控件可以正常输入；ESC / Enter 仍走对话框默认行为。
    ///
    /// 模板来源：纯代码构建最小 DLGTEMPLATE（不依赖 .rc 资源文件）。
    ///
    /// 禁止复制/移动：ATL thunk 绑死 this。
    class Dialog : private ATL::CDialogImpl<Dialog>
    {
        // CDialogImpl 内部模板基类访问 protected 的 thunk / 消息映射
        friend class ATL::CDialogImpl<Dialog>;
        friend class ATL::CDialogImplBaseT<ATL::CWindow>;

    public:
        /// @param title   对话框标题
        /// @param width   客户区宽（DIP）
        /// @param height  客户区高（DIP）
        Dialog(const wchar_t *title = L"my_gui Dialog",
               int width = 320, int height = 240);
        ~Dialog() override;

        Dialog(const Dialog &) = delete;
        Dialog &operator=(const Dialog &) = delete;

        //==== 模态 ====

        /// 模态显示（阻塞直到 EndDialog）。返回 EndDialog 的 nRetCode，
        /// 失败返回 -1。
        INT_PTR DoModal(HWND parent = nullptr, LPARAM initParam = 0);

        /// 结束模态对话框。nRetCode 作为 DoModal 的返回值。
        BOOL EndDialog(int nRetCode);

        //==== 非模态 ====

        /// 非模态创建（返回 HWND，需宿主自己跑消息循环）。
        HWND Create(HWND parent = nullptr, LPARAM initParam = 0);

        /// 销毁非模态对话框。
        BOOL Destroy();

        /// 显示（默认 SW_SHOW）。Create 成功后调用。
        void Show(int nCmdShow = SW_SHOW);

        /// 隐藏。
        void Hide();

        //==== 属性 ====

        bool IsValid() const noexcept { return m_hWnd != nullptr; }
        HWND Handle() const noexcept { return m_hWnd; }
        const std::wstring &Title() const noexcept { return m_title; }
        bool IsModal() const noexcept { return m_modal; }

        /// 当前 DPI（创建前为 96）。
        UINT GetDpi() const noexcept { return m_dpi; }
        /// 当前 DPI 缩放系数（dpi / 96）。
        double GetScale() const noexcept { return static_cast<double>(m_dpi) / 96.0; }

        /// 设置客户区尺寸，参数为 DIP。
        /// 尚未创建时改写下次 OnInitDialog 使用的初始尺寸。
        void SetSize(float w, float h);

        /// 设置窗口左上角位置（物理像素，与 Win32 一致）。
        void SetPosition(int x, int y);

        /// 居中：有父窗口时相对父窗口居中，否则居中于屏幕。
        void SetCenter();

        /// 开启 / 关闭对话框的 Acrylic（亚克力）背景，语义与 Window::Acrylic 一致。
        /// 开启后根面板不要铺不透明底色，否则看不到背后的模糊。
        void Acrylic(bool enable = true);
        bool IsAcrylic() const noexcept { return m_acrylic; }

        /// 根面板：所有控件挂在它下面。DoModal / Create 成功后才有效。
        Panel *RootPanel() const noexcept { return m_host.RootPanel(); }


    protected:
        //=============== 虚函数钩子（子类 override）===============

        /// 对话框初始化（对应 WM_INITDIALOG）。返回 TRUE 继续默认焦点，
        /// 返回 FALSE 阻止默认焦点。渲染管线在此之前已经建好。
        virtual BOOL OnInitDialog();

        /// 尺寸变化（对应 WM_SIZE）。w/h 为客户区物理像素。
        /// 默认实现标记根面板需要重新测量；子类 override 时应调用基类。
        virtual void OnSize(int w, int h);

        /// 销毁前（对应 WM_DESTROY）。
        virtual void OnDestroy();

        /// 关闭按钮（ESC / Alt+F4）默认 EndDialog(IDCANCEL)。
        /// 子类 override 可改行为。
        virtual BOOL OnClose();

        //=============== ATL 消息映射 & 分发 ===============

        BEGIN_MSG_MAP(Dialog)
            MESSAGE_HANDLER(WM_INITDIALOG,  OnInitDialogMsg)
            MESSAGE_HANDLER(WM_SIZE,        OnSizeMsg)
            MESSAGE_HANDLER(WM_DPICHANGED,  OnDpiChangedMsg)
            MESSAGE_HANDLER(WM_ERASEBKGND,  OnEraseBkGndMsg)
            MESSAGE_HANDLER(WM_PAINT,       OnPaintMsg)
            MESSAGE_HANDLER(WM_TIMER,       OnTimerMsg)
            MESSAGE_HANDLER(WM_MOUSEMOVE,   OnMouseMoveMsg)
            MESSAGE_HANDLER(WM_MOUSELEAVE,  OnMouseLeaveMsg)
            MESSAGE_HANDLER(WM_CAPTURECHANGED, OnCaptureChangedMsg)
            MESSAGE_HANDLER(WM_LBUTTONDOWN, OnMouseDownMsg)
            MESSAGE_HANDLER(WM_RBUTTONDOWN, OnMouseDownMsg)
            MESSAGE_HANDLER(WM_LBUTTONUP,   OnMouseUpMsg)
            MESSAGE_HANDLER(WM_RBUTTONUP,   OnMouseUpMsg)
            MESSAGE_HANDLER(WM_MOUSEWHEEL,  OnMouseWheelMsg)
            MESSAGE_HANDLER(WM_SETCURSOR,   OnSetCursorMsg)
            MESSAGE_HANDLER(WM_KEYDOWN,     OnKeyDownMsg)
            MESSAGE_HANDLER(WM_KEYUP,       OnKeyUpMsg)
            MESSAGE_HANDLER(WM_SYSKEYDOWN,  OnSysKeyDownMsg)
            MESSAGE_HANDLER(WM_SYSKEYUP,    OnSysKeyUpMsg)
            MESSAGE_HANDLER(WM_CHAR,        OnCharMsg)
            MESSAGE_HANDLER(WM_IME_STARTCOMPOSITION, OnImeStartMsg)
            MESSAGE_HANDLER(WM_ACTIVATE,    OnActivateMsg)
            MESSAGE_HANDLER(WM_KILLFOCUS,   OnKillFocusMsg)
            MESSAGE_HANDLER(WM_COMMAND,     OnCommandMsg)
            MESSAGE_HANDLER(WM_CLOSE,       OnCloseMsg)
            MESSAGE_HANDLER(WM_DESTROY,     OnDestroyMsg)
        END_MSG_MAP()

        LRESULT OnInitDialogMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnSizeMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled);
        LRESULT OnDpiChangedMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled);
        LRESULT OnEraseBkGndMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnPaintMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnTimerMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnMouseMoveMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled);
        LRESULT OnMouseLeaveMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnCaptureChangedMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnMouseDownMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled);
        LRESULT OnMouseUpMsg(UINT uMsg, WPARAM, LPARAM lParam, BOOL &bHandled);
        LRESULT OnMouseWheelMsg(UINT, WPARAM wParam, LPARAM lParam, BOOL &bHandled);
        LRESULT OnSetCursorMsg(UINT, WPARAM, LPARAM lParam, BOOL &bHandled);
        LRESULT OnKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnSysKeyDownMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnSysKeyUpMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnCharMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnImeStartMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnActivateMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnKillFocusMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnCommandMsg(UINT, WPARAM wParam, LPARAM, BOOL &bHandled);
        LRESULT OnCloseMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);
        LRESULT OnDestroyMsg(UINT, WPARAM, LPARAM, BOOL &bHandled);

    private:
        // 构建内存 DLGTEMPLATE（不含子控件，空对话框）
        std::vector<BYTE> BuildDialogTemplate() const;

        std::wstring m_title;
        int m_width;
        int m_height;
        bool m_modal = false;    // 当前是否处于模态
        /// 模态循环的返回值（EndDialog 写入，DoModal 返回）
        INT_PTR m_modalResult = 0;
        bool m_destroyed = false;
        /// 已向系统注册 WM_MOUSELEAVE 跟踪（每次离开后需要重新注册）
        bool m_trackingMouseLeave = false;

        UINT m_dpi = 96;
        bool m_acrylic = false;

        /// 渲染 + 布局 + 指针输入的公共实现（与 Window 共享）
        CompositionHost m_host;
    };
} // namespace gui
