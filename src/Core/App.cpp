#include "gui/Core/App.h"
#include "gui/Core/Control.h"
#include "gui/Core/DebugWindow.h"
#include "gui/Core/Window.h"
#include "gui/Markup/Markup.h"
#include <winrt/Windows.System.h>
#include <DispatcherQueue.h>
#include "gui/Rendering/D2D.h"

#include <algorithm>

namespace gui
{
    static std::unique_ptr<App> g_app;

    namespace
    {
        /// Ctrl+Alt+F12：调试检视窗口的全局开关键
        constexpr int kDebugHighlightHotkeyId = 0xAC01;

#ifdef _DEBUG
        /// 调试工具（Ctrl+Alt+F12 检视窗口 + Alt 悬浮高亮）只在 Debug 构建里存在
        constexpr bool kDebugToolsEnabled = true;
#else
        constexpr bool kDebugToolsEnabled = false;
#endif
    }

    App::App()
    {
        InitDispatcherQueueCtrl();
    }

    void App::Init()
    {
        if (!g_app) {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
            auto ptr = new App();
            g_app.reset(ptr);
            D2D::Init();
        }
    }

    App& App::Get() noexcept
    {
        assert(g_app);
        return *g_app;
    }

    void App::Dispose()
    {
        g_app.reset();
        winrt::uninit_apartment();
    }

    App::~App()
    {
        // 熄灭所有调试高亮
        m_hoverHighlightTarget.reset();
        m_treeHighlightTarget.reset();
        ApplyDebugHighlight();
        // 进程退出前确保调试窗口先销毁（它不计入窗口计数，不会驱动退出）
        if (m_debugWindow)
        {
            auto w = std::move(m_debugWindow);
            w->Destroy();
        }
    }

    void App::AddFonts(const std::vector<std::wstring>& fontNames)
    {
		D2D::Get().AddFonts(fontNames);
    }

    void App::SetDebugHighlightEnabled(bool enabled) noexcept
    {
        if (!kDebugToolsEnabled)
        {
            // Release 构建没有调试检视窗口与高亮
            return;
        }
        if (m_debugHighlightEnabled == enabled)
        {
            return;
        }
        m_debugHighlightEnabled = enabled;
        if (enabled)
        {
            EnsureDebugWindow();
        }
        else
        {
            // 关闭调试时熄灭所有高亮（悬浮 + 树选中）
            m_hoverHighlightTarget.reset();
            m_treeHighlightTarget.reset();
            ApplyDebugHighlight();
            if (m_debugWindow)
            {
                // 先把成员移空，避免窗口关闭回调重入时再次操作
                auto w = std::move(m_debugWindow);
                w->Destroy();
            }
        }
    }

    bool App::DebugHighlightEnabled() const noexcept
    {
        return m_debugHighlightEnabled;
    }

    void App::EnsureDebugWindow()
    {
        if (!kDebugToolsEnabled)
        {
            return;
        }
        if (m_debugWindow && m_debugWindow->IsValid())
        {
            return;
        }
        if (!m_debugWindow)
        {
            m_debugWindow = std::make_unique<DebugWindow>();
        }
        if (m_debugWindow->Create())
        {
            m_debugWindow->SetOnClose([this]() { SetDebugHighlightEnabled(false); });
            m_debugWindow->SetOnReload(m_markupReloadHandler);
            m_debugWindow->SetContent(L"按住 Alt 并将鼠标悬浮到任意控件上，即可查看该控件的属性；左侧为窗口控件树。"
                                      L"再按一次 Ctrl+Alt+F12 可隐藏本窗口。");
            // 启动时若已有主窗口，立即把它的控件树画出来（内容根 + 覆盖层）
            const auto roots = ResolveInspectedRoots(InspectableRoot());
            m_debugWindow->SetInspectedRoot(roots.first, roots.second);
        }
    }

    void App::SetMarkupReloadHandler(std::function<void()> handler)
    {
        m_markupReloadHandler = std::move(handler);
        if (m_debugWindow)
        {
            m_debugWindow->SetOnReload(m_markupReloadHandler);
        }
    }

    std::wstring App::ReloadMarkup()
    {
        // 库级默认热重载：所有用 gui::markup::LoadFile 加载的界面都会重新解析，
        // 属性 / 文本就地刷到现有控件上（控件身份不变）。
        return markup::ReloadAll().error;
    }

    void App::UpdateDebugHighlightTarget(Control* target)
    {
        if (!kDebugToolsEnabled || !m_debugHighlightEnabled)
        {
            return;
        }

        Control* root = nullptr;
        if (target)
        {
            // 走到根，确定属于哪个窗口；调试窗口不检视 / 不高亮自己
            root = target;
            while (root->Parent())
            {
                root = root->Parent();
            }
            EnsureDebugWindow();
            if (m_debugWindow && m_debugWindow->IsValid() && root == m_debugWindow->Root())
            {
                target = nullptr;
                root = nullptr;
            }
        }

        // 更新高亮：Alt 抬起 / 鼠标移出（target 为空）时回落到树选中项
        m_hoverHighlightTarget = target ? target->weak_from_this() : std::weak_ptr<Control>{};
        ApplyDebugHighlight();

        // nullptr 时保留上次的属性文本，方便挪到调试窗口阅读
        if (!target)
        {
            return;
        }

        if (m_debugWindow && m_debugWindow->IsValid())
        {
            // 内容根 / 覆盖层一起交给调试窗口：悬浮到 popup 内的控件时，
            // 树里仍能看到完整的窗口结构，而不会被覆盖层顶成唯一根
            const auto roots = ResolveInspectedRoots(root);
            m_debugWindow->SetInspectedRoot(roots.first, roots.second);
            m_debugWindow->ShowControl(target);
        }
    }

    void App::HighlightControl(Control* target)
    {
        m_treeHighlightTarget = target ? target->weak_from_this() : std::weak_ptr<Control>{};
        ApplyDebugHighlight();
    }

    void App::ApplyDebugHighlight()
    {
        if (!kDebugToolsEnabled)
        {
            return;
        }
        // 悬浮优先，其次树选中
        auto hover = m_hoverHighlightTarget.lock();
        auto tree = m_treeHighlightTarget.lock();
        Control* effective = hover ? hover.get() : tree.get();

        auto applied = m_appliedHighlight.lock();
        if (applied.get() == effective)
        {
            return;
        }
        if (applied)
        {
            applied->SetDebugHighlight(false);
        }
        m_appliedHighlight = effective ? effective->weak_from_this() : std::weak_ptr<Control>{};
        if (effective)
        {
            effective->SetDebugHighlight(true);
        }
    }

    int App::Run()
    {
        // 调试检视默认关闭，用全局快捷键 Ctrl+Alt+F12 打开 / 隐藏；
        // hwnd 传 nullptr 表示注册到本线程，WM_HOTKEY 由下面的消息循环取到。
        // Release 构建不注册热键，整套调试工具都不存在。
        const bool hotkey = kDebugToolsEnabled &&
            ::RegisterHotKey(nullptr, kDebugHighlightHotkeyId,
                             MOD_CONTROL | MOD_ALT, VK_F12) != FALSE;

        MSG msg{};
        while (::GetMessage(&msg, nullptr, 0, 0))
        {
            if (msg.message == WM_HOTKEY &&
                static_cast<int>(msg.wParam) == kDebugHighlightHotkeyId)
            {
                SetDebugHighlightEnabled(!m_debugHighlightEnabled);
                continue;
            }
            // 屏蔽 Alt 键访问菜单（无菜单的窗口留着也无害）
            if (msg.message == WM_SYSCOMMAND && msg.wParam == SC_KEYMENU) continue;
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
        }
        if (hotkey)
        {
            ::UnregisterHotKey(nullptr, kDebugHighlightHotkeyId);
        }
        return static_cast<int>(msg.wParam);
    }

    void App::Quit(int exitCode)
    {
        ::PostQuitMessage(exitCode);
    }

    void App::AddWindow()
    {
        ++m_windowCount;
    }

    void App::RemoveWindow()
    {
        // 最后一个顶级窗口销毁 → 退出消息循环
        if (--m_windowCount <= 0) Quit(0);
    }

    void App::RegisterWindow(Window* w, bool inspectable)
    {
        if (!w || !inspectable)
        {
            return;
        }
        if (std::find(m_inspectableWindows.begin(), m_inspectableWindows.end(), w) == m_inspectableWindows.end())
        {
            m_inspectableWindows.push_back(w);
        }
    }

    void App::UnregisterWindow(Window* w)
    {
        m_inspectableWindows.erase(
            std::remove(m_inspectableWindows.begin(), m_inspectableWindows.end(), w),
            m_inspectableWindows.end());
    }

    Control* App::InspectableRoot() const
    {
        for (Window* w : m_inspectableWindows)
        {
            if (w && w->RootPanel())
            {
                return w->RootPanel();
            }
        }
        return nullptr;
    }

    std::pair<Control*, Control*> App::ResolveInspectedRoots(Control* root) const
    {
        for (Window* w : m_inspectableWindows)
        {
            if (!w)
            {
                continue;
            }
            Control* content = w->RootPanel();
            Control* overlay = w->OverlayPanel();
            if (root && (root == content || root == overlay))
            {
                return { content, overlay };
            }
        }
        return { root, nullptr };
    }

    void App::InitDispatcherQueueCtrl()
    {
        if (m_dispatcherQueueController == nullptr)
        {
            DispatcherQueueOptions options{ sizeof(DispatcherQueueOptions), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
            winrt::Windows::System::DispatcherQueueController controller{ nullptr };
            auto hr = CreateDispatcherQueueController(options, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(controller)));
            if (FAILED(hr))
            {
                MessageBox(NULL, L"无法创建DispatcherQueueController", L"系统提示", MB_OK);
                ExitProcess(-1);
            }
            m_dispatcherQueueController = controller;
            m_dq = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
        }
        
    }

} // namespace gui
