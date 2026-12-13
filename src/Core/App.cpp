#include "gui/Core/App.h"
#include <winrt/Windows.System.h>
#include <DispatcherQueue.h>
#include "gui/Rendering/D2D.h"

namespace gui
{
    static std::unique_ptr<App> g_app;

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
        
    }

    void App::AddFonts(const std::vector<std::wstring>& fontNames)
    {
		D2D::Get().AddFonts(fontNames);
    }

    void App::SetDebugHighlightEnabled(bool enabled) noexcept
    {
        m_debugHighlightEnabled = enabled;
    }

    bool App::DebugHighlightEnabled() const noexcept
    {
        return m_debugHighlightEnabled;
    }
    int App::Run()
    {
        MSG msg{};
        while (::GetMessage(&msg, nullptr, 0, 0))
        {
            // 屏蔽 Alt 键访问菜单（无菜单的窗口留着也无害）
            if (msg.message == WM_SYSCOMMAND && msg.wParam == SC_KEYMENU) continue;
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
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
