#pragma once

#include <atlbase.h>
#include <atlwin.h>
#include <string>
#include "gui/Core/CompositionHost.h"
#include "gui/Core/Panel.h"

namespace gui
{
	/// 顶级窗口封装（基于 WTL CWindowImpl）。
	///
	/// 纯窗口管理：Create / Show / Destroy / 尺寸变化 / 生命周期回调。
	/// 消息循环与多窗口退出策略由 App 统一负责。
	/// 渲染管线（Direct2D / Composition / GDI+）不绑定；通过虚函数钩子留扩展点，
	/// 子类 override OnCreate / OnSize / OnDestroy 即可；
	/// 鼠标 / 键盘 / 焦点 / 定时器等输入事件通过 MouseMove() 等返回的 event 订阅。
	///
	/// 禁止复制/移动：WTL 的 thunk 结构绑死 this 指针，对象不可挪动。
	class Window final : private ATL::CWindowImpl<Window>
	{
		// DECLARE_WND_CLASS_EX 生成的 GetWndClassInfo 位于 protected 区，
		// CWindowImpl<Window> 模板基类需要访问它。加 friend 放行。
		friend class ATL::CWindowImpl<Window>;

	public:
		Window(const wchar_t* title = L"my_gui Window",
			HWND parent = nullptr,
			DWORD style = WS_OVERLAPPEDWINDOW,
			bool countTowardQuit = true);
		virtual ~Window();

		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;

		winrt::Windows::UI::Composition::SpriteVisual GetRootVisual() const
		{
			return m_host.m_rootVisual;
		}

		/// 显示（默认 SW_SHOW）。必须 Create 成功后调用。
		void Show(int nCmdShow = SW_SHOW);

		/// 隐藏。
		void Hide();

		void Close();

		void Minimize();

		void Maximize();

		void Restore();

		/// 设置客户区尺寸，参数为 DIP。
		void SetSize(float w, float h);

		void SetPosition(int x, int y);

		void SetCenter();

		/// 设置客户区最小尺寸，参数为 DIP。
		void SetMinSize(float w, float h);

		/// 开启 / 关闭窗口的 Acrylic（亚克力）背景。
		///   * Win11 22H2+：交给 DWM 的系统背景（DWMSBT_TRANSIENTWINDOW），系统负责模糊 + 色调；
		///   * 更早系统：退回 Composition 的 HostBackdropBrush（采样窗口背后的内容）+ 浅色色调层。
		/// 开启后客户区必须保持半透明（根面板别铺不透明底色），否则看不到背后的模糊。
		void Acrylic(bool enable = true);
		bool IsAcrylic() const noexcept { return m_acrylic; }

		/// 销毁窗口。消息循环退出时也会自动调到。
		void Destroy();

		UINT GetDpi();

		double GetScale() const noexcept;

		bool IsValid() const noexcept { return m_hWnd != nullptr; }
		HWND Handle() const noexcept { return m_hWnd; }
		const std::wstring& Title() const noexcept { return m_title; }

		/// 根面板：所有控件都挂在它下面。Create 之前为 nullptr。
		Panel* RootPanel() const noexcept { return m_host.RootPanel(); }

		/// 覆盖层（popup / tooltip 的挂载点），与根面板平级。Create 之前为 nullptr。
		Panel* OverlayPanel() const noexcept { return m_host.OverlayPanel(); }

		//=============== 事件订阅 ===============
		// 每个事件是一对重载：传回调返回 token，传 token 注销。
		//   winrt::event_token token = wnd.MouseMove([](POINT p) { /* 客户端坐标 */ });
		//   wnd.MouseMove(token);       // 注销（窗口销毁前务必调，否则回调持有悬空对象）
		// 事件只在创建窗口的线程上触发（消息循环所在线程），回调里不要做阻塞操作。

		/// 鼠标移动，参数为客户端坐标。
		winrt::event_token MouseMove(winrt::delegate<POINT> e);
		void MouseMove(winrt::event_token token);

		/// 鼠标按下 / 抬起。第二参数为 true 表示右键（当前只区分左、右两键）。
		winrt::event_token MouseDown(winrt::delegate<POINT, bool> e);
		void MouseDown(winrt::event_token token);
		winrt::event_token MouseUp(winrt::delegate<POINT, bool> e);
		void MouseUp(winrt::event_token token);

		/// 滚轮。POINT 为客户端坐标，float 为滚动刻度（向上为正，一格 = 1.0f）。
		winrt::event_token MouseWheel(winrt::delegate<POINT, float> e);
		void MouseWheel(winrt::event_token token);

		/// WM_SETCURSOR（仅客户区）。参数指向的 bool 置 true 表示回调已自行设置光标。
		winrt::event_token Cursor(winrt::delegate<bool*> e);
		void Cursor(winrt::event_token token);

		/// 键盘按下 / 抬起，参数为虚拟键码（VK_*）。不吞消息，系统默认处理照常进行。
		winrt::event_token KeyDown(winrt::delegate<UINT> e);
		void KeyDown(winrt::event_token token);
		winrt::event_token KeyUp(winrt::delegate<UINT> e);
		void KeyUp(winrt::event_token token);

		/// 字符输入，参数为经键盘布局 / IME 转换后的字符码；码点 > 0xFFFF 需自行拼代理对。
		winrt::event_token CharInput(winrt::delegate<UINT> e);
		void CharInput(winrt::event_token token);

		/// 输入法开始组字（WM_IME_STARTCOMPOSITION），应在此时把候选框摆到光标附近。
		winrt::event_token ImeStart(winrt::delegate<> e);
		void ImeStart(winrt::event_token token);

		/// 窗口获得 / 失去焦点。
		winrt::event_token Focus(winrt::delegate<> e);
		void Focus(winrt::event_token token);
		winrt::event_token Blur(winrt::delegate<> e);
		void Blur(winrt::event_token token);

		/// 定时器，参数为 WM_TIMER 的定时器 ID。
		winrt::event_token Timer(winrt::delegate<UINT> e);
		void Timer(winrt::event_token token);

		/// 客户区尺寸变化。
		winrt::event_token SizeChanged(winrt::delegate<UINT, UINT> e);
		void SizeChanged(winrt::event_token token);

		/// DPI 变化（跨不同缩放比例的显示器拖动）。默认仍按系统建议尺寸调整窗口。
		winrt::event_token DpiChanged(winrt::delegate<> e);
		void DpiChanged(winrt::event_token token);

		/// 窗口销毁。此时句柄仍有效，但已收不到后续消息。
		winrt::event_token Destroyed(winrt::delegate<> e);
		void Destroyed(winrt::event_token token);

		/// 最大化 / 最小化 / 从最大化或最小化恢复。
		winrt::event_token Maximized(winrt::delegate<> e);
		void Maximized(winrt::event_token token);
		winrt::event_token Minimized(winrt::delegate<> e);
		void Minimized(winrt::event_token token);
		winrt::event_token Restored(winrt::delegate<> e);
		void Restored(winrt::event_token token);

		/// 窗口位置变化（WM_MOVE）。
		winrt::event_token Moved(winrt::delegate<> e);
		void Moved(winrt::event_token token);

		//=============== WTL 消息映射 & 分发 ===============

		// 类名固定（编译期常量，WTL RegisterClass 内部需要稳定指针）
		DECLARE_WND_CLASS_EX(L"MyGuiWindow", CS_HREDRAW | CS_VREDRAW, COLOR_WINDOW)

		BEGIN_MSG_MAP(Window)
			MESSAGE_HANDLER(WM_CREATE, OnCreateMsg)
			MESSAGE_HANDLER(WM_SIZE, OnSizeMsg)
			MESSAGE_HANDLER(WM_MOVE, OnMoveMsg)
			MESSAGE_HANDLER(WM_GETMINMAXINFO, OnGetMinMaxInfoMsg)
			MESSAGE_HANDLER(WM_DESTROY, OnDestroyMsg)
			MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkGndMsg)
			MESSAGE_HANDLER(WM_PAINT, OnPaintMsg)
			MESSAGE_HANDLER(WM_MOUSEMOVE, OnMouseMoveMsg)
			MESSAGE_HANDLER(WM_MOUSELEAVE, OnMouseLeaveMsg)
			MESSAGE_HANDLER(WM_CAPTURECHANGED, OnCaptureChangedMsg)
			MESSAGE_HANDLER(WM_LBUTTONDOWN, OnMouseDownMsg)
			MESSAGE_HANDLER(WM_RBUTTONDOWN, OnMouseDownMsg)
			MESSAGE_HANDLER(WM_LBUTTONUP, OnMouseUpMsg)
			MESSAGE_HANDLER(WM_RBUTTONUP, OnMouseUpMsg)
			MESSAGE_HANDLER(WM_MOUSEWHEEL, OnMouseWheelMsg)
			MESSAGE_HANDLER(WM_SETCURSOR, OnSetCursorMsg)
			MESSAGE_HANDLER(WM_KEYDOWN, OnKeyDownMsg)
			MESSAGE_HANDLER(WM_KEYUP, OnKeyUpMsg)
			MESSAGE_HANDLER(WM_SYSKEYDOWN, OnSysKeyDownMsg)
			MESSAGE_HANDLER(WM_SYSKEYUP, OnSysKeyUpMsg)
			MESSAGE_HANDLER(WM_CHAR, OnCharMsg)
			MESSAGE_HANDLER(WM_IME_STARTCOMPOSITION, OnImeStartMsg)
			MESSAGE_HANDLER(WM_SETFOCUS, OnFocusMsg)
			MESSAGE_HANDLER(WM_KILLFOCUS, OnBlurMsg)
			MESSAGE_HANDLER(WM_TIMER, OnTimerMsg)
			MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChangedMsg)
		END_MSG_MAP()

	protected:
		//=============== 虚函数钩子（子类 override）===============

		virtual void OnCreate();
		virtual void OnSize(UINT w, UINT h);
		virtual void OnDestroy();

		LRESULT OnCreateMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnSizeMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMoveMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnGetMinMaxInfoMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnDestroyMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnEraseBkGndMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnPaintMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMouseMoveMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMouseLeaveMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnCaptureChangedMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMouseDownMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMouseUpMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnMouseWheelMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnSetCursorMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnKeyDownMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnKeyUpMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnSysKeyDownMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnSysKeyUpMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnCharMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnImeStartMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnFocusMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnBlurMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnTimerMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);
		LRESULT OnDpiChangedMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled);

	private:
		std::wstring m_title;
		DWORD m_style;
		bool m_destroyed = false;
		/// 是否计入 App 的顶级窗口计数（关闭它时驱动消息循环退出）。
		/// 调试检视窗口等辅助窗口传 false：关闭不退出、也不阻塞其它窗口关闭后的退出。
		bool m_countTowardQuit = true;
		/// 已向系统注册 WM_MOUSELEAVE 跟踪（每次离开后需要重新注册）
		bool m_trackingMouseLeave = false;

		Size m_minSize{ 0.0f, 0.0f };      ///< setMinSize 记录的客户区最小尺寸（0 = 不限制）
		bool m_acrylic = false;

		UINT m_dpi = 96;

		/// 渲染 + 布局 + 指针输入的公共实现（与 Dialog 共享）
		CompositionHost m_host;


		winrt::event<winrt::delegate<POINT>> onMouseMove;
		winrt::event<winrt::delegate<POINT, bool>> onMouseDown;
		winrt::event<winrt::delegate<POINT, bool>> onMouseUp;
		winrt::event<winrt::delegate<POINT, float>> onMouseWheel;
		winrt::event<winrt::delegate<bool*>> onCursor;
		winrt::event<winrt::delegate<UINT>> onKeyDown;
		winrt::event<winrt::delegate<UINT>> onKeyUp;
		// WM_CHAR：参数是字符码（已经过键盘布局与 IME 转换），文本输入取字符要用它而不是 onKeyDown。
		// 码点 > 0xFFFF 时需要使用者自己拼代理对。
		winrt::event<winrt::delegate<UINT>> onChar;
		// WM_IME_STARTCOMPOSITION：输入法开始组字。订阅者应在此把候选框摆到光标附近。
		winrt::event<winrt::delegate<>> onIME;
		// WM_SETFOCUS / WM_KILLFOCUS：窗口级焦点。控件自身的焦点态由控件维护，
		// 窗口失焦时通常要让控件一并失焦（否则光标会在没焦点的窗口里继续闪）。
		winrt::event<winrt::delegate<>> onFocus;
		winrt::event<winrt::delegate<>> onBlur;
		winrt::event<winrt::delegate<UINT>> onTimer;
		winrt::event<winrt::delegate<UINT, UINT>> onSizeChanged;
		winrt::event<winrt::delegate<>> onDpiChanged;
		winrt::event<winrt::delegate<>> onDestroy;
		winrt::event<winrt::delegate<>> onMaximize;
		winrt::event<winrt::delegate<>> onMinimize;
		winrt::event<winrt::delegate<>> onRestore;
		winrt::event<winrt::delegate<>> onMoved;
	};
} // namespace gui
