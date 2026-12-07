#include "gui/core/ContentControl.h"

#pragma once

#include "gui/Core/Control.h"

namespace gui
{
    void ContentControl::AttachChild(Control& child)
    {
        // 未挂载时由容器在 OnAttached 里统一补挂；只有自身已挂载才真正建立视觉
        if (!IsAttached())
        {
            return;
        }
        child.m_parent = this;
        child.Attach(m_uiHost, m_contentVisual);
		m_attachedChildren.insert(&child);
        child.MarkRenderDirty();
    }

    /// 从本控件摘下 child：断开父指针并释放其视觉。
    void ContentControl::DetachChild(Control& child)
    {
        if (!IsAttached())
        {
            return;
        }
        child.m_parent = nullptr;
        if (child.IsAttached())
        {
            child.Detach();
			m_attachedChildren.erase(&child);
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
} // namespace gui
