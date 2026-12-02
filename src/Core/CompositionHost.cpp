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

        m_visual = m_compositor.CreateContainerVisual();
        m_visual.Size(winrt::Windows::Foundation::Numerics::float2{
            m_clientSize.Width, m_clientSize.Height });
        m_winTarget.Root(m_visual);

        m_panel = std::make_shared<Panel>();
		m_panel->Name(L"RootPanel");
        m_panel->Layout(std::make_shared<FrameLayout>());
        m_panel->Attach(this, m_visual); // 把本 host（UiHost）传给 Panel，子元素沿 Panel 拿到同一 host

        RequestLayout();
        RequestRender();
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
        it->second();
        return true;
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
        if (!m_panel || !m_visual)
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
        //m_renderDirty = needArrange;

        if (needMeasure || needArrange)
        {
            const float w = m_clientSize.Width;
            const float h = m_clientSize.Height;

            // 根视觉跟随客户区大小，子视觉的裁剪 / 命中区域都基于它
            m_visual.Size(winrt::Windows::Foundation::Numerics::float2{ w, h });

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
        // 返回非零告诉系统“背景已擦好”，避免默认用 COLOR_WINDOW 擦掉可见内容导致闪烁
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
            m_pointerTarget->RaisePointerPressed(args);
        }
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
        if (target)
        {
            target->RaisePointerReleased(args);
        }
    }

} // namespace gui
