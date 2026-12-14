#include "gui/Controls/TreeView.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace gui
{
namespace
{
    // 折叠箭头 / 行几何常量（DIP）
    constexpr float kExpanderBox = 20.0f; // 箭头可点击区域宽度
    constexpr float kLeftInset = 4.0f;    // 首层左边距
    constexpr float kLabelGap = 4.0f;     // 箭头与文字间距
    constexpr uint64_t kDoubleClickMs = 500;

    /// 按可用宽度粗略截断，避免 DWrite 把长文本画到行外
    std::wstring Ellipsize(const std::wstring &text, float width, float charWidth)
    {
        if (text.empty())
        {
            return text;
        }
        const int maxChars = std::max(1, static_cast<int>(width / std::max(1.0f, charWidth)));
        if (static_cast<int>(text.size()) <= maxChars)
        {
            return text;
        }
        return text.substr(0, static_cast<size_t>(std::max(1, maxChars - 1))) + L"\u2026";
    }

    D2D1_COLOR_F WithAlpha(Color color, uint8_t alpha)
    {
        return D2D1_COLOR_F{ color.R / 255.0f, color.G / 255.0f, color.B / 255.0f, alpha / 255.0f };
    }

    /// 画 WinUI 风格的折叠箭头（两条线段组成的 ">" 或 "v"），cx/cy 为中心
    void DrawChevron(ID2D1DeviceContext *dc, float cx, float cy, bool expanded, ID2D1Brush *brush)
    {
        const float w = 4.0f;
        if (expanded)
        {
            // "v"
            dc->DrawLine(D2D1::Point2F(cx - w, cy - 1.0f), D2D1::Point2F(cx, cy + 3.0f), brush, 1.5f);
            dc->DrawLine(D2D1::Point2F(cx, cy + 3.0f), D2D1::Point2F(cx + w, cy - 1.0f), brush, 1.5f);
        }
        else
        {
            // ">"
            dc->DrawLine(D2D1::Point2F(cx - 2.0f, cy - w), D2D1::Point2F(cx + 2.0f, cy), brush, 1.5f);
            dc->DrawLine(D2D1::Point2F(cx + 2.0f, cy), D2D1::Point2F(cx - 2.0f, cy + w), brush, 1.5f);
        }
    }
} // namespace

//====================================================================
// TreeViewNode
//====================================================================

void TreeViewNode::Text(std::wstring value)
{
    m_text = std::move(value);
    NotifyChanged();
}

void TreeViewNode::IsExpanded(bool value)
{
    if (m_expanded == value)
    {
        return;
    }
    m_expanded = value;
    NotifyChanged();
}

void TreeViewNode::ToggleExpanded()
{
    IsExpanded(!m_expanded);
}

TreeViewNode &TreeViewNode::AddChild(std::shared_ptr<TreeViewNode> child)
{
    if (!child)
    {
        return *this;
    }
    child->m_parent = this;
    child->SetTree(m_tree); // 若已挂到 TreeView，把树指针传给整个子树
    m_children.push_back(std::move(child));
    NotifyChanged();
    return *this;
}

void TreeViewNode::RemoveChild(TreeViewNode *child)
{
    auto it = std::find_if(m_children.begin(), m_children.end(),
                           [child](const std::shared_ptr<TreeViewNode> &p) { return p.get() == child; });
    if (it == m_children.end())
    {
        return;
    }
    (*it)->m_parent = nullptr;
    (*it)->SetTree(nullptr);
    m_children.erase(it);
    NotifyChanged();
}

void TreeViewNode::ClearChildren()
{
    for (auto &c : m_children)
    {
        c->m_parent = nullptr;
        c->SetTree(nullptr);
    }
    m_children.clear();
    NotifyChanged();
}

int TreeViewNode::Depth() const noexcept
{
    int depth = 0;
    for (TreeViewNode *p = m_parent; p; p = p->m_parent)
    {
        ++depth;
    }
    return depth;
}

void TreeViewNode::ExpandAll()
{
    // 复用 TreeView 的友元递归（TreeView 能直接写 m_expanded / 读 m_children）
    if (m_tree)
    {
        m_tree->SetExpandedSubtree(this, true);
    }
    NotifyChanged();
}

void TreeViewNode::CollapseAll()
{
    if (m_tree)
    {
        m_tree->SetExpandedSubtree(this, false);
    }
    NotifyChanged();
}

void TreeViewNode::SetTree(TreeView *tree)
{
    m_tree = tree;
    for (auto &c : m_children)
    {
        c->SetTree(tree);
    }
}

void TreeViewNode::NotifyChanged()
{
    if (m_tree)
    {
        m_tree->OnNodeChanged(this);
    }
}

//====================================================================
// TreeView
//====================================================================

TreeView::TreeView()
{
    MinHeight(DimensionValue::Point(100.0f));
    ControlStyle style;
    Style(std::move(style));
}

TreeView::~TreeView()
{
    StopScrollAnimation();
    // 析构时只解除树指针（不触发渲染），避免在销毁过程中触碰宿主
    for (auto &r : m_roots)
    {
        r->SetTree(nullptr);
    }
}

void TreeView::OnNodeChanged(TreeViewNode *)
{
    m_visibleDirty = true;
    ClampScroll();
    InvalidateRender();
}

//---------------- 数据 ----------------

void TreeView::SetRoots(std::vector<std::shared_ptr<TreeViewNode>> roots)
{
    Clear();
    m_roots = std::move(roots);
    for (auto &r : m_roots)
    {
        r->SetTree(this);
    }
    m_visibleDirty = true;
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    m_selected.reset();
    m_hovered.reset();
    m_lastClickNode.reset();
    m_lastClickTick = 0;
    ClampScroll();
    InvalidateRender();
}

void TreeView::Clear()
{
    for (auto &r : m_roots)
    {
        r->SetTree(nullptr);
    }
    m_roots.clear();
    m_visible.clear();
    m_visibleDepth.clear();
    m_visibleDirty = true;
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    m_selected.reset();
    m_hovered.reset();
    m_lastClickNode.reset();
    m_lastClickTick = 0;
    ClampScroll();
    InvalidateRender();
}

void TreeView::Refresh()
{
    m_visibleDirty = true;
    ClampScroll();
    InvalidateRender();
}

//---------------- 指标 ----------------

void TreeView::RowHeight(float value)
{
    m_rowHeight = std::max(24.0f, value);
    m_visibleDirty = true;
    ClampScroll();
    InvalidateRender();
}

void TreeView::Indent(float value)
{
    m_indent = std::max(0.0f, value);
    InvalidateRender();
}

//---------------- 选择 ----------------

TreeViewNode *TreeView::SelectedNode() const noexcept
{
    return m_selected.lock().get();
}

void TreeView::SelectedNode(TreeViewNode *value)
{
    SelectNode(value);
}

winrt::event_token TreeView::SelectionChanged(winrt::delegate<TreeViewNode *> e)
{
    return m_selectionChanged.add(std::move(e));
}

void TreeView::SelectionChanged(winrt::event_token token)
{
    m_selectionChanged.remove(token);
}

void TreeView::SelectNode(TreeViewNode *node)
{
    auto current = m_selected.lock();
    if (current.get() == node)
    {
        return;
    }
    m_selected = node ? node->weak_from_this() : std::weak_ptr<TreeViewNode>{};
    InvalidateRender();
    m_selectionChanged(node);
}

//---------------- 批量展开 ----------------

void TreeView::SetExpandedSubtree(TreeViewNode *node, bool value)
{
    if (!node)
    {
        return;
    }
    node->m_expanded = value;
    for (auto &c : node->m_children)
    {
        SetExpandedSubtree(c.get(), value);
    }
}

void TreeView::ExpandAll()
{
    for (auto &r : m_roots)
    {
        SetExpandedSubtree(r.get(), true);
    }
    m_visibleDirty = true;
    ClampScroll();
    InvalidateRender();
}

void TreeView::CollapseAll()
{
    for (auto &r : m_roots)
    {
        SetExpandedSubtree(r.get(), false);
    }
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    m_visibleDirty = true;
    ClampScroll();
    InvalidateRender();
}

//---------------- 可见行扁平 ----------------

void TreeView::EnsureVisible() const
{
    if (m_visibleDirty)
    {
        RebuildVisible();
    }
}

void TreeView::RebuildVisible() const
{
    m_visible.clear();
    m_visibleDepth.clear();

    std::function<void(const std::vector<std::shared_ptr<TreeViewNode>> &, int)> walk =
        [&](const std::vector<std::shared_ptr<TreeViewNode>> &kids, int depth)
    {
        for (const auto &n : kids)
        {
            m_visible.push_back(n.get());
            m_visibleDepth.push_back(depth);
            if (n->IsExpanded())
            {
                walk(n->Children(), depth + 1);
            }
        }
    };
    walk(m_roots, 0);

    m_visibleDirty = false;
}

int TreeView::VisibleCount() const
{
    EnsureVisible();
    return static_cast<int>(m_visible.size());
}

//---------------- 滚动 ----------------

float TreeView::ViewportHeight() const
{
    return static_cast<float>(ActualHeight() - m_padding.Top - m_padding.Bottom);
}

float TreeView::ContentHeight() const
{
    return static_cast<float>(VisibleCount()) * m_rowHeight;
}

float TreeView::MaxScroll() const
{
    return std::max(0.0f, ContentHeight() - ViewportHeight());
}

void TreeView::ClampScroll()
{
    const float maxScroll = MaxScroll();
    m_scroll = std::clamp(m_scroll, 0.0f, maxScroll);
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, maxScroll);
}

void TreeView::ScrollOffset(float value)
{
    StopScrollAnimation();
    m_scroll = value;
    m_scrollTarget = value;
    ClampScroll();
    InvalidateRender();
}

void TreeView::ScrollIntoView(TreeViewNode *node)
{
    if (!node)
    {
        return;
    }
    for (TreeViewNode *p = node->Parent(); p; p = p->Parent())
    {
        if (!p->IsExpanded())
        {
            p->IsExpanded(true);
        }
    }
    EnsureVisible();
    int idx = -1;
    for (int i = 0; i < static_cast<int>(m_visible.size()); ++i)
    {
        if (m_visible[i] == node)
        {
            idx = i;
            break;
        }
    }
    if (idx < 0)
    {
        return;
    }
    const float viewport = ViewportHeight();
    StopScrollAnimation();
    m_scroll = static_cast<float>(idx) * m_rowHeight - (viewport - m_rowHeight) * 0.5f;
    m_scrollTarget = m_scroll;
    ClampScroll();
    InvalidateRender();
}

void TreeView::StartScrollAnimation()
{
    if (m_scrollTimer)
    {
        return;
    }
    if (!m_uiHost)
    {
        m_scroll = m_scrollTarget;
        InvalidateRender();
        return;
    }
    std::weak_ptr<TreeView> weak = std::static_pointer_cast<TreeView>(weak_from_this().lock());
    m_scrollTimer = m_uiHost->RegisterTimer(15, [weak]
    {
        if (auto self = weak.lock())
        {
            self->TickScroll();
        }
    });
    if (!m_scrollTimer)
    {
        m_scroll = m_scrollTarget;
        InvalidateRender();
    }
}

void TreeView::StopScrollAnimation()
{
    if (m_scrollTimer && m_uiHost)
    {
        m_uiHost->UnregisterTimer(m_scrollTimer);
    }
    m_scrollTimer = 0;
}

void TreeView::TickScroll()
{
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, MaxScroll());
    const float diff = m_scrollTarget - m_scroll;
    if (std::abs(diff) < 0.4f)
    {
        m_scroll = m_scrollTarget;
        StopScrollAnimation();
        InvalidateRender();
        return;
    }
    m_scroll += diff * 0.32f;
    InvalidateRender();
}

void TreeView::OnAttached()
{
    m_scrollTimer = 0;
}

void TreeView::OnDetached()
{
    StopScrollAnimation();
}

//---------------- 命中 ----------------

int TreeView::RowAtY(float y) const
{
    EnsureVisible();
    const float local = y + std::floor(m_scroll);
    if (local < 0.0f)
    {
        return -1;
    }
    const int index = static_cast<int>(local / m_rowHeight);
    return index < VisibleCount() ? index : -1;
}

TreeViewNode *TreeView::NodeAtY(float y) const
{
    const int idx = RowAtY(y);
    return idx >= 0 ? m_visible[idx] : nullptr;
}

bool TreeView::IsOnExpander(float x, int visibleIndex) const
{
    if (visibleIndex < 0 || visibleIndex >= static_cast<int>(m_visibleDepth.size()))
    {
        return false;
    }
    const float box = kLeftInset + static_cast<float>(m_visibleDepth[visibleIndex]) * m_indent;
    return x >= box && x <= box + kExpanderBox;
}

TreeView::ScrollBar TreeView::Bar() const
{
    ScrollBar bar;
    const float w = static_cast<float>(ActualWidth());
    const float h = ViewportHeight();
    const float content = ContentHeight();
    if (content <= h || h <= 0.0f)
    {
        return bar;
    }
    bar.visible = true;
    bar.width = 6.0f;
    bar.x = w - 10.0f;
    bar.trackTop = 4.0f;
    bar.trackHeight = h - 8.0f;
    bar.thumbHeight = std::clamp(bar.trackHeight * h / content, 28.0f, bar.trackHeight);
    const float maxScroll = MaxScroll();
    const float t = maxScroll > 0.0f ? m_scroll / maxScroll : 0.0f;
    bar.thumbTop = bar.trackTop + (bar.trackHeight - bar.thumbHeight) * t;
    return bar;
}

float TreeView::ScrollFromThumbY(float y, const ScrollBar &bar) const
{
    const float travel = std::max(1.0f, bar.trackHeight - bar.thumbHeight);
    const float t = std::clamp((y - bar.trackTop - bar.thumbHeight * 0.5f) / travel, 0.0f, 1.0f);
    return t * MaxScroll();
}

//---------------- Measure / Render ----------------

Size TreeView::MeasureOverride(Size availableSize)
{
    float width = 320.0f;
    if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
    {
        width = static_cast<float>(availableSize.Width);
    }
    float height = 400.0f;
    if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
    {
        height = static_cast<float>(availableSize.Height);
    }
    return Size{ width, height };
}

void TreeView::RenderOverride()
{
    EnsureVisible();

    const auto pad = m_padding;
    const float contentW = std::max(0.0f, static_cast<float>(ActualWidth()) - pad.Left - pad.Right);
    const float contentH = std::max(0.0f, static_cast<float>(ActualHeight()) - pad.Top - pad.Bottom);
    if (contentW <= 0.f || contentH <= 0.f)
    {
        return;
    }

    D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, contentW, contentH, DpiScale());
    if (!draw)
    {
        return;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> chevronBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hoverBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> selectedBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumbBrush;

    const Color accent = fluent::AccentFillColorDefault;
    draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), textBrush.GetAddressOf());
    draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorSecondary), chevronBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x0A), hoverBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(accent, 0x22), selectedBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x14), barBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x59), thumbBrush.GetAddressOf());

    const int count = VisibleCount();
    if (count == 0)
    {
        auto layout = D2D::MakeTextLayout(L"暂无内容", 13.0f, contentW);
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        draw->DrawTextLayout(D2D1_POINT_2F{ 16.0f, contentH * 0.5f - 9.0f }, layout.Get(), chevronBrush.Get());
        return;
    }

    auto selected = m_selected.lock();
    auto hovered = m_hovered.lock();
    TreeViewNode *selectedPtr = selected.get();
    TreeViewNode *hoveredPtr = hovered.get();

    const float offset = std::floor(m_scroll);
    const int first = std::max(0, static_cast<int>(offset / m_rowHeight));
    const int last = std::min(count - 1, static_cast<int>((offset + contentH) / m_rowHeight));

    for (int i = first; i <= last; ++i)
    {
        TreeViewNode *node = m_visible[i];
        const int depth = m_visibleDepth[i];
        const float top = static_cast<float>(i) * m_rowHeight - offset;
        if (top + m_rowHeight < 0.0f || top > contentH)
        {
            continue;
        }

        const bool isSelected = (node == selectedPtr);
        const bool isHovered = (node == hoveredPtr);

        if (isSelected || isHovered)
        {
            const D2D1_RECT_F rect{ 4.0f, top + 2.0f, contentW - 14.0f, top + m_rowHeight - 2.0f };
            const D2D1_ROUNDED_RECT rounded{ rect, 4.0f, 4.0f };
            draw->FillRoundedRectangle(rounded, isSelected ? selectedBrush.Get() : hoverBrush.Get());
        }

        const float boxX = kLeftInset + static_cast<float>(depth) * m_indent;
        const float cy = top + m_rowHeight * 0.5f;

        if (node->HasChildren())
        {
            DrawChevron(draw.Context(), boxX + kExpanderBox * 0.5f, cy, node->IsExpanded(), chevronBrush.Get());
        }

        const float textX = boxX + kExpanderBox + kLabelGap;
        const float textWidth = std::max(24.0f, contentW - textX - 16.0f);
        const float textY = top + (m_rowHeight - 17.0f) * 0.5f;

        auto layout = D2D::MakeTextLayout(Ellipsize(node->Text(), textWidth, 7.2f), 13.0f, textWidth);
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        draw->DrawTextLayout(D2D1_POINT_2F{ textX, textY }, layout.Get(), textBrush.Get());
    }

    const ScrollBar bar = Bar();
    if (bar.visible)
    {
        const D2D1_RECT_F track{ bar.x, bar.trackTop, bar.x + bar.width, bar.trackTop + bar.trackHeight };
        const D2D1_ROUNDED_RECT trackRounded{ track, 3.0f, 3.0f };
        draw->FillRoundedRectangle(trackRounded, barBrush.Get());

        const D2D1_RECT_F thumb{ bar.x, bar.thumbTop, bar.x + bar.width, bar.thumbTop + bar.thumbHeight };
        const D2D1_ROUNDED_RECT thumbRounded{ thumb, 3.0f, 3.0f };
        draw->FillRoundedRectangle(thumbRounded, thumbBrush.Get());
    }
}

//---------------- 指针 ----------------

void TreeView::OnPointerPressed(PointerArgs &args)
{
    const ScrollBar bar = Bar();
    if (bar.visible && args.Position.X >= static_cast<float>(ActualWidth()) - 14.0f)
    {
        m_draggingThumb = true;
        StopScrollAnimation();
        m_scroll = ScrollFromThumbY(args.Position.Y, bar);
        m_scrollTarget = m_scroll;
        ClampScroll();
        InvalidateRender();
        args.Handled = true;
        return;
    }

    const int idx = RowAtY(args.Position.Y);
    if (idx < 0)
    {
        // 空白区域点击：吞掉事件但不改变选择
        args.Handled = true;
        return;
    }

    TreeViewNode *node = m_visible[idx];
    const bool onExpander = node->HasChildren() && IsOnExpander(args.Position.X, idx);

    SelectNode(node);

    if (onExpander)
    {
        node->ToggleExpanded();
        m_lastClickNode.reset();
        m_lastClickTick = 0;
    }
    else
    {
        const uint64_t now = GetTickCount64();
        auto last = m_lastClickNode.lock();
        if (last.get() == node && now - m_lastClickTick < kDoubleClickMs)
        {
            node->ToggleExpanded();
            m_lastClickNode.reset();
            m_lastClickTick = 0;
        }
        else
        {
            m_lastClickNode = node->weak_from_this();
            m_lastClickTick = now;
        }
    }
    args.Handled = true;
}

void TreeView::OnPointerMoved(PointerArgs &args)
{
    Control::OnPointerMoved(args);

    if (m_draggingThumb)
    {
        m_scroll = ScrollFromThumbY(args.Position.Y, Bar());
        m_scrollTarget = m_scroll;
        ClampScroll();
        InvalidateRender();
        return;
    }

    TreeViewNode *hovered = NodeAtY(args.Position.Y);
    auto current = m_hovered.lock();
    if (current.get() != hovered)
    {
        m_hovered = hovered ? hovered->weak_from_this() : std::weak_ptr<TreeViewNode>{};
        InvalidateRender();
    }
}

void TreeView::OnPointerReleased(PointerArgs &args)
{
    (void)args;
    m_draggingThumb = false;
}

void TreeView::OnPointerWheel(PointerWheelArgs &args)
{
    m_scrollTarget -= static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA) * m_rowHeight * 3.0f;
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, MaxScroll());
    StartScrollAnimation();
    args.Handled = true;
}

} // namespace gui
