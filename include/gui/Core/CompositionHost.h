#pragma once

#include <windows.h>

#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>

#include "gui/Core/Types.h"
#include "gui/Core/UiHost.h"
#include "gui/Theme/ThemeResources.h"
#include "gui/Util/DispatcherTimer.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace gui
{
    class Control;
    class Panel;
    class Popup;
    class ToolTipView;

    /// Window / Dialog 共享的 Composition 渲染宿主。
    ///
    /// 把与具体窗口类（CWindowImpl / CDialogImpl）无关的公共逻辑收敛到一处：
    ///   * 建立 DesktopWindowTarget + 根 ContainerVisual + 根 Panel；
    ///   * 帧循环：ScheduleFrame / RunFrame（Measure → Arrange → Render）；
    ///   * 消息侧的公共处理：WM_SIZE / WM_ERASEBKGND / WM_PAINT / WM_DESTROY；
    ///   * 指针输入分发：命中测试 + 按下捕获（拖出控件仍能收到抬起）。
    ///
    /// 用法：Window / Dialog 各持有一个成员，在窗口句柄创建后调 InitComposition(hwnd)，
    /// 各自的消息处理器按需调用 Handle* 方法。
    /// 本类不实现 UiHost：主树与浮层各自持有一个 UiHost 代理（RootHost / OverlayHost），
    /// 代理把控件的布局 / 渲染请求转到这里，并决定脏的是哪棵树。
    ///
    /// 必须在 UI 线程使用。
    class CompositionHost
    {
    public:
        CompositionHost();
        ~CompositionHost();

        CompositionHost(const CompositionHost &) = delete;
        CompositionHost &operator=(const CompositionHost &) = delete;

        /// 建立渲染管线：DesktopWindowTarget + 根视觉 + 根 Panel，并请求首帧。
        /// hwnd 必须是已创建的窗口句柄（Window 的 WM_CREATE / Dialog 的 WM_INITDIALOG）。
        void InitComposition(HWND hwnd);

        /// 根面板：所有控件挂在它下面。InitComposition 后才有效。
        Panel *RootPanel() const noexcept;

        /// 覆盖层：popup / tooltip 挂在这里，与根面板平级（内容层之上）。
        /// 调试检视要把它作为第二棵树根显示出来。
        Panel *OverlayPanel() const noexcept { return m_overlayPanel.get(); }

        /// 设置窗口背景状态（由 Window::Acrylic 调用）：
        ///   acrylic = false       → 恢复不透明底色；
        ///   systemAcrylic = true  → DWM 已提供系统亚克力，本层保持透明；
        ///   其余                  → HostBackdropBrush + 色调层模拟亚克力（Win10 回退）。
        void SetBackdrop(bool acrylic, bool systemAcrylic);

        /// 最近一次记录的客户区尺寸（物理像素）。
        Size ClientSize() const noexcept { return m_clientSize; }

        //==== 子树的脏请求（由 RootHost / OverlayHost 代理转发）====

        /// 主树需要重排：连带浮层一起重解（popup / tooltip 的位置依赖锚点坐标）。
        void RequestLayoutRoot();
        /// 只重排浮层（popup / tooltip 的增删改），不连带主树
        void RequestOverlayLayout();
        /// 主树需要重绘
        void RequestRenderRoot();
        /// 浮层需要重绘
        void RequestRenderOverlay();

        /// DIP 客户区坐标 → 物理像素屏幕坐标（Control::Bound 用）
        Point ClientToScreen(Point point) const noexcept;

        /// 宿主窗口句柄。无窗口宿主返回 nullptr。
        HWND HostHandle() const noexcept { return m_hwnd; }
        /// 登记当前接收键盘/IME 输入的控件。
        void SetKeyboardTarget(Control* ctl);

        /// 控件（子树）被摘下：清掉仍指向它的悬停 / 按下 / 键盘 / 调试高亮缓存
        void OnControlDetached(Control& control);

        //==== 消息侧公共处理（由 Window / Dialog 的消息处理器调用）====

        /// WM_SIZE：客户区尺寸发生变化时请求布局。
        void HandleSize(int w, int h);
        /// WM_ERASEBKGND：返回 1，告诉系统背景已由 Composition 合成，避免 GDI 闪烁。
        LRESULT HandleEraseBkgnd();
        /// WM_PAINT：BeginPaint 校验无效区 → 跑一帧 → EndPaint。
        void HandlePaint();
        /// WM_DESTROY：清理指针捕获等运行期状态。
        void HandleDestroy();

        /// WM_KEYDOWN / WM_CHAR / WM_IME_STARTCOMPOSITION：派发给键盘目标控件。
        /// 控件自己维护"要不要"吃掉这条消息 —— TextBox 聚焦时会处理，否则空跑。
        /// 返回 true 表示宿主已消费（当前只有「Esc 关闭 popup」会消费），调用方应吞掉该消息。
        bool HandleKeyDown(UINT vk);
        void HandleCharInput(UINT code);
        void HandleImeStart();
        /// WM_KILLFOCUS：宿主窗口失焦，键盘目标一并失焦。
        void HandleHostBlur();
        /// WM_KEYUP / WM_SYSKEYUP：当前用于在 Alt 抬起时即时清除调试高亮。
        void HandleKeyUp(UINT vk);

        /// WM_MOUSEMOVE：派发到命中的控件（拖拽期间固定给按下目标）。
        void HandleMouseMove(WPARAM wParam, LPARAM lParam);
        /// 鼠标移出窗口：给悬停控件补发界外 move，让它退出 hover 态
        void HandleMouseLeave();
        /// 指针捕获被系统收回（Alt+Tab、别的窗口抢捕获等）：取消当前按下状态
        void HandleCaptureChanged();
        /// WM_LBUTTONDOWN / WM_RBUTTONDOWN：确定指针目标并派发按下。
        void HandleMouseDown(UINT uMsg, LPARAM lParam);
        /// WM_LBUTTONUP / WM_RBUTTONUP：派发抬起并清除指针捕获。
        void HandleMouseUp(UINT uMsg, LPARAM lParam);
        /// WM_MOUSEWHEEL：派发到指针下的控件。
        void HandleMouseWheel(WPARAM wParam, LPARAM lParam);
        /// WM_SETCURSOR（客户区）：询问悬停 / 拖动目标及其父链是否要自定义光标，
        /// 需要则 SetCursor 并返回 true；返回 false 时交回窗口默认处理（箭头）。
        bool HandleSetCursor();
        /// 根据 Alt 状态与指针下控件更新调试高亮（Alt+悬浮时显示红色覆盖）。
        void UpdateDebugHighlight(Control* candidate);

        //==== Popup：浮层弹窗栈（由 Popup 调用，业务代码一般不直接用）====

        /// 把 popup 内容挂到浮层并入栈（栈顶为最后打开者）。已打开 / 内容已挂在别处返回 false。
        bool OpenPopup(Popup &popup, Control *anchor);
        /// 关闭并从浮层摘下；Closed 回调会触发
        void ClosePopup(Popup &popup);
        /// 关闭所有 popup（窗口销毁等场景）
        void CloseAllPopups();
        /// 命中测试 popup 栈（栈顶优先），返回内容树里命中的控件；未命中返回 nullptr
        Control *HitTestPopup(Point pointInRoot);

        void HandleDpiChanged(UINT dpi);

        float GetDpiScale() const noexcept;

        UINT LogicalToPhysicalMap(UINT value) const noexcept;

    public:
        /// 标记脏并安排下一帧（通过 WM_PAINT）执行；已安排则不重复排队
        void ScheduleFrame();
        /// 执行一帧：同步根视觉尺寸，布局脏时跑 Measure/Arrange，渲染脏时画 D2D
        void RunFrame();

		// 物理像素尺寸 → 逻辑尺寸 （DPI 缩放）
        int PhysicalToLogicalMap(int value) const noexcept;
        float PhysicalToLogicalMap(float value) const noexcept;
        Point PhysicalToLogicalMap(Point value) const noexcept;
        Size PhysicalToLogicalMap(Size value) const noexcept;

        HWND m_hwnd = nullptr;
        winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget m_winTarget{ nullptr };
        winrt::Windows::UI::Composition::Compositor m_compositor{ nullptr };
        winrt::Windows::UI::Composition::SpriteVisual m_rootVisual{ nullptr };
        /// 背景层：默认不透明；Acrylic 时换成 HostBackdropBrush（下方）
        /// 并在其上叠一层色调（m_backdropTint）。
        winrt::Windows::UI::Composition::SpriteVisual m_backdropTint{ nullptr };
        bool m_acrylic = false;
        bool m_systemAcrylic = false;

        UINT m_dpi{ 96 };

        std::shared_ptr<Panel> m_panel;
        Size m_clientSize{ 0.0f, 0.0f };   ///< 最近一次 WM_SIZE 的客户区大小（物理像素）
        bool m_rootRenderDirty = true;    ///< 主树有控件请求 D2D 重画
        bool m_overlayRenderDirty = true; ///< 浮层（popup / tooltip）有控件请求 D2D 重画
        bool m_layoutDirty = true;        ///< 主内容树需要重新求解 Yoga 布局
        bool m_overlayLayoutDirty = true; ///< 浮层（popup / tooltip）需要重新求解布局
        bool m_dpiChanged = false;        ///< 按新 DPI 同步全部视觉和绘制表面
        bool m_frameScheduled = false;    ///< 已排队的帧（WM_PAINT 待处理）
        bool m_inFrame = false;           ///< 正在执行帧回调（防止重入）

        /// 当前接收指针的目标（按下时确定，抬起/拖拽期间保持不变，相当于指针捕获）。
        Control *m_pointerTarget = nullptr;

        /// 当前悬停的控件（鼠标按下外用于检测 hover 进入/离开）。
        Control *m_hoverTarget = nullptr;

        /// 当前接收键盘 / IME 输入的控件。SetKeyboardTarget 登记；窗口失焦或重新登记别的控件时自动解除。
        Control *m_keyboardTarget = nullptr;
        /// Alt+悬浮调试高亮当前命中的控件。
        Control *m_debugHighlightTarget = nullptr;

    private:
        /// 悬停目标变化：取消旧的待显示 / 自动隐藏，必要时为新的目标排一次延迟显示。
        void UpdateToolTipHover(Control *target, Point pointerRoot);
        /// 真正显示 tooltip（来自延迟计时器或 showDelayMs == 0）
        void ShowToolTip();
        /// 隐藏并清空当前 tooltip 目标
        void HideToolTip();
        /// 只取消工具提示的两个计时器
        void CancelToolTipTimers();

        /// 求解浮层布局（与主树同尺寸，独立 Yoga 根）；只算不写回视觉
        void SolveOverlay();
        /// 重新计算全部 popup 的位置；返回浮层是否需要再求解一次（位置变化 / 有 popup 关闭）
        bool UpdatePopupPlacements();
        /// 重排 popup 的 ZIndex（栈底在下，全部低于 tooltip）
        void RefreshPopupZOrder();
        /// 分发一次指针按下（捕获 + 沿父链冒泡）
        void DispatchPointerDown(Control *target, PointerArgs &args);

        /// 主树 / 浮层各自的 UiHost 代理：把控件侧的请求转发给本宿主，
        /// 由代理决定脏的是哪棵树（控件不再需要传自己作为参数）。
        std::unique_ptr<UiHost> m_rootHost;
        std::unique_ptr<UiHost> m_overlayHost;
        std::shared_ptr<Panel> m_overlayPanel;
        std::shared_ptr<ToolTipView> m_toolTipView;

        /// 主题变更通知：对内容根面板与覆盖层面板各做一次 VisitTree，
        /// 每个控件调用 OnThemeChanged()；同时同步窗口层的 DWM 标题栏与根视觉底色。
        void OnThemeChanged(const std::wstring &themeName);
        /// 窗口层外观跟随主题（标题栏明暗 / 标题栏颜色 / 非 Acrylic 时的根视觉底色）
        void ApplyWindowTheme(const std::wstring &themeName);
        winrt::event_token m_themeChangedToken{};

        Control *m_toolTipTarget = nullptr;
        /// 上一次命中的具体控件；只有命中变化时才需要重新沿父链找 tooltip 归属
        Control *m_toolTipHoverTarget = nullptr;
        Point m_toolTipPointer{};
        DispatcherTimer m_toolTipShowTimer;
        DispatcherTimer m_toolTipHideTimer;
        bool m_toolTipVisible = false;

        /// popup 栈：下标越大越靠上，全部挂在 m_overlayPanel 上
        std::vector<std::shared_ptr<Popup>> m_popups;
        /// 当前打开的右键菜单（也挂在 popup 栈里，这里额外持有一份便于替换 / 清理）
        std::shared_ptr<Popup> m_contextMenu;
        /// 点击外部关闭 popup 后，随后的抬起要吞掉，不能传给下面的控件
        bool m_swallowClickUp = false;
        /// 窗口正在销毁：拒绝新的 popup 打开
        bool m_hostDestroying = false;
    };
} // namespace gui

