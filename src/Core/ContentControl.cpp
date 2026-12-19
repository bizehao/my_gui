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
        if (!m_hasLayoutBox || !ClipToBounds())
        {
            m_elementVisual.Clip(nullptr);
            return;
        }

        const float scale = DpiScale();
        const Size size{ DipToPx(m_bounds.Width, scale), DipToPx(m_bounds.Height, scale) };
        m_elementVisual.Clip(m_parentVisual.Compositor().CreateRectangleClip(
            0.0f, 0.0f, size.Width, size.Height));
    }

    void ContentControl::OnVisualSizeChanged()
    {
        SyncClip();
    }

    void ContentControl::AttachChild(Control& child)
    {
        // 未挂载时由容器在 OnAttached 里统一补挂；只有自身已挂载才真正建立视觉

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

            // 有非 0 ZIndex 时按层级重排视觉叠放
            const bool needsOrder = std::ranges::any_of(Children(),
                [](const std::shared_ptr<Control> c) { return c->ZIndex() != 0; });
            if (needsOrder)
            {
                SyncVisualOrder();
            }
        }
    }

    /// 从本控件摘下 child：断开父指针并释放其视觉。
    void ContentControl::DetachChild(Control& child)
    {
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

    Control* ContentControl::HitTest(Point pointInRoot)
    {
        // 自身不可见 / 不参与命中测试 → 整个子树都不参与
        const bool hasBox = EffectiveDisplay() != DisplayMode::Contents;
        Control* self = hasBox ? Control::HitTest(pointInRoot) : nullptr;
        if ((hasBox && !self) || !IsHitTestVisible())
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
        for (auto& child : Children())
        {
            child->m_parent = this;
            child->Attach(m_uiHost, m_contentVisual);
            // 同步 Yoga 父子关系：插入顺序即子元素顺序
            YGNodeInsertChild(m_yogaNode, child->m_yogaNode, YGNodeGetChildCount(m_yogaNode));
        }

        const bool needsOrder = std::ranges::any_of(Children(),
            [](const std::shared_ptr<Control> c) { return c->ZIndex() != 0; });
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
        if (!IsAttached() || !m_contentVisual || Children().empty())
        {
            return;
        }

        std::vector<std::shared_ptr<Control>> ordered(Children().begin(), Children().end());

        // 稳定排序：ZIndex 相同时保持添加顺序（后添加者在上层）
        std::stable_sort(ordered.begin(), ordered.end(),
            [](std::shared_ptr<Control> a, std::shared_ptr<Control> b) { return a->ZIndex() < b->ZIndex(); });

        // 内容视觉下只承载子控件视觉：整体清空后自底向上重插，高 ZIndex 最终位于顶层
        m_contentVisual.Children().RemoveAll();
        for (auto& child : ordered)
        {
            if (child->m_elementVisual)
            {
                m_contentVisual.Children().InsertAtTop(child->m_elementVisual);
            }
        }
    }

    void ContentControl::OnDetached()
    {
        for (auto& child : Children())
        {
            // 与 OnAttached 的插入对称：解除 Yoga 父子关系。
            // 控件整体摘下时子节点若仍留在自己的 Yoga 子列表里，
            // 重新挂载（例如虚拟列表复用行容器）会重复插入同一子节点，
            // 破坏 Yoga 的子列表并导致布局阶段访问错乱的节点。
            YGNodeRemoveChild(m_yogaNode, child->m_yogaNode);
            child->Detach();
        }
    }
} // namespace gui
