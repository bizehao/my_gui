#pragma once

#include <winrt/Windows.System.h>

namespace gui
{
    /// 应用级对象：消息循环 + 顶级窗口生命周期管理。
    ///
    /// 一个进程一个 App 实例（通常放 main / wWinMain 栈上）。
    /// Window 创建时自动注册到 App::Current()，销毁时注销；
    /// 最后一个顶级窗口销毁时消息循环自动退出，支持多窗口并存。
    class App
    {
    public:
        static void Init();
        /// 当前进程的 App 实例。
        static App& Get() noexcept;
        static void Dispose();
        ~App();

        App(const App &) = delete;
        App &operator=(const App &) = delete;

        void AddFonts(const std::vector<std::wstring> &fontNames);

		winrt::Windows::System::DispatcherQueue DispatcherQueue() const noexcept { return m_dq; }

        /// 调试设置：是否启用「Alt + 鼠标悬浮」控件红色高亮（默认开启）。
        void SetDebugHighlightEnabled(bool enabled) noexcept;
        bool DebugHighlightEnabled() const noexcept;
        /// 进入消息循环，直到所有顶级窗口销毁或显式 Quit。
        /// 返回退出码（PostQuitMessage 的 wParam）。
        int Run();

        /// 主动退出消息循环。
        void Quit(int exitCode = 0);

    private:
        friend class Window;
        App();
        void AddWindow();
        void RemoveWindow();
        void InitDispatcherQueueCtrl();
        
        int m_windowCount = 0;
        bool m_debugHighlightEnabled = false;
        winrt::Windows::System::DispatcherQueue m_dq{ nullptr };
        winrt::Windows::System::DispatcherQueueController m_dispatcherQueueController{ nullptr };
    };
} // namespace gui
