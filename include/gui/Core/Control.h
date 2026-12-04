#pragma once

#include "Types.h"
#include "Style.h"

#include <winrt/Windows.UI.Composition.h>
#include "UiHost.h"
#include <memory>
#include <functional>
#include <limits>
#include <optional>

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

        //==================== 伪类与样式 ====================

        /// 当前伪类状态集合（PointerOver / Pressed / Disabled 的组合）
        PseudoClass PseudoClasses() const noexcept { return m_pseudoClasses; }

        /// 是否处于指定伪类
        bool HasPseudoClass(PseudoClass value) const noexcept
        {
            return PseudoClassContains(m_pseudoClasses, value);
        }

        /// 应用四态样式表。
        /// 只覆盖样式中显式声明过的项；其余回退到 Normal 或应用样式时的基线。
        /// 之后显式调用 Background / BorderColor / BorderThickness / CornerRadius / Opacity
        /// 会覆盖对应项（例如自定义底色的控件自行派生悬停 / 按下色）。
        void Style(ControlStyle style);

        /// 是否已应用样式表
        bool HasStyle() const noexcept { return m_hasStyle; }

        //==================== 视觉效果 ====================

        /// 投影：模糊半径 / 不透明度 / Y 偏移（像素）。blurRadius <= 0 关闭投影。
        void Shadow(float blurRadius, float opacity = 0.22f, float offsetY = 4.0f);
        void ClearShadow();

        /// 毛玻璃：用系统 HostBackdrop 模糊窗口背后的内容，强度由系统决定；radius <= 0 关闭。
        /// 需要 Background 半透明才能看到模糊层，例如 Color{0x59, 0xFF, 0xFF, 0xFF}。
        void BackdropBlur(float radius);
        float BackdropBlur() const noexcept { return m_backdropBlur; }
        void ClearBackdropBlur();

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

        /// 本控件左上角在根坐标系中的绝对位置（命中测试 / 转本地坐标用），只读
        Point RootOrigin() const noexcept { return m_rootOrigin; }

        /// 控件在屏幕上的位置（左上角 + 实际尺寸）。
        /// 已挂到窗口宿主时返回物理像素屏幕矩形；未挂载（无宿主）时返回 DIP 根坐标矩形。
        Rect Bound() const;

        /// 测量：把期望尺寸换算成约束，调用 MeasureOverride，返回期望尺寸
        Size Measure(Size availableSize);

        /// 排列：设置最终位置/尺寸（相对父容器），并触发 ArrangeOverride 排列子元素。
        /// parentOrigin 是父容器在根坐标系中的绝对位置，用于换算本控件的根坐标（命中测试）。
        void Arrange(Rect finalRect, Point parentOrigin = Point{});

        /// 渲染：入口点。只对 IsRenderDirty() 的控件调 RenderOverride，然后清 dirty。
        /// RenderOverride 由子类 override：叶子控件画自己的 D2D 自绘内容，Panel 遍历子元素。
        void Render();

        //==================== 附加属性 / 行为 ====================

        /// 控件内容层的合成视觉；未挂载时为空。
        /// 附加属性可以通过它拿到视觉做动画，无需访问 Control 私有成员。
        const winrt::Windows::UI::Composition::ContainerVisual GetVisual() const
        {
            return m_visual;
        }

        /// 伪类变化观察者（供附加属性 / 行为监听，例如悬停缩放）。
        /// 单槽位：后设置会覆盖前一个；传 nullptr 清除。
        void SetPseudoClassObserver(std::function<void(Control &, PseudoClass, bool)> observer);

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

        /// 枚举参与渲染的逻辑子控件，供递归失效等基类行为遍历。
        virtual void VisitChildren(const std::function<void(Control &)> &visitor);

        //---------------- 失效 ----------------

        /// 期望尺寸或布局相关属性变化，请求重新布局
        void InvalidateMeasure();
		/// 仅请求重新布局（Measure/Arrange），不触发 Render
        void InvalidateLayout();
        /// 仅请求重绘
        void InvalidateRender();
        /// 递归标记本控件及整棵子树需要重绘；容器通过 VisitChildren 提供逻辑子控件。
        /// DPI 变化时 DIP 布局尺寸不变，但位图物理像素尺寸 = DIP * scale 变了，必须整树重画。
        void InvalidateRenderSubtree();

        /// 递归把整棵子树的视觉几何按当前 DPI 重新换算成物理像素，并标记重绘。
        /// 视觉树一律物理像素、根视觉不缩放，所以 DPI 变化时即使 DIP 布局不变，
        /// 每个视觉的 Offset/Size、padding 绑定、阴影与圆角也都必须重算。
        /// 子树遍历与 InvalidateRenderSubtree 一样走 VisitChildren。
        void SyncVisualRecursive();

        /// 当前宿主的 DPI 缩放系数（dpi/96）；未挂载返回 1。
        /// 布局统一 DIP，绘制位图按物理像素，控件 Render 时把它传给 SurfaceDrawScope。
        float DpiScale() const noexcept;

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
        void RaisePointerWheel(PointerWheelArgs& args);

        //==================== 样式解析 ====================

        /// 设置 / 清除一个伪类，自动重新解析样式并请求重绘。
        /// IsEnabled(false) 会自动维护 Disabled；PointerOver / Pressed 由具体控件维护。
        void SetPseudoClass(PseudoClass value, bool on);

        /// 当前命中状态下样式声明的前景色；样式没有声明前景时返回 nullopt
        std::optional<Color> StyledForeground() const noexcept { return m_styledForeground; }

        /// 背景是否被显式设置过（此时控件应自行派生悬停 / 按下色，避免被样式覆盖）
        bool IsBackgroundOverridden() const noexcept { return m_backgroundOverridden; }

        /// 样式解析完成后的扩展点（例如 Button 在自定义背景时同步派生色到画刷）
        virtual void OnStyleApplied() {}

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
        /// 默认按本地坐标维护 PointerOver 伪类（容器可覆盖，但建议调用基类实现）
        virtual void OnPointerMoved(PointerArgs &args);
        virtual void OnPointerReleased(PointerArgs &args) { (void)args; }
        virtual void OnPointerWheel(PointerWheelArgs &args) { (void)args; }

        //==================== 键盘 / IME / 窗口焦点 ====================
        // 仅当控件通过 UiHost::SetKeyboardTarget 登记为键盘目标时才会收到这些回调；
        // TextBox 等输入控件在 focus() 里登记、blur() 里解除。
        virtual void OnKeyDown(UINT vk) { (void)vk; }
        virtual void OnChar(UINT code) { (void)code; }
        virtual void OnImeStart() {}
        /// 宿主窗口失焦时键盘目标一并失焦；控件自己要清掉选区、关光标闪烁。
        virtual void OnHostBlur() {}

    private:
        void EnsureVisual();
        void SyncVisual();
        /// 把解析后的背景 / 边框 / 圆角同步到合成图元
        void SyncChrome();
        /// 刷新内容视觉的 padding 绑定（物理像素）；padding 或 DPI 变化时调用
        void SyncContentPadding();
        void RaisePointer(PointerArgs &args, void (Control::*handler)(PointerArgs &));

        /// 按 Disabled > Pressed > PointerOver > Normal 取当前命中的样式
        const PseudoStyle &ActivePseudoStyle() const noexcept;

        /// 解析最终生效的视觉值（显式属性 > 命中状态 > Normal > 基线）
        Color ResolvedBackground() const noexcept;
        Color ResolvedBorderColor() const noexcept;
        Thickness ResolvedBorderThickness() const noexcept;
        float ResolvedCornerRadius() const noexcept;
        float ResolvedOpacity() const noexcept;

        /// 重新解析样式并同步到合成图元
        void ApplyStyle();

        /// 把投影配置同步到合成视觉
        void ApplyShadow();
        /// 创建 / 更新毛玻璃效果
        void ApplyBackdropBlur();

    protected:

        friend class Panel;  // Panel 需要通过 child.m_parent = this 设置父指针，让冒泡链路通
        friend class ScrollView; // 单内容容器：同样需要给内容子元素设置父指针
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

        // 伪类 / 样式
        ControlStyle m_style{};
        bool m_hasStyle = false;
        PseudoClass m_pseudoClasses = PseudoClass::None;
        /// 伪类变化观察者（附加行为使用，默认空）
        std::function<void(Control &, PseudoClass, bool)> m_pseudoClassObserver{};
        std::optional<Color> m_styledForeground{};
        // 应用样式时的基线（样式没声明、且属性也没显式覆盖时的兜底）
        Color m_styleBaseBackground{};
        Color m_styleBaseBorderColor{};
        Thickness m_styleBaseBorderThickness{};
        float m_styleBaseCornerRadius = 0.0f;
        float m_styleBaseOpacity = 1.0f;
        // 属性是否被显式设置过（显式设置优先于样式）
        bool m_backgroundOverridden = false;
        bool m_borderColorOverridden = false;
        bool m_borderThicknessOverridden = false;
        bool m_cornerRadiusOverridden = false;
        bool m_opacityOverridden = false;

        // ShapeVisual 没有 Shadow 属性：用独立的 SpriteVisual 承载投影，放在 chrome 下面，
        // 圆角轮廓由一张 D2D 绘制的遮罩表面提供。不包裹内容，避免悬浮重绘时整层重新拍平。
        winrt::Windows::UI::Composition::SpriteVisual m_shadowVisual{ nullptr };
        winrt::Windows::UI::Composition::DropShadow m_dropShadow{ nullptr };
        // 圆角遮罩：离屏 ShapeVisual -> CompositionVisualSurface -> SurfaceBrush -> DropShadow.Mask
        winrt::Windows::UI::Composition::ShapeVisual m_shadowMaskVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionSpriteShape m_shadowMaskShape{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_shadowMaskGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionVisualSurface m_shadowMaskSurface{ nullptr };
        winrt::Windows::UI::Composition::CompositionSurfaceBrush m_shadowMaskBrush{ nullptr };
        int32_t m_shadowMaskWidth = 0;
        int32_t m_shadowMaskHeight = 0;
        float m_shadowBlurRadius = 0.0f;
        float m_shadowOpacity = 0.22f;
        float m_shadowOffsetY = 4.0f;

        // 毛玻璃：HostBackdropBrush 只能挂在 SpriteVisual 上，因此用独立视觉 + 圆角裁剪
        float m_backdropBlur = 0.0f;
        winrt::Windows::UI::Composition::SpriteVisual m_glassVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionGeometricClip m_glassClip{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_glassClipGeometry{ nullptr };

        // 内容视觉的 padding 绑定。参数是物理像素，DPI 变化时用 SetScalarParameter 原地更新，
        // 不必重建表达式动画。
        winrt::Windows::UI::Composition::ExpressionAnimation m_contentSizeExpr{ nullptr };
        winrt::Windows::UI::Composition::ExpressionAnimation m_contentOffsetExpr{ nullptr };
        winrt::Windows::UI::Composition::CompositionBrush m_glassBrush{ nullptr };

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
