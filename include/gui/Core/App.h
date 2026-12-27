#pragma once

#include <winrt/Windows.System.h>

#include <memory>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gui
{
    class Control;
    class DebugWindow;
    class Window;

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

        /// 调试设置：是否启用「Alt + 鼠标悬浮」红色高亮 + 调试检视窗口。
        /// 只在 Debug 构建可用（Release 下该接口与 Ctrl+Alt+F12 热键都不生效）；
        /// 默认关闭，Debug 下运行时按 Ctrl+Alt+F12 全局切换，再按一次隐藏。
        void SetDebugHighlightEnabled(bool enabled) noexcept;
        bool DebugHighlightEnabled() const noexcept;
        /// 由 CompositionHost 在 Alt+悬浮目标变化时调用；nullptr 时保留上次显示。
        void UpdateDebugHighlightTarget(Control* target);
        /// 在调试检视窗口的控件树里选中某个控件时调用：给该控件点亮 / 熄灭红色高亮。
        /// 传 nullptr 表示取消高亮。
        void HighlightControl(Control* target);
        /// 当前可检视（非调试窗口自身）的顶级窗口根控件；没有则返回 nullptr。
        Control* InspectableRoot() const;
        /// 调试检视要显示的根控件：窗口的可视树有两层平级的根 —— 内容根
        /// （RootPanel）与覆盖层（OverlayPanel，popup / tooltip 挂在这里）。
        /// 传任一层的根，返回同一窗口的 { 内容根, 覆盖层 }，让调试窗口把两棵树都画出来。
        std::pair<Control *, Control *> ResolveInspectedRoots(Control *root) const;
        /// 调试检视窗口的「热重载」按钮回调：宿主在这里重新读取界面描述文件并重建界面。
        /// 传空函数对象可清除，清除后回落到 ReloadMarkup() 的默认行为。
        /// 窗口尚未创建时先记下，创建时自动接上。
        void SetMarkupReloadHandler(std::function<void()> handler);
        /// 默认热重载：重新解析所有用 gui::markup::LoadFile 加载的界面文件，
        /// 就地把属性刷到现有控件上（控件身份不变，事件与代码自建的子控件都保留）。
        /// 返回首个失败信息，空 = 全部成功。
        static std::wstring ReloadMarkup();
        /// 进入消息循环，直到所有顶级窗口销毁或显式 Quit。
        /// Debug 构建期间注册 Ctrl+Alt+F12 全局热键，用于显示 / 隐藏调试检视窗口。
        /// 返回退出码（PostQuitMessage 的 wParam）。
        int Run();

        /// 主动退出消息循环。
        void Quit(int exitCode = 0);

    private:
        friend class Window;
        App();
        void AddWindow();
        void RemoveWindow();
        /// 由 Window 在 WM_CREATE/WM_DESTROY 调用；inspectable=false（调试窗口）不登记。
        void RegisterWindow(Window* w, bool inspectable);
        void UnregisterWindow(Window* w);
        void InitDispatcherQueueCtrl();
        /// 确保调试检视窗口已创建并显示；已存在则空跑。
        void EnsureDebugWindow();
        /// 按「悬浮优先、其次树选中」算出唯一高亮目标并点亮 / 熄灭。
        void ApplyDebugHighlight();

        int m_windowCount = 0;
        bool m_debugHighlightEnabled = false;
        std::unique_ptr<DebugWindow> m_debugWindow;
        /// 热重载回调（调试窗口可能晚于注册创建，所以存在这里）
        std::function<void()> m_markupReloadHandler;
        /// 当前 Alt+悬浮点亮的控件（weak）；高亮优先级高于树选中
        std::weak_ptr<Control> m_hoverHighlightTarget;
        /// 树节点选中态点亮的控件（weak，控件被释放后自动失效）
        std::weak_ptr<Control> m_treeHighlightTarget;
        /// 当前实际已点亮（m_debugHighlightVisual 打开）的控件
        std::weak_ptr<Control> m_appliedHighlight;
        std::vector<Window*> m_inspectableWindows;
        winrt::Windows::System::DispatcherQueue m_dq{ nullptr };
        winrt::Windows::System::DispatcherQueueController m_dispatcherQueueController{ nullptr };
    };
} // namespace gui
