#pragma once

#include "Types.h"

#include <winrt/Windows.UI.Composition.h>
#include "UiHost.h"
#include <memory>
#include <limits>

namespace gui
{
    /// 表示“未设置”，用于期望尺寸（等同 WinUI 的 Auto / NaN）
    constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
    /// 表示“不限”，用于最大尺寸
    constexpr double PositiveInfinity = std::numeric_limits<double>::infinity();


    /// 控件基类，参考 WinUI3 的 Control。
    ///
    /// 只描述“一个元素自身”：
    ///   * 期望尺寸与尺寸约束（由父容器测量时读取）
    ///   * Composition 视觉（呈现与合成）
    ///   * 样式、命中测试、指针输入、失效调度
    ///
    /// 不持有子元素，也不依赖任何布局引擎；实际位置/大小由父容器 Arrange 进来。
    /// 必须在 UI 线程使用。
    class Control : public std::enable_shared_from_this<Control>
    {
    public:
        Control();
        virtual ~Control();

        Control(const Control &) = delete;
        Control &operator=(const Control &) = delete;

        //==================== 尺寸约束 ====================

        /// 期望宽度，NaN/0 表示 Auto（由 MeasureOverride / 父容器决定）
        void PreferredWidth(double value);
        double PreferredWidth() const noexcept { return m_preferredWidth; }

        /// 期望高度，NaN/0 表示 Auto（由 MeasureOverride / 父容器决定）
        void PreferredHeight(double value);
        double PreferredHeight() const noexcept { return m_preferredHeight; }

        /// 最小宽度，默认 0
        void MinWidth(double value);
        double MinWidth() const noexcept { return m_minWidth; }

        /// 最小高度，默认 0
        void MinHeight(double value);
        double MinHeight() const noexcept { return m_minHeight; }

        /// 最大宽度，默认不限（PositiveInfinity）
        void MaxWidth(double value);
        double MaxWidth() const noexcept { return m_maxWidth; }

        /// 最大高度，默认不限（PositiveInfinity）
        void MaxHeight(double value);
        double MaxHeight() const noexcept { return m_maxHeight; }

        //==================== 对齐与外边距 ====================

        /// 水平对齐方式（在父容器分配的空间内如何对齐），默认 Stretch
        void HorizontalAlignment(gui::HorizontalAlignment value);
        gui::HorizontalAlignment HorizontalAlignment() const noexcept { return m_horizontalAlignment; }

        /// 垂直对齐方式，默认 Stretch
        void VerticalAlignment(gui::VerticalAlignment value);
        gui::VerticalAlignment VerticalAlignment() const noexcept { return m_verticalAlignment; }

        /// 外边距（控件与父容器或兄弟元素之间的距离），默认 0
        void Margin(Thickness value);
        Thickness Margin() const noexcept { return m_margin; }

        //==================== 视觉样式 ====================

        /// 控件可见性；Collapsed 不参与布局也不命中测试
        void Visibility(gui::Visibility value);
        gui::Visibility Visibility() const noexcept { return m_visibility; }

        /// 背景色
        void Background(Color value);
        Color Background() const noexcept { return m_background; }

        /// 边框颜色
        void BorderColor(Color value);
        Color BorderColor() const noexcept { return m_borderColor; }

        /// 边框厚度
        void BorderThickness(Thickness value);
        Thickness BorderThickness() const noexcept { return m_borderThickness; }

        /// 圆角半径，默认 0
        void CornerRadius(float value);
        float CornerRadius() const noexcept { return m_cornerRadius; }

        /// 不透明度，取值 [0,1]，默认 1
        void Opacity(float value);
        float Opacity() const noexcept { return m_opacity; }

        /// 是否裁剪到自身边界内，默认 false
        void ClipToBounds(bool value);

        /// 是否启用；禁用后不响应指针输入，默认 true
        void IsEnabled(bool value);
        bool IsEnabled() const noexcept { return m_enabled; }

        /// 是否参与命中测试，默认 true
        void IsHitTestVisible(bool value);
        bool IsHitTestVisible() const noexcept { return m_hitTestVisible; }

        //==================== 标识与内边距 ====================

        /// 控件名称（供父容器按名查找），默认空
        void Name(std::wstring value);
        std::wstring Name() const noexcept { return m_name; }

        /// 内边距（内容与控件边界之间的距离），默认 0
        void Padding(gui::Thickness value);
        gui::Thickness Padding() const noexcept { return m_padding; }

        //==================== 测量与排列 ====================

        /// 最近一次测量的结果（Measure 阶段算出的期望尺寸）
        Size DesiredSize() const noexcept { return m_desiredSize; }

        /// 父控件；未挂载到父容器时为 nullptr
        Control *Parent() const noexcept { return m_parent; }

        /// 已排列的实际宽度（最近一次 Arrange 的结果），只读
        double ActualWidth() const noexcept { return m_bounds.Width; }
        /// 已排列的实际高度（最近一次 Arrange 的结果），只读
        double ActualHeight() const noexcept { return m_bounds.Height; }
        /// 已排列的实际位置（相对父容器，最近一次 Arrange 的结果），只读
        Point ActualOffset() const noexcept { return Point{m_bounds.X, m_bounds.Y}; }

        /// 控件在屏幕上的位置（左上角 + 实际尺寸）。
        /// 已挂到窗口宿主时返回屏幕坐标；未挂载（无宿主）时返回根坐标系（客户区）中的绝对位置。
        Rect Bound() const;

        /// 测量：把期望尺寸换算成约束，调用 MeasureOverride，返回期望尺寸
        Size Measure(Size availableSize);

        /// 排列：设置最终位置/尺寸（相对父容器），并触发 ArrangeOverride 排列子元素。
        /// parentOrigin 是父容器在根坐标系中的绝对位置，用于换算本控件的根坐标（命中测试）。
        void Arrange(Rect finalRect, Point parentOrigin = Point{});

        /// 渲染：入口点。只对 IsRenderDirty() 的控件调 RenderOverride，然后清 dirty。
        /// RenderOverride 由子类 override：叶子控件画自己的 D2D 自绘内容，Panel 遍历子元素。
        void Render();

    protected:

        //==================== 挂载 ====================

        /// 挂到宿主上：创建视觉并触发首次布局/绘制
        void Attach(UiHost* host, winrt::Windows::UI::Composition::ContainerVisual visual);
        /// 从宿主摘除：释放视觉
        void Detach();

        bool IsAttached() const noexcept { return m_uiHost != nullptr; }

        //==================== Dirty 剪枝（性能优化）================

        /// 标记本控件需要重新 Measure，并冒泡到父容器
        void MarkMeasureDirty();
        /// 标记本控件需要重新 Arrange，并冒泡到父容器
        void MarkArrangeDirty();
        /// 标记本控件需要重新 Render（D2D 自绘内容）。不冒泡——每个控件独立追踪
        void MarkRenderDirty();

        /// 本控件或子树是否需要重新 Measure
        bool IsMeasureDirty() const noexcept { return m_measureDirty; }
        /// 本控件或子树是否需要重新 Arrange
        bool IsArrangeDirty() const noexcept { return m_arrangeDirty; }
        /// 本控件是否需要重新 Render（不看子元素）
        bool IsRenderDirty() const noexcept { return m_renderDirty; }

        //---------------- 失效 ----------------

        /// 期望尺寸或布局相关属性变化，请求重新布局
        void InvalidateMeasure();
		/// 仅请求重新布局（Measure/Arrange），不触发 Render
        void InvalidateLayout();
        /// 仅请求重绘
        void InvalidateRender();

        /// 清除本控件的 dirty 标志（在 Measure/Arrange 成功完成后调用）
        void ClearMeasureDirty() noexcept { m_measureDirty = false; }
        void ClearArrangeDirty() noexcept { m_arrangeDirty = false; }
        void ClearRenderDirty() noexcept { m_renderDirty = false; }

        //==================== 命中测试与输入 ====================

        /// 传入相对根控件的坐标，命中返回 this，否则返回 nullptr。
        /// 容器类（Panel）override 以递归命中子元素。
        virtual Control* HitTest(Point pointInRoot);

        void RaisePointerPressed(PointerArgs& args);
        void RaisePointerMoved(PointerArgs& args);
        void RaisePointerReleased(PointerArgs& args);

        const winrt::Windows::UI::Composition::ContainerVisual GetVisual() const
        {
            return m_visual;
        }

        //---------------- 子类实现 ----------------

        /// 根据可用空间计算期望尺寸；父容器通过 Measure 调用
        virtual Size MeasureOverride(Size availableSize);

        /// 排列传递的扩展点：在 finalSize（内容区尺寸，已扣除 padding）内定位子元素，
        /// 返回实际使用的内容尺寸。默认实现直接返回 finalSize；容器类（Panel）override
        /// 以驱动 Layout 排列子元素。
        /// rootOrigin 是内容区左上角在根坐标系中的绝对位置，供子元素换算根坐标。
        virtual Size ArrangeOverride(Size finalSize, Point rootOrigin);

        /// 渲染扩展点：
        ///   * 叶子控件（TextBlock / Image 等）override 这里画自己的 D2D 自绘内容
        ///   * Panel override 这里遍历 m_children 逐个 Render
        ///   * 基类默认空实现（既无自绘内容也无子元素）
        virtual void RenderOverride() {}

        virtual void OnAttached() {}
        virtual void OnDetached() {}

        virtual void OnPointerPressed(PointerArgs &args) { (void)args; }
        virtual void OnPointerMoved(PointerArgs &args) { (void)args; }
        virtual void OnPointerReleased(PointerArgs &args) { (void)args; }

    private:
        void EnsureVisual();
        void SyncVisual();
        /// 把 Background / BorderColor / BorderThickness / CornerRadius 同步到合成图元
        void SyncChrome();
        void RaisePointer(PointerArgs &args, void (Control::*handler)(PointerArgs &));

    protected:

        friend class Panel;  // Panel 需要通过 child.m_parent = this 设置父指针，让冒泡链路通
        friend class Window;
        friend class Dialog; // Dialog 与 Window 对齐，需要 Attach / MarkMeasureDirty / IsMeasureDirty 等受保护成员
        friend class CompositionHost; // Window / Dialog 共享的渲染宿主，需要 Attach / IsMeasureDirty / IsArrangeDirty

		UiHost* m_uiHost = nullptr;
        // 控件视觉。用 ShapeVisual 而不是 SpriteVisual：底色和边框是合成层图元，
        // 改颜色只改画刷，不需要重绘位图。
        winrt::Windows::UI::Composition::ContainerVisual m_parentVisual{nullptr};

        winrt::Windows::UI::Composition::ShapeVisual m_shapeVisual{nullptr};
        winrt::Windows::UI::Composition::CompositionSpriteShape m_chromeShape{nullptr};
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_chromeGeometry{nullptr};
        winrt::Windows::UI::Composition::CompositionColorBrush m_backgroundBrush{nullptr};
        winrt::Windows::UI::Composition::CompositionColorBrush m_borderBrush{nullptr};
        winrt::Windows::UI::Composition::SpriteVisual m_visual{ nullptr };

        // 尺寸约束
        double m_preferredWidth{NaN};
        double m_preferredHeight{NaN};
        double m_minWidth = 0.0;
        double m_maxWidth = PositiveInfinity;
        double m_minHeight = 0.0;
        double m_maxHeight = PositiveInfinity;

        // 对齐与边距
        gui::HorizontalAlignment m_horizontalAlignment = gui::HorizontalAlignment::Stretch;
        gui::VerticalAlignment m_verticalAlignment = gui::VerticalAlignment::Stretch;
        Thickness m_margin{};
        Thickness m_padding{};

        // 布局结果
        Rect m_bounds{}; // 相对父容器
        Point m_rootOrigin{}; // 本控件左上角在根坐标系中的绝对位置（命中测试用）
        Size m_desiredSize{};
        // 最近一次 Measure 使用的可用空间。Measure 结果依赖它：约束变了（Grid / Flex
        // 多趟测量：先宽松约束探测内容，再按最终约束重测）即使属性没变也必须重跑。
        Size m_lastMeasureAvailable{};
        bool m_hasMeasured = false;
        Control *m_parent = nullptr;

        // 视觉样式
        Color m_background{0, 0, 0, 0};
        Color m_borderColor{0, 0, 0, 0};
        Thickness m_borderThickness{};
        float m_cornerRadius = 0.0f;
        float m_opacity = 1.0f;

        // 标识
        std::wstring m_name{};

        // 状态
        gui::Visibility m_visibility = gui::Visibility::Visible;
        bool m_enabled = true;
        bool m_hitTestVisible = true;
        bool m_clipToBounds = false;

        // Dirty 标志（剪枝用）
        bool m_measureDirty = true;   // 构造后首次布局必须 Measure
        bool m_arrangeDirty = true;   // 构造后首次布局必须 Arrange
        bool m_renderDirty = true;    // 构造后首次 Render 必须画（D2D surface 需初始化）
    };
} // namespace gui
