#include "gui/Core/CompositionHost.h"

#include "gui/Core/Control.h"
#include "gui/Core/Panel.h"
#include "gui/Layout/FrameLayout.h"

#include <windowsx.h>
#include <windows.ui.composition.interop.h>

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

    Panel *CompositionHost::RootPanel() const noexcept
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

        auto interop = m_compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
        auto r = reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget **>(
            winrt::put_abi(m_winTarget));
        interop->CreateDesktopWindowTarget(hwnd, false, r);

        RECT rc{};
        ::GetClientRect(hwnd, &rc);
        m_clientSize = Size{ static_cast<float>(rc.right - rc.left),
                             static_cast<float>(rc.bottom - rc.top) };

        m_visual_root = m_compositor.CreateContainerVisual();
        m_visual_root.RelativeSizeAdjustment({ 1.0f, 1.0f });
        m_winTarget.Root(m_visual_root);

        // 背景层：默认铺不透明白，垫在根 Panel 之下（无 Acrylic 时的窗口底色）。
        // 开启 Acrylic 后由 SetBackdrop 换成 HostBackdropBrush + 色调，或保持透明交给 DWM。
        m_backdrop = m_compositor.CreateSpriteVisual();
        m_backdrop.RelativeSizeAdjustment({ 1.0f, 1.0f });
        m_backdrop.Brush(m_compositor.CreateColorBrush(
            winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
        m_backdropTint = m_compositor.CreateSpriteVisual();
        m_backdropTint.RelativeSizeAdjustment({ 1.0f, 1.0f });
        m_backdropTint.IsVisible(false);
        // 先插色调、再插底色：InsertAtBottom 插到索引 0，最终顺序为 [底色, 色调, 内容...]
        m_visual_root.Children().InsertAtBottom(m_backdropTint);
        m_visual_root.Children().InsertAtBottom(m_backdrop);

        m_panel = std::make_shared<Panel>();
		m_panel->Name(L"RootPanel");
        m_panel->Layout(std::make_shared<FrameLayout>());
        m_panel->Attach(this, m_visual_root); // 把本 host（UiHost）传给 Panel，子元素沿 Panel 拿到同一 host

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

        RequestLayout();
        RequestRender();
    }

    void CompositionHost::SetBackdrop(bool acrylic, bool systemAcrylic)
    {
        if (!m_backdrop || !m_compositor)
        {
            return;
        }
        m_acrylic = acrylic;
        m_systemAcrylic = systemAcrylic;

        if (!acrylic)
        {
            // 恢复默认的不透明白底
            m_backdrop.Brush(m_compositor.CreateColorBrush(
                winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
            m_backdropTint.IsVisible(false);
            return;
        }

        if (systemAcrylic)
        {
            // DWM 系统背景已经在窗口后面做模糊和色调，这层保持透明避免叠两层
            m_backdrop.Brush(m_compositor.CreateColorBrush(
                winrt::Windows::UI::Color{ 0x00, 0x00, 0x00, 0x00 }));
            m_backdropTint.IsVisible(false);
            return;
        }

        // Win10 回退：HostBackdropBrush 采样窗口背后的内容做模糊，再盖一层浅色色调
        m_backdrop.Brush(m_compositor.CreateHostBackdropBrush());
        m_backdropTint.Brush(m_compositor.CreateColorBrush(
            winrt::Windows::UI::Color{ 0xCC, 0xF3, 0xF3, 0xF3 }));
        m_backdropTint.IsVisible(true);
    }

    //====================================================================
    // UiHost：控件请求下一帧
    //====================================================================

    void CompositionHost::RequestLayout()
    {
        // 控件侧已经冒泡 MarkMeasureDirty / MarkArrangeDirty 到根；
        // 这里只排队 RunFrame，dirty 检查由 RunFrame 内部完成
        ScheduleFrame();
    }

    void CompositionHost::RequestRender()
    {
        m_renderDirty = true;
        ScheduleFrame();
    }

    Point CompositionHost::ClientToScreen(Point point) const noexcept
    {
        POINT pt{ static_cast<LONG>(point.X), static_cast<LONG>(point.Y) };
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

    void CompositionHost::SetKeyboardTarget(Control *ctl)
    {
        if (m_keyboardTarget == ctl) return;
        // 旧键盘目标失焦 —— 宿主只做登记，焦点视觉由控件自己在 blur() 里处理，
        // 但窗口级的键盘事件派发必须换目标，所以这里先通知旧目标"宿主不再给你发键盘了"。
        if (m_keyboardTarget && m_keyboardTarget != ctl)
        {
            // 不让旧 target 真的清掉自己的选区 / 光标（那是 blur() 的语义），
            // 这里只是"键盘输入不再给它"，控件自己的焦点态还是它在维护。
            // 所以只需要换指针。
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
        if (!m_panel || !m_visual_root)
        {
            return;
        }

        // 布局回调里控件可能再次 RequestLayout，那次请求排到下一帧，避免本帧递归
        if (m_inFrame)
        {
            return;
        }
        m_inFrame = true;

        const bool needMeasure = m_panel->IsMeasureDirty();
        const bool needArrange = m_panel->IsArrangeDirty() || needMeasure; // Measure 后 DesiredSize 变了 → 必须 Arrange

        if (needMeasure || needArrange)
        {
            const float w = m_clientSize.Width;
            const float h = m_clientSize.Height;

            if (needMeasure)
            {
                m_panel->Measure(m_clientSize);
            }

            if (needArrange)
            {
                m_panel->Arrange(Rect{ 0.0f, 0.0f, w, h });
            }
        }

        // Render pass：每个控件自己的 IsRenderDirty 决定是否重画 D2D surface
        if (m_renderDirty)
        {
            m_panel->Render();
            m_renderDirty = false;
        }

        m_inFrame = false;
    }

    //====================================================================
    // 消息侧公共处理
    //====================================================================

    void CompositionHost::HandleSize(int w, int h)
    {
        // 记下新客户区大小：下一帧的 Measure/Arrange 会用这个尺寸
        m_clientSize = Size{ static_cast<float>(w), static_cast<float>(h) };
        // 客户区尺寸变了：布局要重跑，D2D 自绘内容也要按新尺寸重画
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
        for (const auto &kv : m_timers)
        {
            ::KillTimer(m_hwnd, static_cast<UINT_PTR>(kv.first));
        }
        m_timers.clear();
        m_pointerTarget = nullptr;
        m_hoverTarget = nullptr;
        m_keyboardTarget = nullptr;
    }

    //====================================================================
    // 键盘 / IME / 窗口焦点
    //====================================================================

    void CompositionHost::HandleKeyDown(UINT vk)
    {
        if (m_keyboardTarget)
        {
            m_keyboardTarget->OnKeyDown(vk);
        }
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
        // 窗口失焦时键盘目标一并失焦 —— 让它清光标 / 关闪烁
        if (m_keyboardTarget)
        {
            m_keyboardTarget->OnHostBlur();
            m_keyboardTarget = nullptr;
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
        args.PositionInRoot = Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
        args.IsLeftButtonPressed = (wParam & MK_LBUTTON) != 0;
        args.IsRightButtonPressed = (wParam & MK_RBUTTON) != 0;

        // 命中测试得到当前指针下的控件（未按下时的分发目标）
        Control *hit = m_panel->HitTest(args.PositionInRoot);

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
        Control *target = m_pointerTarget ? m_pointerTarget : hit;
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
    }

    void CompositionHost::HandleMouseDown(UINT uMsg, LPARAM lParam)
    {
        if (!m_panel) return;

        // 左键 / 右键共用本处理函数，按消息号区分（暂不区分中键）
        const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        const bool right = (uMsg == WM_RBUTTONDOWN);

        PointerArgs args{};
        args.PositionInRoot = Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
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
            m_pointerTarget->RaisePointerPressed(args);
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
        args.PositionInRoot = Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
        args.IsLeftButtonPressed = false;
        args.IsRightButtonPressed = false;

        // 有按下目标就发给它（拖出控件后也能收到抬起），否则按当前位置命中
        Control *target = m_pointerTarget ? m_pointerTarget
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
        args.PositionInRoot = Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
        args.Delta = GET_WHEEL_DELTA_WPARAM(wParam);

        // 沿父链冒泡：命中的子控件不处理时交给祖先，ScrollView 等容器才能收到滚轮
        for (Control *target = m_panel->HitTest(args.PositionInRoot); target; target = target->Parent())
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
    }

} // namespace gui
