#pragma once

#include "LayoutContext.h"

#include <functional>
#include <vector>

namespace gui
{
    /// 若布局按子元素索引顺序排列，指示其主轴方向；否则为 None。
    /// 参考 Microsoft.UI.Xaml.Controls.IndexBasedLayoutOrientation。
    enum class IndexBasedLayoutOrientation
    {
        None,
        Horizontal,
        Vertical,
    };

    /// 布局基类：为宿主容器测量并排列子元素。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.Layout。
    ///
    /// 不直接持有子元素；子元素由宿主容器（Panel）经 LayoutContext 提供。
    /// 一个 Layout 实例可同时挂在多个容器上（1 : N），失效时会通知所有引用它的容器。
    ///
    /// Layout 可直接实例化使用：默认实现为叠加 + 对齐布局（所有可见子元素共享容器空间，
    /// 各自按 Margin + HorizontalAlignment / VerticalAlignment 放置与拉伸）。
    /// 具体布局（如 StackLayout）继承 Layout，override MeasureOverride / ArrangeOverride 即可。
    /// 必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/Layout.cpp。
    class Layout
    {
    public:
        Layout();
        virtual ~Layout();

        Layout(const Layout &) = delete;
        Layout &operator=(const Layout &) = delete;

        //==================== 挂载到容器（1 : N） ====================

        /// 当 Layout 挂到一个容器时调用，初始化该容器相关的状态；
        /// 同一容器重复注册会被忽略。
        void InitializeForContext(LayoutContext &context);

        /// 当 Layout 从容器摘除时调用，清理该容器相关的状态
        void UninitializeForContext(LayoutContext &context);

        //==================== 布局入口（由容器在其 MeasureOverride/ArrangeOverride 中调用） ====================

        /// 测量：返回容器在 availableSize 下的期望尺寸；递归测量子元素
        Size Measure(LayoutContext &context, Size availableSize);

        /// 排列：在 finalSize 内定位子元素，返回实际使用的尺寸
        Size Arrange(LayoutContext &context, Size finalSize);

        //==================== 失效 ====================

        /// 使所有引用此 Layout 的容器测量失效（随后异步重新布局）
        void InvalidateMeasure();

        /// 使所有引用此 Layout 的容器排列失效（随后异步重新布局）
        void InvalidateArrange();

        //==================== 属性 ====================

        /// 按索引排列时的主轴方向，默认 None
        gui::IndexBasedLayoutOrientation IndexBasedLayoutOrientation() const noexcept;
        void IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation value);

        //==================== 事件 ====================

        /// 测量状态失效时触发
        std::function<void()> MeasureInvalidated;
        /// 排列状态失效时触发
        std::function<void()> ArrangeInvalidated;

    protected:
        //---------------- 子类扩展点（Core 系列） ----------------

        virtual void InitializeForContextCore(LayoutContext &context);
        virtual void UninitializeForContextCore(LayoutContext &context);

        /// 测量扩展点：默认实现逐个测量子元素（扣除各自 margin），
        /// 取所有子元素期望尺寸（含 margin）的最大值作为容器期望尺寸。
        /// 具体布局可 override 改变此行为。
        virtual Size MeasureOverride(LayoutContext &context, Size availableSize) = 0;
        /// 排列扩展点：默认实现把每个子元素放进 finalSize 的槽内，
        /// 按其 HorizontalAlignment / VerticalAlignment + Margin 定位并拉伸，
        /// Collapsed 子元素跳过。具体布局可 override 改变此行为。
        virtual Size ArrangeOverride(LayoutContext &context, Size finalSize) = 0;

    private:
        std::vector<LayoutContext *> m_contexts; // 引用此 Layout 的容器（弱引用，不拥有）；1 : N
        gui::IndexBasedLayoutOrientation m_indexBasedLayoutOrientation =
            gui::IndexBasedLayoutOrientation::None;
    };

} // namespace gui
