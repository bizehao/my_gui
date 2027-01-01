#pragma once

#include "gui/Core/ContentControl.h"

#include <memory>
#include <span>
#include <vector>

namespace gui
{
    /// 两栏分隔容器：两个子面板 + 中间可拖动的分隔条。
    ///
    /// 参考 WinForms 的 SplitContainer 与 WinUI 的 GridSplitter 组合：
    ///   * 第一栏长度由 SplitOffset（DIP）决定，第二栏自动填满剩余空间；
    ///   * 拖动分隔条实时修改 SplitOffset，并受 MinPane1Length / MinPane2Length 约束；
    ///   * 分隔条本身是叠在内容之上的合成图元（不参与 Yoga 布局），
    ///     命中测试时优先由本控件接收，因此拖动不会被下面的面板抢走；
    ///   * 支持 Horizontal（左右两栏，分隔条竖直）与 Vertical（上下两栏，分隔条水平）。
    ///
    /// 注意：主方向尺寸由本控件接管，请勿再给 Pane1 设置同方向的固定尺寸。
    class SplitContainer final : public ContentControl
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(ContentControl)

    public:
        static const DependencyProperty &OrientationProperty;
        static const DependencyProperty &SplitOffsetProperty;
        static const DependencyProperty &SplitterWidthProperty;
        static const DependencyProperty &MinPane1LengthProperty;
        static const DependencyProperty &MinPane2LengthProperty;

        SplitContainer();
        ~SplitContainer() override;

        SplitContainer(const SplitContainer &) = delete;
        SplitContainer &operator=(const SplitContainer &) = delete;

        //==================== 面板 ====================

        void Pane1(std::shared_ptr<Control> pane);
        Control *Pane1() const noexcept { return m_pane1.get(); }

        void Pane2(std::shared_ptr<Control> pane);
        Control *Pane2() const noexcept { return m_pane2.get(); }

        //==================== 方向 / 指标 ====================

        /// 排列方向：Horizontal = 左右两栏；Vertical = 上下两栏
        void Orientation(gui::Orientation value);
        gui::Orientation Orientation() const noexcept { return GetValue<gui::Orientation>(OrientationProperty); }

        /// 第一栏长度（DIP，主方向）。拖动分隔条会实时修改它；写入值会被夹紧到合法区间。
        void SplitOffset(float value);
        float SplitOffset() const noexcept { return GetValue<float>(SplitOffsetProperty); }

        /// 分隔条粗细（DIP，静止时显示为细线，悬停 / 拖动时加粗）
        void SplitterWidth(float value);
        float SplitterWidth() const noexcept { return GetValue<float>(SplitterWidthProperty); }

        /// 第一栏最小长度（DIP）
        void MinPane1Length(float value);
        float MinPane1Length() const noexcept { return GetValue<float>(MinPane1LengthProperty); }

        /// 第二栏最小长度（DIP）
        void MinPane2Length(float value);
        float MinPane2Length() const noexcept { return GetValue<float>(MinPane2LengthProperty); }

        //==================== 容器 ====================

        /// 按顺序接收两个子元素：第一个进 Pane1，第二个进 Pane2；
        /// 两栏都已占满（或同一个控件重复添加）时返回 false。
        bool TryAddChild(std::shared_ptr<Control> child) override;

        /// 分隔条区域优先命中本控件，其余交给两个面板
        Control *HitTest(Point pointInRoot) override;

        /// 悬停 / 拖动分隔条时显示双向调整光标：左右两栏 ↔，上下两栏 ↕
        HCURSOR CursorOverride(Point pointInRoot) const override;

    protected:
        void OnLayoutApplied() override;
        void OnAttached() override;
        void OnDetached() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerExited() override;
        void OnPointerReleased(PointerArgs &args) override;

    private:
        bool IsHorizontal() const noexcept { return Orientation() == gui::Orientation::Horizontal; }
        void SyncLayoutStyle();

        /// 内容区主方向长度（DIP）
        float ContentLength() const;
        /// 内容区原点（边框 + 内边距，DIP）
        float ContentOriginMain() const;

        float ClampOffset(float value) const;

        /// 把主方向尺寸写回两个面板的依赖属性。
        void ApplyPaneSizes();

        /// 按 pane1 → pane2 顺序重建 Yoga / 视觉子节点
        void RebuildPanes();

        /// 本地坐标是否落在分隔条（含可抓取的容差）上
        bool IsOnSplitter(const Point &local) const;

        void EnsureSplitterVisual();
        void UpdateSplitterVisual();

        std::shared_ptr<Control> m_pane1;
        std::shared_ptr<Control> m_pane2;

        bool m_dragging = false;
        bool m_hoverSplitter = false;

        winrt::Windows::UI::Composition::ShapeVisual m_splitterVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_splitterGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionColorBrush m_splitterBrush{ nullptr };
    };
} // namespace gui
