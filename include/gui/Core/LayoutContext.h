#pragma once

#include "gui/Core/Control.h"

#include <memory>
#include <span>

namespace gui
{
    /// 布局上下文：Layout 与宿主容器（Panel）之间的桥梁。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.LayoutContext。
    /// Layout 通过它访问子元素，并在自身失效时通知宿主重新布局。
    /// 通常由 Panel 的私有 Context 实现，一个 Layout 可同时挂在多个容器上（1 : N）。
    class LayoutContext
    {
    public:
        virtual ~LayoutContext() = default;

        /// 请求宿主重新测量（由 Layout.InvalidateMeasure 触发）
        virtual void InvalidateMeasure() = 0;

        /// 请求宿主重新排列（由 Layout.InvalidateArrange 触发）
        virtual void InvalidateArrange() = 0;

        /// 宿主容器当前的子元素集合（Collapsed 元素是否跳过由具体 Layout 决定）
        virtual std::span<const std::shared_ptr<Control>> Children() const = 0;

        /// 宿主容器内容区左上角在根坐标系中的绝对位置。
        /// 布局排列子元素时把它作为 parentOrigin 传入 Control::Arrange，
        /// 保证子元素的根坐标（m_rootOrigin，命中测试用）正确。默认原点。
        virtual Point LayoutOrigin() const noexcept { return Point{}; }

        /// 按指定约束测量子项并返回其期望尺寸。
        /// 与直接调 Control::Measure 的差别：约束与上次不同时子项会强制重新测量
        /// （Control::Measure 的缓存按「dirty + 可用空间」判定）。
        /// 供 Grid / Flex 这类多趟测量算法使用：先用宽松约束探测内容（如
        /// Size{PositiveInfinity, PositiveInfinity} 求 max-content），再按最终约束重测。
        /// 注意最后一次调用的结果会留在子项 DesiredSize 上，供后续 Arrange 使用 ——
        /// 因此排列前应以最终槽位约束再测一次。
        Size MeasureChild(Control &child, Size availableSize)
        {
            child.Measure(availableSize);
            return child.DesiredSize();
        }
    };
} // namespace gui
