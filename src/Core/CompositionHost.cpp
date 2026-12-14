#include <windowsx.h>
#include "gui/Core/CompositionHost.h"
#include "gui/Core/Control.h"
#include "gui/Core/App.h"
#include "gui/Core/Panel.h"
#include <windows.ui.composition.interop.h>
#include "gui/Rendering/D2D.h"
#include "gui/Util/Util.h"
#include <cmath>

namespace gui
{
	//====================================================================
	// 构造 / 析构
	//====================================================================

	CompositionHost::CompositionHost() = default;
	CompositionHost::~CompositionHost()
	{
		m_panel = nullptr;
	}

	Panel* CompositionHost::RootPanel() const noexcept
	{
		return m_panel.get();
	}

	//====================================================================
	// Composition 管线初始化
	//====================================================================

	void CompositionHost::InitComposition(HWND hwnd)
	{
		m_hwnd = hwnd;

		if (!m_compositor)
		{
			m_compositor = winrt::Windows::UI::Composition::Compositor();
		}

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
			m_dpi = GetDpiForWindow(m_hwnd);
			break;
		}

		auto interop = m_compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
		auto r = reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(
			winrt::put_abi(m_winTarget));
		interop->CreateDesktopWindowTarget(hwnd, false, r);

		RECT rc{};
		::GetClientRect(hwnd, &rc);
		m_clientSize = Size{ static_cast<float>(rc.right - rc.left),
							 static_cast<float>(rc.bottom - rc.top) };

		m_rootVisual = m_compositor.CreateSpriteVisual();
		m_rootVisual.RelativeSizeAdjustment({ 1.0f, 1.0f });
		m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
		m_winTarget.Root(m_rootVisual);

		// 背景层：默认铺不透明白，垫在根 Panel 之下（无 Acrylic 时的窗口底色）。
		// 开启 Acrylic 后由 SetBackdrop 换成 HostBackdropBrush + 色调，或保持透明交给 DWM。
		m_backdropTint = m_compositor.CreateSpriteVisual();
		m_backdropTint.RelativeSizeAdjustment({ 1.0f, 1.0f });
		m_backdropTint.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0xCC, 0xF3, 0xF3, 0xF3 }));
		m_backdropTint.IsVisible(false);
		// 先插色调、再插底色：InsertAtBottom 插到索引 0，最终顺序为 [底色, 色调, 内容...]
		m_rootVisual.Children().InsertAtBottom(m_backdropTint);

		m_panel = std::make_shared<Panel>();
		m_panel->Name(L"RootPanel");
		// 根面板等价于旧 FrameLayout：子元素共享整块客户区并叠加
		m_panel->Overlay(true);
		m_panel->Attach(this, m_rootVisual); // 把本 host（UiHost）传给 Panel，子元素沿 Panel 拿到同一 host

		RequestLayout();
		RequestRender();
	}

	void CompositionHost::SetBackdrop(bool acrylic, bool systemAcrylic)
	{
		if (!m_rootVisual)
		{
			return;
		}
		m_acrylic = acrylic;
		m_systemAcrylic = systemAcrylic;

		if (!acrylic)
		{
			// 恢复默认的不透明白底
			m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
			m_backdropTint.IsVisible(false);
			return;
		}

		if (systemAcrylic)
		{
			// DWM 系统背景已经在窗口后面做模糊和色调，这层保持透明避免叠两层
			m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0x00, 0x00, 0x00, 0x00 }));
			m_backdropTint.IsVisible(false);
			return;
		}

		// Win10 回退：HostBackdropBrush 采样窗口背后的内容做模糊，再盖一层浅色色调
		m_rootVisual.Brush(m_compositor.CreateHostBackdropBrush());
		m_backdropTint.IsVisible(true);
	}

	//====================================================================
	// UiHost：控件请求下一帧
	//====================================================================

	void CompositionHost::RequestLayout()
	{
		m_layoutDirty = true;
		ScheduleFrame();
	}

	void CompositionHost::RequestRender()
	{
		m_renderDirty = true;
		ScheduleFrame();
	}

	Point CompositionHost::ClientToScreen(Point point) const noexcept
	{
		// 控件根坐标是 DIP，Win32 ClientToScreen 的输入/输出均为物理像素
		const float scale = GetDpiScale();
		POINT pt{ static_cast<LONG>(std::lround(point.X * scale)),
			static_cast<LONG>(std::lround(point.Y * scale)) };
		if (m_hwnd)
		{
			::ClientToScreen(m_hwnd, &pt);
		}
		return Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
	}

	//====================================================================
	// UiHost：周期定时器（自走时控件用）
	//====================================================================

	uintptr_t CompositionHost::RegisterTimer(uint32_t intervalMs, std::function<void()> callback)
	{
		if (!m_hwnd || intervalMs == 0 || !callback)
		{
			return 0;
		}
		const uintptr_t id = m_nextTimerId++;
		m_timers.emplace(id, std::move(callback));
		if (::SetTimer(m_hwnd, static_cast<UINT_PTR>(id), intervalMs, nullptr) == 0)
		{
			m_timers.erase(id);
			return 0;
		}
		return id;
	}

	void CompositionHost::UnregisterTimer(uintptr_t id)
	{
		if (!m_hwnd || id == 0)
		{
			return;
		}
		::KillTimer(m_hwnd, static_cast<UINT_PTR>(id));
		m_timers.erase(id);
	}

	bool CompositionHost::HandleTimer(uintptr_t id)
	{
		const auto it = m_timers.find(id);
		if (it == m_timers.end())
		{
			return false;
		}

		// 先拷贝再调用：回调里可能注销自己的定时器，
		// 直接调用会在 std::function 执行期间 erase 掉它自己（UB）。
		const std::function<void()> callback = it->second;
		callback();
		return true;
	}

	//====================================================================
	// UiHost：键盘目标登记
	//====================================================================

	void CompositionHost::OnControlDetached(Control& control)
	{
		// 宿主的这些目标都是裸指针：目标可能就在被摘下的子树里
		// （虚拟列表回收滚出视口的行时，悬停 / 按下 / 键盘目标会被一起摘掉并销毁）
		const auto inside = [&control](Control* target)
		{
			for (Control* c = target; c != nullptr; c = c->Parent())
			{
				if (c == &control)
				{
					return true;
				}
			}
			return false;
		};

		if (inside(m_hoverTarget))
		{
			m_hoverTarget = nullptr;
		}

		if (inside(m_pointerTarget))
		{
			m_pointerTarget = nullptr;
			// 按下目标没了：一并释放指针捕获，避免后续抬起被派发给无关控件
			if (m_hwnd && ::GetCapture() == m_hwnd)
			{
				::ReleaseCapture();
			}
		}

		if (inside(m_keyboardTarget))
		{
			m_keyboardTarget = nullptr;
		}

		if (inside(m_debugHighlightTarget))
		{
			m_debugHighlightTarget = nullptr;
		}
	}

	void CompositionHost::SetKeyboardTarget(Control* ctl)
	{
		if (m_keyboardTarget == ctl) return;

		// 先把指针摘下来，再通知旧目标失焦：
		// 旧控件在失焦处理里会反过来调 SetKeyboardTarget(nullptr)（TextBox::Blur 就是这样），
		// 若此时 m_keyboardTarget 仍指向它，就会递归回到这里。
		Control* old = m_keyboardTarget;
		m_keyboardTarget = nullptr;
		if (old)
		{
			// 焦点视觉、光标、选区都由控件自己在 OnHostBlur 里清理。
			old->OnHostBlur();
		}

		m_keyboardTarget = ctl;
	}

	void CompositionHost::ScheduleFrame()
	{
		// 本帧已排队就直接返回，天然合并重复请求
		if (m_frameScheduled)
		{
			return;
		}
		m_frameScheduled = true;
		// 标记整个客户区无效并请求重绘；FALSE = 不擦背景（避免 GDI 擦除与 Composition 合成竞争闪烁）
		::InvalidateRect(m_hwnd, nullptr, FALSE);
	}

	void CompositionHost::RunFrame()
	{
		if (!m_panel || !m_rootVisual)
		{
			return;
		}

		// 布局回调里控件可能再次 RequestLayout，那次请求排到下一帧，避免本帧递归
		if (m_inFrame)
		{
			return;
		}
		m_inFrame = true;

		const bool needLayout = m_layoutDirty;


		if (needLayout)
		{
			// Win32 客户区尺寸是物理像素，进入布局前统一转换为 DIP
			const auto clientSizeDip = PhysicalToLogicalMap(m_clientSize);

			// 全局 Yoga：一次求解整棵树，再把结果写回每个控件的 m_bounds
			// 根节点锁定为窗口客户区，Yoga 一次求解整棵树
			YGNodeStyleSetWidth(m_panel->m_yogaNode, clientSizeDip.Width);
			YGNodeStyleSetHeight(m_panel->m_yogaNode, clientSizeDip.Height);

			// 布局前先序（父 → 子）把每个控件的状态落成派生 Yoga 样式，
			// 让容器的 flex 方向 / 滚动容器的 overflow 等在求解前就位
			m_panel->VisitTree([](Control& control) { control.OnPrepareLayout(); });

			YGNodeCalculateLayout(m_panel->m_yogaNode, clientSizeDip.Width, clientSizeDip.Height, YGDirectionLTR);

			// 先清脏标再落盘：ApplyLayout 里控件可能再次 RequestLayout（例如按新尺寸夹紧后
			// 改写子项尺寸），这次请求要保留下来排到下一帧，而不是被本帧末尾覆盖掉
			m_layoutDirty = false;

			m_panel->ApplyLayout();

			// 布局落盘后几何已变（含本帧新挂载的子控件），本帧必须重画：
			// 只请求了布局、没请求渲染的那一帧（例如控件在 OnLayoutApplied 里挂载新子元素）
			// 否则会漏掉这些子控件的首次绘制
			m_renderDirty = true;

			//test
			//Util::PrintYogaTree(m_panel->m_yogaNode, L"布局结果");
		}

		// Render pass：每个控件自己的 IsRenderDirty 决定是否重画 D2D surface
		if (m_renderDirty)
		{
			m_panel->Render();
			m_renderDirty = false;
		}

		m_inFrame = false;
	}

	int CompositionHost::PhysicalToLogicalMap(int value) const noexcept
	{
		// 物理像素 → DIP：布局统一 DIP，消息里的物理坐标要换算后再参与命中/布局
		return static_cast<int>(std::lround(value * 96.0 / static_cast<double>(m_dpi)));
	}

	float CompositionHost::PhysicalToLogicalMap(float value) const noexcept
	{
		return value * (96.0f / static_cast<float>(m_dpi));
	}

	Point CompositionHost::PhysicalToLogicalMap(Point value) const noexcept
	{
		return Point{ PhysicalToLogicalMap(value.X), PhysicalToLogicalMap(value.Y) };
	}

	Size CompositionHost::PhysicalToLogicalMap(Size value) const noexcept
	{
		return Size{ PhysicalToLogicalMap(value.Width), PhysicalToLogicalMap(value.Height) };
	}

	//====================================================================
	// 消息侧公共处理
	//====================================================================

	void CompositionHost::HandleSize(int w, int h)
	{
		// 记下新客户区大小：下一帧的 Measure/Arrange 会用这个尺寸
		m_clientSize = Size{ static_cast<float>(w), static_cast<float>(h) };
		// 客户区尺寸变了：布局要重跑，D2D 自绘内容也要按新尺寸重画
		m_layoutDirty = true;
		RequestRender();
	}

	LRESULT CompositionHost::HandleEraseBkgnd()
	{
		// Composition 窗口背景由 DWM 合成，不需要 GDI 擦除。
		// 返回非零告诉系统"背景已擦好"，避免默认用 COLOR_WINDOW 擦掉可见内容导致闪烁
		return 1;
	}

	void CompositionHost::HandlePaint()
	{
		// Composition 渲染不走 GDI，但必须消费 WM_PAINT：
		// BeginPaint 会把无效区域校验掉，否则系统下次消息循环还会再发 WM_PAINT。
		PAINTSTRUCT ps{};
		::BeginPaint(m_hwnd, &ps);

		m_frameScheduled = false;
		RunFrame();

		::EndPaint(m_hwnd, &ps);
	}

	void CompositionHost::HandleDestroy()
	{
		for (const auto& kv : m_timers)
		{
			::KillTimer(m_hwnd, static_cast<UINT_PTR>(kv.first));
		}
		m_panel->Detach();
		m_timers.clear();
		m_pointerTarget = nullptr;
		m_hoverTarget = nullptr;
		m_keyboardTarget = nullptr;
		m_debugHighlightTarget = nullptr;
	}

	//====================================================================
	// 键盘 / IME / 窗口焦点
	//====================================================================

	void CompositionHost::HandleKeyDown(UINT vk)
	{
		if (vk == VK_MENU)
		{
			UpdateDebugHighlight(m_hoverTarget);
		}

		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnKeyDown(vk);
		}
	}

	void CompositionHost::HandleKeyUp(UINT vk)
	{
		if (vk == VK_MENU)
		{
			UpdateDebugHighlight(m_hoverTarget);
		}
	}

	void CompositionHost::UpdateDebugHighlight(Control* candidate)
	{
		Control* target = nullptr;
		if (App::Get().DebugHighlightEnabled() && candidate &&
			(::GetAsyncKeyState(VK_MENU) & 0x8000) != 0)
		{
			target = candidate;
		}
		if (target == m_debugHighlightTarget)
		{
			return;
		}
		m_debugHighlightTarget = target;

		// 高亮的点亮 / 熄灭统一由 App 负责（悬浮优先，其次树选中项），
		// App 同时刷新调试检视窗口的属性文本（target 为空时保留上次显示）。
		App::Get().UpdateDebugHighlightTarget(target);
	}

	void CompositionHost::HandleCharInput(UINT code)
	{
		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnChar(code);
		}
	}

	void CompositionHost::HandleImeStart()
	{
		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnImeStart();
		}
	}

	void CompositionHost::HandleHostBlur()
	{
		// 窗口失焦时键盘目标一并失焦 —— 让它清光标 / 关闪烁。
		// 先解绑再通知，避免控件失焦处理里回调 SetKeyboardTarget(nullptr) 时重入。
		if (Control* target = m_keyboardTarget)
		{
			m_keyboardTarget = nullptr;
			target->OnHostBlur();
		}
	}

	//====================================================================
	// 指针输入分发
	//====================================================================

	void CompositionHost::HandleMouseMove(WPARAM wParam, LPARAM lParam)
	{
		if (!m_panel) return;

		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = (wParam & MK_LBUTTON) != 0;
		args.IsRightButtonPressed = (wParam & MK_RBUTTON) != 0;

		// 命中测试得到当前指针下的控件（未按下时的分发目标）
		Control* hit = m_panel->HitTest(args.PositionInRoot);
		UpdateDebugHighlight(hit);

		// 悬停目标变化：旧目标不再被悬停，给它补发一次 move（本地坐标落在界外 → 它会退出 hover 态）。
		// 若旧目标正是按下捕获目标，则不单独补发——下面统一派发给捕获目标即可，避免重复。
		if (hit != m_hoverTarget)
		{
			if (m_hoverTarget && m_hoverTarget != m_pointerTarget)
			{
				m_hoverTarget->RaisePointerMoved(args);
			}
			m_hoverTarget = hit;
		}

		// 派发到指针下的控件；按着键拖动期间固定发给按下目标（相当于指针捕获）
		Control* target = m_pointerTarget ? m_pointerTarget : hit;
		if (target)
		{
			target->RaisePointerMoved(args);
		}
	}

	void CompositionHost::HandleMouseLeave()
	{
		if (!m_panel)
		{
			return;
		}

		// 拖动（指针捕获）期间不动按下目标，只复位未被按住的悬停目标
		if (m_hoverTarget && m_hoverTarget != m_pointerTarget)
		{
			PointerArgs args{};
			args.PositionInRoot = Point{ -1.0e6f, -1.0e6f };
			m_hoverTarget->RaisePointerMoved(args);
		}
		m_hoverTarget = nullptr;
		UpdateDebugHighlight(nullptr);
	}

	bool CompositionHost::HandleSetCursor()
	{
		if (!m_panel)
		{
			return false;
		}

		// 拖动期间以按下目标为准：拖出分隔条热区后光标仍保持双向箭头，
		// 否则拖到面板上光标会在箭头与双向箭头之间来回跳
		Control* target = m_pointerTarget;
		Point root{};
		if (!target)
		{
			// 不用 m_hoverTarget：WM_SETCURSOR 先于 WM_MOUSEMOVE 到达，
			// hover 缓存还是上一个位置的控件，按当前光标位置即时命中才准确
			POINT pt{};
			::GetCursorPos(&pt);
			::ScreenToClient(m_hwnd, &pt);
			root = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
			target = m_panel->HitTest(root);
		}
		for (Control* c = target; c; c = c->Parent())
		{
			if (const HCURSOR cursor = c->CursorOverride(root))
			{
				::SetCursor(cursor);
				return true;
			}
		}
		return false;
	}

	void CompositionHost::HandleMouseDown(UINT uMsg, LPARAM lParam)
	{
		if (!m_panel) return;

		// 左键 / 右键共用本处理函数，按消息号区分（暂不区分中键）
		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONDOWN);

		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = !right;
		args.IsRightButtonPressed = right;

		m_pointerTarget = m_panel->HitTest(args.PositionInRoot);
		if (m_pointerTarget)
		{
			// 捕获鼠标：拖出窗口后仍能收到 move / up，避免拖动状态卡死
			if (m_hwnd)
			{
				::SetCapture(m_hwnd);
			}

			// 沿父链冒泡（与滚轮一致）：命中的子控件不处理时交给祖先，
			// 列表（VirtualListView）等容器才能感知落在项内容 / 项内控件上的按下
			for (Control* target = m_pointerTarget; target; target = target->Parent())
			{
				target->RaisePointerPressed(args);
				if (args.Handled)
				{
					break;
				}
			}
		}
	}

	void CompositionHost::HandleCaptureChanged()
	{
		if (!m_pointerTarget)
		{
			return;
		}

		// 捕获被系统收回：用界外坐标补一次抬起，取消子控件的按下 / 拖动状态
		PointerArgs args{};
		args.PositionInRoot = Point{ -1.0e6f, -1.0e6f };
		m_pointerTarget->RaisePointerReleased(args);
		m_pointerTarget = nullptr;
	}

	void CompositionHost::HandleMouseUp(UINT uMsg, LPARAM lParam)
	{
		if (!m_panel) return;

		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONUP);

		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = false;
		args.IsRightButtonPressed = false;

		// 有按下目标就发给它（拖出控件后也能收到抬起），否则按当前位置命中
		Control* target = m_pointerTarget ? m_pointerTarget
			: m_panel->HitTest(args.PositionInRoot);
		m_pointerTarget = nullptr;
		if (m_hwnd && ::GetCapture() == m_hwnd)
		{
			// 先清空按下目标再释放捕获，避免 WM_CAPTURECHANGED 重复发抬起
			::ReleaseCapture();
		}
		if (target)
		{
			target->RaisePointerReleased(args);
		}
	}

	void CompositionHost::HandleMouseWheel(WPARAM wParam, LPARAM lParam)
	{
		if (!m_panel) return;

		// 滚轮消息的坐标是屏幕坐标
		POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		::ScreenToClient(m_hwnd, &pt);

		PointerWheelArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.Delta = GET_WHEEL_DELTA_WPARAM(wParam);

		// 沿父链冒泡：命中的子控件不处理时交给祖先，ScrollView 等容器才能收到滚轮
		for (Control* target = m_panel->HitTest(args.PositionInRoot); target; target = target->Parent())
		{
			target->RaisePointerWheel(args);
			if (args.Handled)
			{
				break;
			}
		}
	}

	void CompositionHost::HandleDpiChanged(UINT dpi)
	{
		m_dpi = dpi;

		// 刷新整个控件树的渲染：DPI 变了，所有 D2D surface 都要按新 DPI 重画
		if (m_panel)
		{
			m_panel->VisitTree([](Control& control) {
				control.InvalidateRender();
				});
		}
	}

	float CompositionHost::GetDpiScale() const noexcept
	{
		return m_dpi / 96.0f;
	}

	UINT CompositionHost::LogicalToPhysicalMap(UINT value) const noexcept
	{
		return MulDiv(value, m_dpi, 96);
	}

} // namespace gui
