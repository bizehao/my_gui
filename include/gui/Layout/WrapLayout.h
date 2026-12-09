#pragma once

#include "gui/Layout/StackLayout.h"

namespace gui
{
    /// 换行布局：子元素沿主轴依次排列，主轴空间不足时换到下一行/列。
    ///
    /// 参考 WPF WrapPanel / WinUI VariableSizedWrapGrid（但子元素尺寸由内容决定）。
    ///   * Orientation = Horizontal（默认）：从左到右排列，宽度不足换行；
    ///   * Orientation = Vertical：从上到下排列，高度不足换列。
    ///
    /// 子元素按自然尺寸测量（主轴无限/交叉轴无限），行高（横向）或列宽（纵向）
    /// 由该行/列中最大的子元素决定；行内子元素按自身 HorizontalAlignment /
    /// VerticalAlignment + Margin 在交叉轴对齐或拉伸。Collapsed 子元素跳过。
    ///
    /// 与 FlexLayout 相比不做弹性伸缩（无 Grow / Shrink / Basis），仅按内容尺寸排布，
    /// 适合标签流、图集、大量等尺寸单元的网格化展示。
    ///
    /// 一个 WrapLayout 实例可被多个 Panel 共享（1 : N）。必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/Layout/WrapLayout.cpp。
    class WrapLayout final : public Layout
    {
    public:
        WrapLayout();
        ~WrapLayout() override;

        WrapLayout(const WrapLayout &) = delete;
        WrapLayout &operator=(const WrapLayout &) = delete;

        //==================== 属性 ====================

        /// 排列方向，默认 Horizontal（横向排列、纵向换行）
        gui::Orientation Orientation() const noexcept;
        void Orientation(gui::Orientation value);

        /// 行间距（横向排列时行与行之间、纵向排列时列与列之间），默认 0；负值按 0 处理
        float RowGap() const noexcept;
        void RowGap(float value);

        /// 列间距（横向排列时同一行内子项之间、纵向排列时同一列内子项之间），默认 0；负值按 0 处理
        float ColumnGap() const noexcept;
        void ColumnGap(float value);

    protected:
        Size MeasureOverride(LayoutContext &context, Size availableSize) override;
        Size ArrangeOverride(LayoutContext &context, Size finalSize) override;

    private:
        gui::Orientation m_orientation = gui::Orientation::Horizontal;
        float m_rowGap = 0.0f;
        float m_columnGap = 0.0f;
    };
} // namespace gui
