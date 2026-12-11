#include "gui/core/ContentControl.h"

#pragma once

#include "gui/Core/Control.h"

#include <algorithm>

namespace gui
{
    void ContentControl::AttachChild(Control& child)
    {
        // 未挂载时由容器在 OnAttached 里统一补挂；只有自身已挂载才真正建立视觉

        // 保持挂接顺序（Yoga 子节点顺序 / 叠放顺序都依赖它），重复挂接同一子元素时忽略
        if (std::ranges::find(m_attachedChildren, &child) == m_attachedChildren.end())
        {
            m_attachedChildren.push_back(&child);
        }

        if (!IsAttached())
        {
            return;
        }
        else
        {
            child.m_parent = this;
            child.Attach(m_uiHost, m_contentVisual);
            // 同步 Yoga 父子关系：插入顺序即子元素顺序
            YGNodeInsertChild(m_yogaNode, child.m_yogaNode, YGNodeGetChildCount(m_yogaNode));

            child.MarkRenderDirty();

            // 有非 0 ZIndex 时按层级重排视觉叠放
            const bool needsOrder = std::ranges::any_of(m_attachedChildren,
                [](Control* c) { return c->ZIndex() != 0; });
            if (needsOrder)
            {
                SyncVisualOrder();
            }
        }
    }

    /// 从本控件摘下 child：断开父指针并释放其视觉。
    void ContentControl::DetachChild(Control& child)
    {
        std::erase(m_attachedChildren, &child);
        if (!IsAttached())
        {
            return;
        }
        else
        {
            YGNodeRemoveChild(m_yogaNode, child.m_yogaNode);
            child.Detach();
        }
    }

    void ContentControl::DispatchRender()
    {
        for (auto& child : m_attachedChildren)
        {
            child->Render();
        }
    }

    ContentControl::~ContentControl()
    {
       
    }

    void ContentControl::VisitTree(const std::function<void(Control&)>& visitor)
    {
        visitor(*this);
        for (auto& child : m_attachedChildren)
        {
            child->VisitTree(visitor);
        }
    }

    void ContentControl::OnAttached()
    {
        for (auto& child : m_attachedChildren)
        {
            child->m_parent = this;
            child->Attach(m_uiHost, m_contentVisual);
            // 同步 Yoga 父子关系：插入顺序即子元素顺序
            YGNodeInsertChild(m_yogaNode, child->m_yogaNode, YGNodeGetChildCount(m_yogaNode));

            child->MarkRenderDirty();
        }

        const bool needsOrder = std::ranges::any_of(m_attachedChildren,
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
        if (!IsAttached() || !m_contentVisual || m_attachedChildren.empty())
        {
            return;
        }

        std::vector<Control*> ordered(m_attachedChildren.begin(), m_attachedChildren.end());
        // 稳定排序：ZIndex 相同时保持添加顺序（后添加者在上层）
        std::stable_sort(ordered.begin(), ordered.end(),
            [](Control* a, Control* b) { return a->ZIndex() < b->ZIndex(); });

        // 内容视觉下只承载子控件视觉：整体清空后自底向上重插，高 ZIndex 最终位于顶层
        m_contentVisual.Children().RemoveAll();
        for (Control* child : ordered)
        {
            if (child->m_elementVisual)
            {
                m_contentVisual.Children().InsertAtTop(child->m_elementVisual);
            }
        }
    }

    void ContentControl::OnDetached()
    {
        for (auto& child : m_attachedChildren)
        {
            child->Detach();
        }
    }
} // namespace gui
