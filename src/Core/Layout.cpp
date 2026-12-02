#include "gui/Core/Layout.h"

#include <algorithm>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    Layout::Layout() = default;
    Layout::~Layout() = default;

    //====================================================================
    // 挂载到容器（1 : N）
    //====================================================================

    void Layout::InitializeForContext(LayoutContext& context)
    {
        // 同一容器重复注册：忽略
        for (LayoutContext* c : m_contexts)
        {
            if (c == &context)
            {
                return;
            }
        }
        m_contexts.push_back(&context);
        InitializeForContextCore(context);
    }

    void Layout::UninitializeForContext(LayoutContext& context)
    {
        UninitializeForContextCore(context);
        for (auto it = m_contexts.begin(); it != m_contexts.end(); ++it)
        {
            if (*it == &context)
            {
                m_contexts.erase(it);
                break;
            }
        }
    }

    //====================================================================
    // 布局入口
    //====================================================================

    Size Layout::Measure(LayoutContext& context, Size availableSize)
    {
        return MeasureOverride(context, availableSize);
    }

    Size Layout::Arrange(LayoutContext& context, Size finalSize)
    {
        return ArrangeOverride(context, finalSize);
    }

    //====================================================================
    // 失效
    //====================================================================

    void Layout::InvalidateMeasure()
    {
        for (LayoutContext* c : m_contexts)
        {
            c->InvalidateMeasure();
        }
        if (MeasureInvalidated)
        {
            MeasureInvalidated();
        }
    }

    void Layout::InvalidateArrange()
    {
        for (LayoutContext* c : m_contexts)
        {
            c->InvalidateArrange();
        }
        if (ArrangeInvalidated)
        {
            ArrangeInvalidated();
        }
    }

    //====================================================================
    // 属性
    //====================================================================

    gui::IndexBasedLayoutOrientation Layout::IndexBasedLayoutOrientation() const noexcept
    {
        return m_indexBasedLayoutOrientation;
    }

    void Layout::IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation value)
    {
        m_indexBasedLayoutOrientation = value;
    }

    //====================================================================
    // 子类扩展点（Core 系列）默认空实现
    //====================================================================

    void Layout::InitializeForContextCore(LayoutContext& context)
    {
        (void)context;
    }

    void Layout::UninitializeForContextCore(LayoutContext& context)
    {
        (void)context;
    }
   
} // namespace gui
