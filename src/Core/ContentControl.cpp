#include "gui/core/ContentControl.h"

#pragma once

#include "gui/Core/Control.h"

#include <algorithm>

namespace gui
{
    const DependencyProperty& ContentControl::ClipToBoundsProperty()
    {
        static const DependencyProperty p = DependencyProperty::Register<bool, ContentControl>(
            L"ClipToBounds", true, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&)
            {
                auto& control = static_cast<ContentControl&>(sender);
                if (control.IsAttached())
                {
                    control.SyncClip();
                }
            });
        return p;
    }

    void ContentControl::ClipToBounds(bool value) { SetValue(ClipToBoundsProperty(), value); }
    bool ContentControl::ClipToBounds() const { return GetValue<bool>(ClipToBoundsProperty()); }

    void ContentControl::SyncClip()
    {
        if (!ClipToBounds())
        {
            m_elementVisual.Clip(nullptr);
            return;
        }

        const float scale = DpiScale();
        const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };
        m_elementVisual.Clip(m_elementVisual.Compositor().CreateRectangleClip(
            0.0f, 0.0f, size.Width, size.Height));
    }

    void ContentControl::OnVisualSizeChanged()
    {
        SyncClip();
    }

    void ContentControl::LinkChild(Control& child, std::size_t index)
    {
        // Yoga 子列表是子控件的唯一来源：同一节点重复插入会破坏子列表，
        // 这里按「是否已挂在本节点下」去重，允许挂载前后各调用一次。
        if (YGNodeGetOwner(child.m_yogaNode) != m_yogaNode)
        {
            const std::size_t count = YGNodeGetChildCount(m_yogaNode);
            YGNodeInsertChild(m_yogaNode, child.m_yogaNode, index < count ? index : count);
            m_childrenViewDirty = true;
        }

        // 逻辑父子关系在挂接时立即建立：未挂载的 XML 树也能沿 Parent() 查资源。
        if (!child.IsAttached())
        {
            child.m_parent = this;
        }

        // 未挂载时由容器在 OnAttached 里统一补挂视觉；只有自身已挂载才真正建立视觉
        if (!IsAttached())
        {
            return;
        }

        child.Attach(m_uiHost, this, m_childrenVisual);

        // 有非 0 ZIndex 时按层级重排视觉叠放
        const bool needsOrder = std::ranges::any_of(Children(),
            [](Control* c) { return c->ZIndex() != 0; });
        if (needsOrder)
        {
            SyncVisualOrder();
        }
    }

    /// 从本控件摘下 child：断开父指针并释放其视觉。
    void ContentControl::UnlinkChild(Control& child)
    {
        YGNodeRemoveChild(m_yogaNode, child.m_yogaNode);
        m_childrenViewDirty = true;
        child.Detach();
        child.m_parent = nullptr;
    }

    Control* ContentControl::HitTest(Point pointInRoot)
    {
        // 自身不可见 / 不参与命中测试 → 整个子树都不参与
        Control* self = Control::HitTest(pointInRoot);
        if (!self)
        {
            return nullptr;
        }

        // 子元素后加入者在视觉上更靠上，倒序找第一个命中的
        const auto children = Children();
        for (auto it = children.rbegin(); it != children.rend(); ++it)
        {
            if (Control* hit = (*it)->HitTest(pointInRoot))
            {
                return hit;
            }
        }

        return self;
    }

    ContentControl::~ContentControl()
    {
       
    }

    void ContentControl::VisitTree(const VisitTreeFun& visitor)
    {
        visitor(*this);
        for (auto& child : Children())
        {
            child->VisitTree(visitor);
        }
    }

    std::span<Control* const> ContentControl::Children() const
    {
        if (m_childrenViewDirty)
        {
            const size_t childCount = YGNodeGetChildCount(m_yogaNode);
            m_childrenView.clear();
            m_childrenView.reserve(childCount);
            for (size_t i = 0; i < childCount; ++i)
            {
                auto* child = static_cast<Control*>(YGNodeGetContext(YGNodeGetChild(m_yogaNode, i)));
                assert(child);
                m_childrenView.push_back(child);
            }
            m_childrenViewDirty = false;
        }
        return std::span<Control* const>{ m_childrenView };
    }

    void ContentControl::DispatchRender()
    {
        for (auto& child : Children())
        {
            // 子控件自己判断「自身 / 子树是否脏」，未脏时 Render() 立即返回
            child->Render();
        }
    }

    void ContentControl::OnAttached()
    {
        for (Control* child : Children())
        {
            child->Attach(m_uiHost, this, m_childrenVisual);
        }

        const bool needsOrder = std::ranges::any_of(Children(),
            [](Control* c) { return c->ZIndex() != 0; });
        if (needsOrder)
        {
            SyncVisualOrder();
        }
    }

    void ContentControl::OnChildZIndexChanged(Control& child)
    {
        (void)child;
        SyncVisualOrder();
    }

    void ContentControl::SyncVisualOrder()
    {
        if (!IsAttached() || !m_childrenVisual || Children().empty())
        {
            return;
        }

        std::vector<Control*> ordered(Children().begin(), Children().end());

        // 稳定排序：ZIndex 相同时保持添加顺序（后添加者在上层）
        std::stable_sort(ordered.begin(), ordered.end(),
            [](Control* a, Control* b) { return a->ZIndex() < b->ZIndex(); });

        // childrenVisual 只承载子控件视觉：整体清空后自底向上重插，高 ZIndex 最终位于顶层
        m_childrenVisual.Children().RemoveAll();
        for (Control* child : ordered)
        {
            if (child->m_elementVisual)
            {
                m_childrenVisual.Children().InsertAtTop(child->m_elementVisual);
            }
        }
    }

    void ContentControl::OnDetached()
    {
        // 只摘视觉，保留 Yoga 子列表：子控件仍是本容器的逻辑子元素，
        // 重新挂载时由 OnAttached 按 Children() 一次性补回视觉。
        // （若在这里清空 Yoga，被复用的容器再次挂载时 Children() 就空了，
        //  例如虚拟列表回收行容器后整行内容不再渲染。）
        for (Control* child : Children())
        {
            child->Detach();
        }
    }
} // namespace gui
