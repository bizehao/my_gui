#include "gui/core/ContentControl.h"

#pragma once

#include "gui/Core/Control.h"

namespace gui
{
    void ContentControl::AttachChild(Control& child)
    {
        // 未挂载时由容器在 OnAttached 里统一补挂；只有自身已挂载才真正建立视觉

        m_attachedChildren.insert(&child);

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
        }
    }

    /// 从本控件摘下 child：断开父指针并释放其视觉。
    void ContentControl::DetachChild(Control& child)
    {
        m_attachedChildren.erase(&child);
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
    }

    void ContentControl::OnDetached()
    {
        for (auto& child : m_attachedChildren)
        {
            child->Detach();
        }
    }
} // namespace gui
