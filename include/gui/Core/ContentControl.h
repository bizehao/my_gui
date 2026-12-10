#pragma once

#include "gui/Core/Control.h"
#include <unordered_set>

namespace gui
{
    /// 内容容器基类：为 Panel / ScrollView / Card 等承载子元素的控件提供挂接能力。
    ///
    /// 子元素的父指针与视觉挂载都是 Control 的内部状态。C++ 规定派生类不能经 Control&
    /// 访问其 protected 成员，因此真正实现在 Control 的 protected 静态原语里；
    /// 这里只把「本控件作为父」这一步包成实例方法，供子类直接调用：
    ///
    ///   AttachChild(child);   // 建立父指针并挂到本控件的内容视觉下
    ///   DetachChild(child);   // 断开父指针并摘下视觉
    class ContentControl : public Control
    {
    public:
        /// 枚举参与渲染的逻辑子控件，供递归失效等基类行为遍历。
        void VisitTree(const std::function<void(Control&)>& visitor) override;
    protected:

        void OnAttached() override;
        void OnDetached() override;

        /// 把 child 挂到本控件的内容视觉（m_contentVisual）下：建立父指针并创建其视觉。
        void AttachChild(Control& child);

        /// 从本控件摘下 child：断开父指针并释放其视觉。
        void DetachChild(Control& child);

        /// 内容容器可以承载 Yoga 子节点（不注册 measure 回调）
        bool IsLayoutContainer() const noexcept override { return true; }

        void DispatchRender() override;

        std::unordered_set<Control*> m_attachedChildren;
    };
} // namespace gui
