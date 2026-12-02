#pragma once

#include "gui/Core/Layout.h"

namespace gui
{
    /// 堆叠方向
    enum class Orientation
    {
        Horizontal,
        Vertical,
    };

    /// 堆叠布局：子元素沿主轴依次排列，间距固定。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.StackLayout。
    /// 主轴方向由 Orientation 决定；交叉轴上每个子元素按其
    /// HorizontalAlignment / VerticalAlignment + Margin 定位与拉伸。
    /// Collapsed 子元素跳过，不计入间距。
    ///
    /// 一个 StackLayout 实例可被多个 Panel 共享（1 : N）。
    /// 必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/StackLayout.cpp。
    class StackLayout : public Layout
    {
    public:
        StackLayout();
        ~StackLayout() override;

        //==================== 属性 ====================

        /// 主轴方向，默认 Vertical
        gui::Orientation Orientation() const noexcept;
        void Orientation(gui::Orientation value);

        /// 子元素之间的间距（主轴方向），默认 0；负值按 0 处理
        float Spacing() const noexcept;
        void Spacing(float value);

    protected:
        Size MeasureOverride(LayoutContext &context, Size availableSize) override;
        Size ArrangeOverride(LayoutContext &context, Size finalSize) override;

    private:
        gui::Orientation m_orientation = gui::Orientation::Vertical;
        float m_spacing = 0.0f;
    };
} // namespace gui
