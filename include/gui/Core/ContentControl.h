#pragma once

#include "gui/Core/Control.h"
#include <vector>
#include <span>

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

        /// 是否裁剪超出容器边界的子元素，默认 true；纯视觉属性，不影响布局。
        static const DependencyProperty& ClipToBoundsProperty();
        void ClipToBounds(bool value);
        bool ClipToBounds() const;

        /// 枚举参与渲染的逻辑子控件，供递归失效等基类行为遍历。
        void VisitTree(const VisitTreeFun& visitor) override;

        virtual std::span<const std::shared_ptr<Control>> Children() const = 0;

        /// 命中的默认语义：先确认自己能命中，再把命中下发给子元素
        /// （后加入的子元素在上层，倒序遍历）。
        /// 需要自定义命中规则的容器（滚动条、分隔条、四叉树等）自行重写。
        Control *HitTest(Point pointInRoot) override;
    protected:

        /// 遍历子控件渲染：每个子控件自己判断自身 / 子树是否脏，未脏时 Render() 直接返回
        void DispatchRender() override;

        void OnAttached() override;
        void OnDetached() override;

        /// 子控件 ZIndex 变化：重排视觉叠放
        void OnChildZIndexChanged(Control& child) override;
        void OnVisualSizeChanged() override;

        /// 按 ZIndex 重排子元素视觉叠放（稳定排序，不改变 Yoga / 添加顺序）
        void SyncVisualOrder();

        /// 把 child 挂到本控件的内容视觉（m_contentVisual）下：建立父指针并创建其视觉。
        void AttachChild(Control& child);

        /// 从本控件摘下 child：断开父指针并释放其视觉。
        void DetachChild(Control& child);

    private:
        /// 按 ClipToBounds 与当前视觉尺寸设置 / 清除 elementVisual 的裁剪。
        void SyncClip();

    protected:
        /// 内容容器可以承载 Yoga 子节点（不注册 measure 回调）
        bool IsLayoutContainer() const noexcept override { return true; }
    };
} // namespace gui
