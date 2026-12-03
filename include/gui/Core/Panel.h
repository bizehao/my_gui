#pragma once

#include "gui/Core/Control.h"
#include "gui/Core/Layout.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace gui
{
    /// 容器控件：整合 WinUI3 的 Panel 与 LayoutPanel。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.Panel 与 LayoutPanel：
    ///   * Panel：持有子元素集合，并负责组合视觉的父子关系；
    ///   * LayoutPanel：持有一个可替换的 Layout，在 MeasureOverride / ArrangeOverride 中驱动它。
    ///
    /// Panel 自身不实现 LayoutContext；它内部持有一个私有 Context
    /// （实现在 src/Panel.cpp），把子元素集合与绝对原点暴露给 Layout，并在 Layout 失效时回调 Panel。
    /// 一个 Panel 持有一个 Layout；同一个 Layout 实例可被多个 Panel 共享（1 : N）。
    /// 必须在 UI 线程使用。
    ///
    /// 本头文件只声明接口；实现见 src/Panel.cpp。
    class Panel : public Control
    {
    public:
        Panel();
        ~Panel() override;

        //==================== 子元素 ====================

        /// 添加子元素（已存在则忽略）；若 Panel 已挂载，会把该子元素视觉挂到自身视觉下
        void AddChild(std::shared_ptr<Control> child);
        /// 按指针移除子元素（释放其视觉父子关系）
        void RemoveChild(Control *child);
        /// 移除所有子元素
        void ClearChildren();
        /// 子元素数量
        std::size_t ChildCount() const noexcept;
        /// 按下标取子元素，越界返回 nullptr
        Control *GetChild(std::size_t index) const noexcept;

        /// 命中测试：后添加的子元素在上层优先命中，都不命中再测试自身
        Control *HitTest(Point pointInRoot) override;

        //==================== 布局 ====================

        /// 设置布局：先从旧布局摘除自身，再挂到新布局。传 nullptr 退化为不排列子元素。
        void Layout(std::shared_ptr<gui::Layout> layout);
        /// 当前布局（不持有所有权），未设置返回 nullptr
        gui::Layout *Layout() const noexcept { return m_layout.get(); }

    protected:
        void VisitChildren(const std::function<void(Control &)> &visitor) override;
        Size MeasureOverride(Size availableSize) override;
        Size ArrangeOverride(Size finalSize, Point rootOrigin) override;
        void RenderOverride() override;

        void OnAttached() override;
        void OnDetached() override;

    private:
        class Context; ///< 私有布局上下文（实现 LayoutContext），定义见 Panel.cpp

        void AttachChildVisual(Control &child);
        void DetachChildVisual(Control &child);
        /// 供内部 Context 在 Layout 失效时调用，请求宿主下一帧重新布局
        void InvalidateMeasureFromContext();

        std::vector<std::shared_ptr<Control>> m_children;
        std::shared_ptr<gui::Layout> m_layout;
        Point m_layoutOrigin{}; ///< 最近一次 ArrangeOverride 收到的绝对原点，供 Context::LayoutOrigin 取用
        std::unique_ptr<Context> m_context; ///< 桥接 Panel 与 Layout 的私有上下文
    };
} // namespace gui
