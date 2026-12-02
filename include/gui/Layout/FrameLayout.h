#pragma once

#include "gui/Core/Layout.h"

namespace gui
{
    /// 帧布局：所有子元素共享容器的整块空间（叠加，Z 顺序由添加顺序决定）。
    ///
    /// 参考 Windows.UI.Xaml.Controls.Canvas 的"叠加语义"，但对子元素按
    /// HorizontalAlignment / VerticalAlignment + Margin 自动定位与拉伸，
    /// 与 Layout 基类默认实现一致。若需要 Canvas 那样的绝对坐标定位，
    /// 把子元素 HorizontalAlignment = Left + Margin 或自定义 Layout 即可。
    ///
    /// IndexBasedLayoutOrientation = None（子元素不按索引方向排列，而是全部叠加）。
    /// Collapsed 子元素跳过。
    ///
    /// 一个 FrameLayout 实例可被多个 Panel 共享（1 : N）。
    /// 必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/FrameLayout.cpp。
    class FrameLayout : public Layout
    {
    public:
        FrameLayout();
        ~FrameLayout() override;

    protected:
        // 直接使用 Layout 基类的默认 MeasureOverride / ArrangeOverride：
        //   Measure  — 所有可见子元素共享 availableSize，期望尺寸取最大子元素（含 margin）
        //   Arrange  — 所有可见子元素放进 finalSize，按对齐方式 + Margin 定位
        // 这里只做 override 声明 + 空实现，使语义显式化，不引入额外行为差异。
        Size MeasureOverride(LayoutContext &context, Size availableSize) override;
        Size ArrangeOverride(LayoutContext &context, Size finalSize) override;
    };
} // namespace gui
