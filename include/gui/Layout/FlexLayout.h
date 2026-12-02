#pragma once

#include "gui/Core/Layout.h"

#include <yoga/Yoga.h>

#include <unordered_map>
#include <vector>

namespace gui
{
    /// 主轴方向
    enum class FlexDirection
    {
        Row,
        Column,
        RowReverse,
        ColumnReverse,
    };

    /// 换行策略
    enum class FlexWrap
    {
        NoWrap,
        Wrap,
        WrapReverse,
    };

    /// 主轴剩余空间的分配方式
    enum class FlexJustify
    {
        Start,
        End,
        Center,
        SpaceBetween,
        SpaceAround,
        SpaceEvenly,
    };

    /// 交叉轴对齐方式（AlignItems / AlignContent / 子元素 AlignSelf 共用）
    enum class FlexAlign
    {
        Auto,        ///< 仅 AlignSelf 有意义：交由容器 AlignItems 决定
        Start,
        End,
        Center,
        Stretch,
        Baseline,
        SpaceBetween, ///< 仅 AlignContent 有意义
        SpaceAround,  ///< 仅 AlignContent 有意义
    };

    /// Flex 布局（基于 Yoga）。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.FlexLayout，布局计算交给 Yoga：
    ///   * 容器属性：Direction / Wrap / JustifyContent / AlignItems / AlignContent / RowGap / ColumnGap
    ///   * 子元素属性（等价 WinUI 的附加属性，按控件挂在本 Layout 上）：
    ///     SetGrow / SetShrink / SetBasis / SetBasisAuto / SetAlignSelf
    ///   * 子元素自身的 PreferredWidth/Height、Min/Max、Margin、Visibility 会自动同步；
    ///     未显式设置 AlignSelf 时，交叉轴对齐取子元素的 HorizontalAlignment / VerticalAlignment。
    ///
    /// 子元素的期望尺寸通过 Yoga 的 measure 回调得到（内部调 Control::Measure），
    /// 因此多趟测量（auto 尺寸探测）是安全的。
    ///
    /// 一个 FlexLayout 实例可被多个 Panel 共享（1 : N）；子元素附加属性按控件存储，
    /// 控件从子元素集合移除时对应属性会被清理。
    ///
    /// 必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/Layout/FlexLayout.cpp。
    class FlexLayout final : public Layout
    {
    public:
        FlexLayout();
        ~FlexLayout() override;

        FlexLayout(const FlexLayout &) = delete;
        FlexLayout &operator=(const FlexLayout &) = delete;

        //==================== 容器属性 ====================

        /// 主轴方向，默认 Row
        FlexDirection Direction() const noexcept;
        void Direction(FlexDirection value);

        /// 换行策略，默认 NoWrap
        FlexWrap Wrap() const noexcept;
        void Wrap(FlexWrap value);

        /// 主轴对齐，默认 Start
        FlexJustify JustifyContent() const noexcept;
        void JustifyContent(FlexJustify value);

        /// 单行内交叉轴对齐，默认 Stretch
        FlexAlign AlignItems() const noexcept;
        void AlignItems(FlexAlign value);

        /// 多行时行与行之间的对齐，默认 Start
        FlexAlign AlignContent() const noexcept;
        void AlignContent(FlexAlign value);

        /// 行间距（交叉轴方向的行与行之间），默认 0
        float RowGap() const noexcept;
        void RowGap(float value);

        /// 列间距（主轴方向的子项之间），默认 0
        float ColumnGap() const noexcept;
        void ColumnGap(float value);

        //==================== 子元素属性（附加属性） ====================

        /// 主轴剩余空间的放大比例，默认 0（不放大）
        void SetGrow(Control &child, float value);

        /// 空间不足时的收缩比例，默认 1
        void SetShrink(Control &child, float value);

        /// 主轴基准尺寸（像素），默认 auto（由子元素自身尺寸决定）
        void SetBasis(Control &child, float pixels);

        /// 主轴基准尺寸恢复为 auto
        void SetBasisAuto(Control &child);

        /// 交叉轴对齐覆盖；Auto 表示沿用子元素自身的对齐方式
        void SetAlignSelf(Control &child, FlexAlign value);

    protected:
        Size MeasureOverride(LayoutContext &context, Size availableSize) override;
        Size ArrangeOverride(LayoutContext &context, Size finalSize) override;

    private:
        struct ChildNode
        {
            Control *control = nullptr;
            YGNodeRef node = nullptr;
        };

        struct ChildProps
        {
            float grow = 0.0f;
            float shrink = 1.0f;
            float basis = -1.0f; ///< < 0 表示 auto
            FlexAlign alignSelf = FlexAlign::Auto;
        };

        /// 把容器属性写入 Yoga 根节点
        void ApplyContainerStyle();
        /// 让 Yoga 子节点与当前可见子元素一一对应（数量/顺序变化时重建）
        void SyncChildren(LayoutContext &context);
        /// 把子元素的尺寸 / 边距 / 对齐 / flex 附加属性写入 Yoga 节点。
        /// arranging 为 true 时（排列阶段）交叉轴对齐为 Stretch 的子元素会放开该轴尺寸，
        /// 让 Yoga 拉伸到行交叉轴尺寸 —— 拉伸与否由 HorizontalAlignment / VerticalAlignment
        /// （或显式 SetAlignSelf）决定，而不是看是否设置了 PreferredWidth / Height。
        void ApplyChildStyle(ChildNode &entry, bool arranging);

        /// Yoga measure 回调：用 Control::Measure 在给定约束下测量子控件
        static YGSize MeasureChildCallback(YGNodeConstRef node,
                                           float width, YGMeasureMode widthMode,
                                           float height, YGMeasureMode heightMode);

        /// 释放整棵 Yoga 树
        void Reset();

        YGNodeRef m_root = nullptr;
        std::vector<ChildNode> m_children;
        std::unordered_map<Control *, ChildProps> m_childProps;

        FlexDirection m_direction = FlexDirection::Row;
        FlexWrap m_wrap = FlexWrap::NoWrap;
        FlexJustify m_justify = FlexJustify::Start;
        FlexAlign m_alignItems = FlexAlign::Stretch;
        FlexAlign m_alignContent = FlexAlign::Start;
        float m_rowGap = 0.0f;
        float m_columnGap = 0.0f;
    };
} // namespace gui
