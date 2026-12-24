#include "gui/Controls/Popup.h"

#include "gui/Controls/ScrollView.h"
#include "gui/Core/CompositionHost.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gui
{
    Popup::Popup() = default;

    //====================================================================
    // 内容
    //====================================================================

    void Popup::Content(std::shared_ptr<Control> content)
    {
        if (m_content == content)
        {
            return;
        }
        // 换内容相当于换根，已打开时先收起（Closed 会照常触发）
        if (m_open)
        {
            Close();
        }
        m_content = std::move(content);
        m_root.reset();
    }

    //====================================================================
    // 打开 / 关闭
    //====================================================================

    bool Popup::Open(Control &anchor)
    {
        if (!m_content)
        {
            return false;
        }

        // 锚点挂在子树代理上，浮层能力要沿着代理拿到底层渲染宿主
        CompositionHost *host = anchor.m_uiHost ? anchor.m_uiHost->WindowHost() : nullptr;
        if (!host)
        {
            return false;
        }

        // 记录锚点：优先用弱引用跟随布局；控件不是 shared_ptr 管理时退化成一次性矩形
        m_anchor = anchor.weak_from_this();
        if (m_anchor.expired())
        {
            const Point origin = anchor.PointToRoot(Point{ 0.0f, 0.0f });
            m_anchorRect = Rect{
                origin.X, origin.Y,
                static_cast<float>(anchor.ActualWidth()),
                static_cast<float>(anchor.ActualHeight()) };
            m_hasAnchorRect = true;
        }
        else
        {
            m_hasAnchorRect = false;
        }

        if (m_open)
        {
            // 已打开：只更新定位基准，不重复入栈（只重排浮层）
            host->RequestOverlayLayout();
            return true;
        }
        return host->OpenPopup(*this, &anchor);
    }

    bool Popup::OpenAt(Control &reference, Rect anchorRect)
    {
        if (!m_content)
        {
            return false;
        }

        CompositionHost *host = reference.m_uiHost ? reference.m_uiHost->WindowHost() : nullptr;
        if (!host)
        {
            return false;
        }

        m_anchor.reset();
        m_anchorRect = anchorRect;
        m_hasAnchorRect = true;

        if (m_open)
        {
            host->RequestOverlayLayout();
            return true;
        }
        return host->OpenPopup(*this, nullptr);
    }

    void Popup::Toggle(Control &anchor)
    {
        if (m_open)
        {
            Close();
        }
        else
        {
            Open(anchor);
        }
    }

    void Popup::Close()
    {
        if (!m_open)
        {
            return;
        }
        if (m_host)
        {
            m_host->ClosePopup(*this);
        }
        else
        {
            m_open = false;
        }
    }

    winrt::event_token Popup::Closed(winrt::delegate<> handler)
    {
        return m_closed.add(handler);
    }

    void Popup::Closed(winrt::event_token token)
    {
        m_closed.remove(token);
    }

    void Popup::RaiseClosed()
    {
        if (m_closed)
        {
            m_closed();
        }
    }

    //====================================================================
    // 浮层根
    //====================================================================

    bool Popup::EnsureRoot()
    {
        if (m_root)
        {
            // MaxHeight 包装的 ScrollView 在摘下时会清空 m_content（内容所有权在外部），
            // 重新打开必须补回去，否则浮层里是一个空滚动容器（尺寸 0，表现为不显示）。
            if (m_root != m_content)
            {
                if (auto scroll = std::dynamic_pointer_cast<ScrollView>(m_root))
                {
                    if (!scroll->Content())
                    {
                        scroll->Content(m_content);
                    }
                }
            }
            return true;
        }
        if (!m_content)
        {
            return false;
        }

        if (m_maxHeight > 0.0f)
        {
            // 内容可能很高（菜单项多）：包一层滚动容器，把高度限制在 MaxHeight 内
            auto scroll = std::make_shared<ScrollView>();
            scroll->VerticalScrollMode(ScrollMode::Enabled);
            scroll->VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
            scroll->MaxHeight(DimensionValue::Point(m_maxHeight));
            scroll->Content(m_content);
            m_root = scroll;
        }
        else
        {
            m_root = m_content;
        }

        // 浮层里不参与流式布局，位置完全由 Popup 计算
        m_root->Position(PositionType::Absolute);
        return true;
    }

    //====================================================================
    // 定位
    //====================================================================

    bool Popup::AnchorAlive() const noexcept
    {
        return m_hasAnchorRect || !m_anchor.expired();
    }

    Rect Popup::ResolveAnchorRect() const
    {
        if (const auto anchor = m_anchor.lock())
        {
            const Point origin = anchor->PointToRoot(Point{ 0.0f, 0.0f });
            return Rect{
                origin.X, origin.Y,
                static_cast<float>(anchor->ActualWidth()),
                static_cast<float>(anchor->ActualHeight()) };
        }
        return m_anchorRect;
    }

    bool Popup::UpdatePlacement(Size clientSize)
    {
        if (!m_root)
        {
            return false;
        }

        // 铺满客户区：不按内容尺寸算，也不参与翻转
        if (m_placement == PopupPlacement::Overlay)
        {
            if (m_appliedOverlay)
            {
                return false;
            }
            m_appliedOverlay = true;
            m_root->Inset(DimensionThickness{
                DimensionValue::Point(0.0f), DimensionValue::Point(0.0f),
                DimensionValue::Point(0.0f), DimensionValue::Point(0.0f) });
            return true;
        }

        // 尺寸取自本次 Yoga 求解结果：此时视觉还没写回，ActualWidth 还是上一次布局的旧值
        const float width = YGNodeLayoutGetWidth(m_root->m_yogaNode);
        const float height = YGNodeLayoutGetHeight(m_root->m_yogaNode);
        if (width <= 0.0f || height <= 0.0f)
        {
            // 内容还没量出尺寸（首帧第一次布局时就是这种情况），下一轮再算
            return false;
        }

        const Rect anchor = ResolveAnchorRect();
        const float margin = m_margin;
        float x = 0.0f;
        float y = 0.0f;

        switch (m_placement)
        {
        case PopupPlacement::Bottom:
            x = anchor.X + (anchor.Width - width) * 0.5f + m_offset.X;
            y = anchor.Y + anchor.Height + m_offset.Y;
            // 下方放不下翻到上方
            if (y + height > clientSize.Height - margin)
            {
                y = anchor.Y - m_offset.Y - height;
            }
            break;

        case PopupPlacement::Top:
            x = anchor.X + (anchor.Width - width) * 0.5f + m_offset.X;
            y = anchor.Y - m_offset.Y - height;
            if (y < margin)
            {
                y = anchor.Y + anchor.Height + m_offset.Y;
            }
            break;

        case PopupPlacement::Right:
            x = anchor.X + anchor.Width + m_offset.X;
            y = anchor.Y + (anchor.Height - height) * 0.5f;
            if (x + width > clientSize.Width - margin)
            {
                x = anchor.X - m_offset.X - width;
            }
            // 垂直方向只夹取不翻转：菜单类内容比可用高度还高时翻上去同样放不下，
            // 贴住上下边界更稳，也避免子菜单跑出窗口
            y = std::clamp(y, margin, std::max(margin, clientSize.Height - height - margin));
            break;

        case PopupPlacement::Left:
            x = anchor.X - m_offset.X - width;
            y = anchor.Y + (anchor.Height - height) * 0.5f;
            if (x < margin)
            {
                x = anchor.X + anchor.Width + m_offset.X;
            }
            y = std::clamp(y, margin, std::max(margin, clientSize.Height - height - margin));
            break;

        case PopupPlacement::Center:
            x = (clientSize.Width - width) * 0.5f;
            y = (clientSize.Height - height) * 0.5f;
            break;

        case PopupPlacement::Overlay:
            break;
        }

        // 贴边：内容比可用区域还大时贴住左 / 上边，超出部分交给内容自己处理
        const float maxX = std::max(margin, clientSize.Width - margin - width);
        const float maxY = std::max(margin, clientSize.Height - margin - height);
        x = std::clamp(x, margin, maxX);
        y = std::clamp(y, margin, maxY);

        // 从 Overlay 切回普通定位时必须强制写一次 Inset（右侧 / 底部偏移要复位）
        const bool wasOverlay = std::exchange(m_appliedOverlay, false);
        if (!wasOverlay && m_positionApplied && x == m_appliedX && y == m_appliedY)
        {
            return false;
        }

        m_positionApplied = true;
        m_appliedX = x;
        m_appliedY = y;
        m_root->Inset(DimensionThickness{
            DimensionValue::Point(x), DimensionValue::Point(y),
            DimensionValue::Auto(), DimensionValue::Auto() });
        return true;
    }

} // namespace gui
