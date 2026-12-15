#pragma once

#include "gui/Core/Control.h"

#include <cstdint>
#include <memory>

namespace gui
{
    class CompositionHost;
    class ScrollView;

    /// 弹出层的定位方式。
    enum class PopupPlacement
    {
        Bottom,  ///< 锚点下方居中；下方放不下时翻到上方
        Top,     ///< 锚点上方居中；上方放不下时翻到下方
        Left,    ///< 锚点左侧垂直居中；左侧放不下时翻到右侧
        Right,   ///< 锚点右侧垂直居中；右侧放不下时翻到左侧
        Center,  ///< 客户区居中（忽略锚点位置）
        Overlay, ///< 铺满客户区（遮罩 / 全屏面板）
    };

    /// 关闭时机（位标志，可组合）。默认三项全开。
    enum class PopupDismissMode : std::uint32_t
    {
        None = 0,
        OutsideClick = 1u << 0, ///< 点击 popup 之外；点在锚点上同样视为外部点击（自动 toggle）
        Escape = 1u << 1,       ///< 按下 Esc
        HostBlur = 1u << 2,     ///< 宿主窗口失焦
        Default = OutsideClick | Escape | HostBlur,
    };

    constexpr PopupDismissMode operator|(PopupDismissMode a, PopupDismissMode b) noexcept
    {
        return static_cast<PopupDismissMode>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
    }

    constexpr PopupDismissMode operator&(PopupDismissMode a, PopupDismissMode b) noexcept
    {
        return static_cast<PopupDismissMode>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
    }

    /// set 是否包含 value（value 为 None 时返回 false）
    constexpr bool PopupDismissContains(PopupDismissMode set, PopupDismissMode value) noexcept
    {
        const std::uint32_t v = static_cast<std::uint32_t>(value);
        return v != 0 && (static_cast<std::uint32_t>(set) & v) == v;
    }

    /// 浮层弹窗：把任意控件挂到宿主浮层上，按锚点定位，点击外部 / Esc / 失焦关闭。
    ///
    ///   auto menu = std::make_shared<gui::Popup>();
    ///   menu->Content(menuPanel);                       // 内容自带背景 / 圆角等样式
    ///   menu->Placement(gui::PopupPlacement::Bottom);
    ///   button.Click([menu, &button] { menu->Toggle(button); });
    ///
    /// 设计约定：
    ///   * 默认不带任何装饰（无背景 / 描边 / 阴影），外观完全由内容控件决定；
    ///   * 内容控件会被设成 Position(Absolute) 并作为浮层根，同一时刻只能挂在一个宿主上；
    ///   * 点击 popup 外部只关闭 popup，这次点击不会传给下面的控件；
    ///   * 点击锚点自身由宿主等价于 toggle —— 关闭并吞掉这次点击，不会因锚点的
    ///     OnClick 再次打开而反复开合；
    ///   * 位置在每帧布局后按锚点实际位置重算，空间不足时自动翻转并贴边。
    ///
    /// 只在 UI 线程使用。
    class Popup : public std::enable_shared_from_this<Popup>
    {
    public:
        Popup();
        ~Popup() = default;

        Popup(const Popup &) = delete;
        Popup &operator=(const Popup &) = delete;

        //==================== 内容 ====================

        /// 设置内容控件（替换时若已打开会先关闭）
        void Content(std::shared_ptr<Control> content);
        std::shared_ptr<Control> Content() const noexcept { return m_content; }

        //==================== 定位 ====================

        void Placement(PopupPlacement value) noexcept { m_placement = value; }
        PopupPlacement Placement() const noexcept { return m_placement; }

        /// 相对锚点 / 计算位置的微调偏移（DIP）。Bottom 时 Y 为正表示与锚点的间距。
        void Offset(float x, float y) noexcept { m_offset = Point{ x, y }; }
        void Offset(Point value) noexcept { m_offset = value; }
        Point Offset() const noexcept { return m_offset; }

        /// 与客户区边缘的最小间距（DIP），默认 8
        void Margin(float value) noexcept { m_margin = value; }
        float Margin() const noexcept { return m_margin; }

        /// 内容最大高度（DIP）。> 0 时内容超高会包一层 ScrollView；<= 0 不限制。
        void MaxHeight(float value) noexcept { m_maxHeight = value; }
        float MaxHeight() const noexcept { return m_maxHeight; }

        //==================== 关闭时机 ====================

        void DismissMode(PopupDismissMode value) noexcept { m_dismiss = value; }
        PopupDismissMode DismissMode() const noexcept { return m_dismiss; }

        //==================== 开关 ====================

        /// 以 anchor 为定位基准打开。anchor 必须在宿主窗口的控件树里。
        bool Open(Control &anchor);

        /// 按根坐标（DIP）矩形定位打开，适合右键菜单等场景。
        /// reference 只用来取得宿主窗口，不参与定位。
        bool OpenAt(Control &reference, Rect anchorRect);

        /// 已打开则关闭，否则以 anchor 打开
        void Toggle(Control &anchor);

        void Close();
        bool IsOpen() const noexcept { return m_open; }

        /// 关闭后回调：点击外部 / 点锚点 / Esc / 失焦 / 主动 Close 都会触发
        winrt::event_token Closed(winrt::delegate<> handler);
        void Closed(winrt::event_token token);

    private:
        friend class CompositionHost;

        /// 首次打开时确定实际挂到浮层的根（内容本身，或 MaxHeight 包装的 ScrollView）
        bool EnsureRoot();
        /// 按当前锚点与放置方式写入 Inset；返回是否真的改了位置
        bool UpdatePlacement(Size clientSize);
        /// 锚点仍有效（OpenAt 固定矩形模式恒为 true）
        bool AnchorAlive() const noexcept;
        Rect ResolveAnchorRect() const;
        void RaiseClosed();

        std::shared_ptr<Control> m_content;
        /// 浮层根：内容本身，或包了一层的 ScrollView
        std::shared_ptr<Control> m_root;

        std::weak_ptr<Control> m_anchor;
        /// OpenAt 使用的固定锚点矩形（根坐标 DIP）
        Rect m_anchorRect{};
        bool m_hasAnchorRect = false;

        CompositionHost *m_host = nullptr;
        bool m_open = false;

        /// 上一次实际写入的定位结果，避免每帧重复写 Inset
        bool m_positionApplied = false;
        float m_appliedX = 0.0f;
        float m_appliedY = 0.0f;
        bool m_appliedOverlay = false;

        PopupPlacement m_placement = PopupPlacement::Bottom;
        Point m_offset{ 0.0f, 4.0f };
        float m_margin = 8.0f;
        float m_maxHeight = 0.0f;
        PopupDismissMode m_dismiss = PopupDismissMode::Default;

        winrt::event<winrt::delegate<>> m_closed;
    };
} // namespace gui
