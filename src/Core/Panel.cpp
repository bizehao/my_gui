#include "gui/Core/Panel.h"

#include <winrt/Windows.UI.Composition.h>

#include <algorithm>
#include <ranges>

using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;

namespace gui
{
    //====================================================================
    // Panel::Context —— 私有布局上下文
    //
    // 桥接 Panel 与 Layout：Layout 通过它拿到子元素集合、绝对原点，
    // 并在自身失效时回调 Panel 请求重新布局。对应 WinUI3 LayoutPanel 内部的 LayoutPanelContext。
    //====================================================================

    class Panel::Context : public LayoutContext
    {
    public:
        explicit Context(Panel &panel) : m_panel(panel) {}

        std::span<const std::shared_ptr<Control>> Children() const override
        {
            return m_panel.m_children;
        }

        void InvalidateMeasure() override
        {
            m_panel.InvalidateMeasureFromContext();
        }

        void InvalidateArrange() override
        {
            m_panel.InvalidateMeasureFromContext();
        }

        Point LayoutOrigin() const noexcept override
        {
            return m_panel.m_layoutOrigin;
        }

    private:
        Panel &m_panel;
    };

    //====================================================================
    // 构造 / 析构
    //====================================================================

    Panel::Panel() : m_context(std::make_unique<Context>(*this))
    {
    }

    Panel::~Panel()
    {
        // 先摘下所有子元素。子元素可能被子类事件（例如事件回调里捕获的 lambda）
        // 延长生命周期、晚于父视觉销毁；若那时再访问合成对象，父视觉已释放，
        // Parent() 会抛 RO_E_CLOSED，而析构期抛异常会直接 terminate。
        for (auto &c : m_children)
        {
            DetachChildVisual(*c);
        }
        m_children.clear();

        if (m_layout && m_context)
        {
            m_layout->UninitializeForContext(*m_context);
        }
    }

    //====================================================================
    // 子元素
    //====================================================================

    void Panel::AddChild(std::shared_ptr<Control> child)
    {
        if (!child)
        {
            return;
        }
        // 避免重复添加
        if(std::ranges::contains(m_children, child))
        {
            return;
        }

        m_children.push_back(std::move(child));

        Control &added = *m_children.back();
        if (IsAttached())
        {
            AttachChildVisual(added);
        }
        Control::InvalidateMeasure();
    }

    void Panel::RemoveChild(Control *child)
    {
        if (!child)
        {
            return;
        }
        for (auto it = m_children.begin(); it != m_children.end(); ++it)
        {
            if (it->get() == child)
            {
                DetachChildVisual(**it);
                m_children.erase(it);
                Control::InvalidateMeasure();
                return;
            }
        }
    }

    void Panel::ClearChildren()
    {
        if (m_children.empty())
        {
            return;
        }
        for (auto &c : m_children)
        {
            DetachChildVisual(*c);
        }
        m_children.clear();
        Control::InvalidateMeasure();
    }

    std::size_t Panel::ChildCount() const noexcept
    {
        return m_children.size();
    }

    Control *Panel::GetChild(std::size_t index) const noexcept
    {
        return index < m_children.size() ? m_children[index].get() : nullptr;
    }

    Control *Panel::HitTest(Point pointInRoot)
    {
        // 自身不可见 / 不参与命中测试 → 整个子树都不参与
        if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
        {
            return nullptr;
        }

        // 后添加的子元素在上层，反向遍历优先命中
        for (auto it = m_children.rbegin(); it != m_children.rend(); ++it)
        {
            if (Control *hit = (*it)->HitTest(pointInRoot))
            {
                return hit;
            }
        }

        return Control::HitTest(pointInRoot);
    }

    //====================================================================
    // 布局
    //====================================================================

    void Panel::Layout(std::shared_ptr<gui::Layout> layout)
    {
        if (m_layout == layout)
        {
            return;
        }
        if (m_layout && m_context)
        {
            m_layout->UninitializeForContext(*m_context);
        }
        m_layout = std::move(layout);
        if (m_layout)
        {
            m_layout->InitializeForContext(*m_context);
        }
        Control::InvalidateMeasure();
    }

    void Panel::InvalidateMeasureFromContext()
    {
        // Layout 失效 → 请求宿主下一帧重新布局
        Control::InvalidateMeasure();
    }

    //====================================================================
    // Control 扩展点
    //====================================================================

    Size Panel::MeasureOverride(Size availableSize)
    {
        if (m_layout)
        {
            return m_layout->Measure(*m_context, availableSize);
        }
        else
        {
			// 没有 Layout 时不测量子元素，直接返回 availableSize
			return availableSize;
        }
    }

    Size Panel::ArrangeOverride(Size finalSize, Point rootOrigin)
    {
        // 记下本容器的绝对原点，布局排列子元素时通过 Context::LayoutOrigin() 取用
        m_layoutOrigin = rootOrigin;
        if (m_layout)
        {
            return m_layout->Arrange(*m_context, finalSize);
        }
        else
        {
            return finalSize;
        }
    }

    void Panel::RenderOverride()
    {
        // 逐个子元素 Render。每个子元素内部 Render 会自己判断 IsRenderDirty + 递归
        for (auto &c : m_children)
        {
            c->Render();
        }
    }

    void Panel::VisitChildren(const std::function<void(Control &)> &visitor)
    {
        for (auto &child : m_children)
        {
            if (child)
            {
                visitor(*child);
            }
        }
    }

    void Panel::OnAttached()
    {
        for (auto &c : m_children)
        {
            AttachChildVisual(*c);
        }
    }

    void Panel::OnDetached()
    {
        for (auto &c : m_children)
        {
            DetachChildVisual(*c);
        }
    }

    //====================================================================
    // 视觉挂载（组合树父子关系）
    //====================================================================

    void Panel::AttachChildVisual(Control &child)
    {
        if (!IsAttached())
        {
            return;
        }
        // 设置父指针，让子元素能冒泡 dirty 标志到根
        child.m_parent = this;
        // 子元素必须拿到同一个 UiHost，才能在改样式 / AddChild 时冒泡 RequestLayout/RequestRender。
        child.Attach(m_uiHost, m_visual);
    }

    void Panel::DetachChildVisual(Control &child)
    {
        // 断开父指针，并让子控件真正从视觉树上摘下（移除的是它挂在 Panel 上的
        // m_shapeVisual，而不是内部那个 SpriteVisual），同时清空它持有的宿主指针
        child.m_parent = nullptr;
        if (child.IsAttached())
        {
            child.Detach();
        }
    }
} // namespace gui
