#pragma once

#include "gui/Core/ContentControl.h"

#include <cstdint>
#include <memory>

namespace gui
{
    /// 滚动方向模式（对齐 WinUI3 ScrollView 的 ScrollMode）
    enum class ScrollMode
    {
        Enabled,   ///< 允许滚动
        Disabled,  ///< 不滚动，内容按视口排布
        Auto,      ///< 内容超出视口时才滚动（当前与 Enabled 行为一致）
    };

    /// 滚动条可见性（对齐 WinUI3 ScrollView 的 ScrollBarVisibility）
    enum class ScrollBarVisibility
    {
        Auto,      ///< 内容超出视口时显示
        Visible,   ///< 始终显示
        Hidden,    ///< 可滚动但不显示滚动条
        Disabled,  ///< 该方向不滚动，也不显示
    };

    /// 可滚动容器：单内容子元素 + 视口裁剪 + 滚轮 / 滚动条拖拽 / 像素缓动。
    ///
    /// 参考 WinUI3 的 ScrollView：
    ///   * Content 承载唯一子元素，自身尺寸即视口；
    ///   * 可滚动轴用无限约束测量内容，视口剩余部分裁剪；
    ///   * 滚轮、拖动滚动条、点击轨道翻页都只改偏移；
    ///   * ScrollTo / ScrollBy / HorizontalOffset / ViewChanged 等对外 API。
    ///
    /// 暂不支持：惯性、缩放（ZoomMode）、触摸平移、RTL。
    class ScrollView : public ContentControl
    {
    public:
        ScrollView();
        ~ScrollView() override;

        ScrollView(const ScrollView &) = delete;
        ScrollView &operator=(const ScrollView &) = delete;

        //==================== 内容 ====================

        /// 设置唯一的内容子元素（旧内容会被移除）
        void Content(std::shared_ptr<Control> content);
        Control *Content() const noexcept;

        //==================== 滚动方向 / 滚动条 ====================

        void HorizontalScrollMode(ScrollMode value);
        ScrollMode HorizontalScrollMode() const noexcept { return m_hMode; }

        void VerticalScrollMode(ScrollMode value);
        ScrollMode VerticalScrollMode() const noexcept { return m_vMode; }

        void HorizontalScrollBarVisibility(ScrollBarVisibility value);
        ScrollBarVisibility HorizontalScrollBarVisibility() const noexcept { return m_hBarVisibility; }

        void VerticalScrollBarVisibility(ScrollBarVisibility value);
        ScrollBarVisibility VerticalScrollBarVisibility() const noexcept { return m_vBarVisibility; }

        //==================== 指标 ====================

        /// 当前滚动偏移（像素）
        double HorizontalOffset() const noexcept { return m_scroll.X; }
        double VerticalOffset() const noexcept { return m_scroll.Y; }

        /// 内容超出视口的部分，<= 0 表示不可滚动
        double ScrollableWidth() const noexcept;
        double ScrollableHeight() const noexcept;

        /// 内容自然尺寸（可滚动轴的无限约束测量结果）
        double ExtentWidth() const noexcept { return m_extent.Width; }
        double ExtentHeight() const noexcept { return m_extent.Height; }

        double ViewportWidth() const noexcept { return m_viewport.Width; }
        double ViewportHeight() const noexcept { return m_viewport.Height; }

        //==================== 滚动操作 ====================

        /// 立即滚动到指定偏移（越界会被夹紧）
        void ScrollTo(double horizontalOffset, double verticalOffset);
        void ScrollToHorizontalOffset(double value);
        void ScrollToVerticalOffset(double value);
        /// 在当前偏移上增量滚动（越界会被夹紧）
        void ScrollBy(double horizontalDelta, double verticalDelta);

        /// 偏移变化事件，参数为 (horizontalOffset, verticalOffset)
        winrt::event_token ViewChanged(winrt::delegate<double, double> e);
        void ViewChanged(winrt::event_token token);

    protected:
        void VisitChildren(const std::function<void(Control &)> &visitor) override;
        Size MeasureOverride(Size availableSize) override;
        Size ArrangeOverride(Size finalSize, Point rootOrigin) override;
        Control *HitTest(Point pointInRoot) override;
        void RenderChildren() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        void OnAttached() override;
        void OnDetached() override;

    private:
        /// 一个方向上的滚动条几何（本地坐标）
        struct BarMetrics
        {
            bool visible = false;
            float trackStart = 0.0f;
            float trackLength = 0.0f;
            float thumbStart = 0.0f;
            float thumbLength = 0.0f;
        };

        /// 拖动目标
        enum class DragTarget
        {
            None,
            VerticalThumb,
            HorizontalThumb,
        };

        float MaxScrollX() const noexcept;
        float MaxScrollY() const noexcept;
        bool CanScrollX() const noexcept;
        bool CanScrollY() const noexcept;
        bool IsBarVisible(bool vertical) const noexcept;

        /// 挂载 / 摘下唯一内容子元素的视觉（对齐 Panel::AttachChildVisual 的职责）
        void AttachContentVisual();
        void DetachContentVisual();

        BarMetrics VerticalBarMetrics() const;
        BarMetrics HorizontalBarMetrics() const;

        /// 创建悬浮在内容之上的滚动条图元（Composition shape，不参与 m_children）
        void EnsureBarVisuals();
        /// 把当前偏移 / 轨道几何同步到滚动条图元
        void UpdateBars();

        //==================== 滚动条自动显隐（WinUI3 风格）====================

        /// 立即淡入滚动条，并取消待执行的隐藏
        void ShowBars();
        /// delayMs 后若无悬停 / 拖动 / 滚动则淡出滚动条（单次定时器）
        void ScheduleBarHide(uint32_t delayMs);
        void CancelBarHideTimer();
        void SetBarsVisible(bool visible);
        void OnBarHideTimer();

        /// 重新夹紧当前偏移与目标偏移
        void ClampOffsets();

        /// 滚轮 / 轨道翻页的像素缓动
        void StartScrollAnimation();
        void StopScrollAnimation();
        void TickScroll();
        /// 偏移变化后重排内容并通知订阅者
        void ApplyScroll();

        void RaiseViewChanged();

        std::shared_ptr<Control> m_content;

        ScrollMode m_hMode = ScrollMode::Disabled; ///< 默认只竖向滚动
        ScrollMode m_vMode = ScrollMode::Enabled;

        ScrollBarVisibility m_hBarVisibility = ScrollBarVisibility::Auto;
        ScrollBarVisibility m_vBarVisibility = ScrollBarVisibility::Auto;

        Size m_extent{};    ///< 内容自然尺寸
        Size m_viewport{};  ///< 视口尺寸（内容区）

        Point m_scroll{};        ///< 当前像素偏移
        Point m_scrollTarget{};  ///< 缓动目标
        uintptr_t m_scrollTimer = 0;

        DragTarget m_drag = DragTarget::None;
        float m_dragStartScroll = 0.0f;   ///< 按下时的偏移
        float m_dragStartPos = 0.0f;      ///< 按下时的指针坐标
        float m_dragTrackTravel = 1.0f;   ///< 轨道可移动距离
        float m_dragMaxScroll = 0.0f;     ///< 按下时的最大偏移

        // 滚动条视觉：单独的 ShapeVisual 置于内容之上，尺寸与视口一致
        winrt::Windows::UI::Composition::ShapeVisual m_vBarVisual{ nullptr };
        winrt::Windows::UI::Composition::ShapeVisual m_hBarVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_vBarGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_hBarGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionColorBrush m_vBarBrush{ nullptr };
        winrt::Windows::UI::Composition::CompositionColorBrush m_hBarBrush{ nullptr };

        /// 指针是否悬停在滚动条上（控制细线态 / 悬停态的粗细与颜色）
        bool m_barHovered = false;
        /// 根据控件本地坐标刷新滚动条悬停态（悬停变粗 / 移出后安排淡出）
        void UpdateBarHover(const Point &position);
        /// 滚动条是否处于可见（淡入）状态
        bool m_barsVisible = false;
        /// 自动隐藏的单次定时器（回调里自注销）
        uintptr_t m_barHideTimer = 0;
        /// 上一次应用过的滚动条粗细，用于粗细过渡动画的起点
        float m_appliedBarThickness = 0.0f;
        /// 当前滚动条粗细：静止细线 2px，悬停 / 拖动 6px
        float BarThickness() const noexcept;

        winrt::event<winrt::delegate<double, double>> m_viewChanged;
    };
} // namespace gui
