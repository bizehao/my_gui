#pragma once

#include "gui/Core/Control.h"
#include <vector>
#include <span>

namespace gui
{
    /// 内容容器基类：为 Panel / ScrollView / Card 等承载子元素的控件提供挂接能力。
    ///
    /// Yoga 子列表是本类唯一的子控件来源：LinkChild / UnlinkChild 负责建立与解除
    /// 父子关系（含父指针与 Yoga 节点），Children() 直接按 Yoga 顺序枚举子控件，
    /// 因此子类不需要再自己维护一份子元素列表或重写 Children()。
    ///
    ///   LinkChild(child);     // 纳入逻辑子树并挂上视觉（已挂载时）
    ///   UnlinkChild(child);   // 移出逻辑子树并摘下视觉
    class ContentControl : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        ~ContentControl() override;

        /// 接收并持有 child。多子容器可重复添加；单内容容器已有内容时返回 false。
        /// 具体容器负责保存 shared_ptr，并通过 LinkChild 建立逻辑与视觉父子关系。
        /// 默认拒绝：TreeView 等内部管理子结构的容器不开放任意标记子元素。
        virtual bool TryAddChild(std::shared_ptr<Control>) { return false; }

        /// 是否裁剪超出容器边界的子元素，默认 true；纯视觉属性，不影响布局。
        static const DependencyProperty& ClipToBoundsProperty();
        void ClipToBounds(bool value);
        bool ClipToBounds() const;

        /// 枚举参与渲染的逻辑子控件，供递归失效等基类行为遍历。
        void VisitTree(const VisitTreeFun& visitor) override;

        /// 子控件列表：以 Yoga 子节点顺序为唯一来源，子类无需再实现。
        /// 返回裸指针视图（容器自己持有 shared_ptr 所有权）。
        std::span<Control* const> Children() const;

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

        /// 把 child 纳入本容器的逻辑子树：建立 Yoga 父子关系（唯一入口）；
        /// 自身已挂载时同时创建其视觉。index 非末尾时按该位置插入 Yoga 子列表。
        void LinkChild(Control& child, std::size_t index = kAppendChild);

        /// 把 child 移出本容器的逻辑子树：解除 Yoga 父子关系并摘掉视觉。
        void UnlinkChild(Control& child);

        static constexpr std::size_t kAppendChild = static_cast<std::size_t>(-1);

    private:
        /// 按 ClipToBounds 与当前视觉尺寸设置 / 清除 elementVisual 的裁剪。
        void SyncClip();

    protected:
        /// 内容容器可以承载 Yoga 子节点（不注册 measure 回调）
        bool IsLayoutContainer() const noexcept override { return true; }

    private:
        /// Children() 的视图缓存：与 Yoga 子列表同步，惰性重建
        mutable std::vector<Control*> m_childrenView;
        mutable bool m_childrenViewDirty = true;
    };
} // namespace gui
