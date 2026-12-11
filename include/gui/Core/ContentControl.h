#pragma once

#include "gui/Core/Control.h"
#include <vector>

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
        ~ContentControl() override;
        /// 枚举参与渲染的逻辑子控件，供递归失效等基类行为遍历。
        void VisitTree(const std::function<void(Control&)>& visitor) override;
    protected:

        void OnAttached() override;
        void OnDetached() override;

        /// 子控件 ZIndex 变化：重排视觉叠放
        void OnChildZIndexChanged(Control& child) override;

        /// 按 ZIndex 重排子元素视觉叠放（稳定排序，不改变 Yoga / 添加顺序）
        void SyncVisualOrder();

        /// 把 child 挂到本控件的内容视觉（m_contentVisual）下：建立父指针并创建其视觉。
        void AttachChild(Control& child);

        /// 从本控件摘下 child：断开父指针并释放其视觉。
        void DetachChild(Control& child);

        /// 内容容器可以承载 Yoga 子节点（不注册 measure 回调）
        bool IsLayoutContainer() const noexcept override { return true; }

        void DispatchRender() override;

        /// 按挂接顺序保存子控件：顺序决定 Yoga 子节点顺序与视觉叠放顺序，
        /// 不能使用无序容器，否则每次启动布局顺序可能不同
        std::vector<Control*> m_attachedChildren;
    };
} // namespace gui
