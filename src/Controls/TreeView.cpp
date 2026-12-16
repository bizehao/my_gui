#include "gui/Controls/TreeView.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <windows.h>

#include <algorithm>
#include <array>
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

    /// 可见区间上下各多挂几行，滚动时不会露出空白
    constexpr int kOverscan = 2;

    /// 回收池上限：一次刷新最多卸载整屏行，留够一次回填的量即可
    constexpr size_t kMaxRecycled = 32;

    /// 右侧留给滚动条的宽度
    constexpr float kScrollBarGutter = 14.0f;

    /// 选中高亮：在行内容之上叠一层半透明强调色
    constexpr Color kSelectedOverlay{ 0x26, 0x00, 0x78, 0xD4 };
    constexpr Color kTransparent{ 0x00, 0x00, 0x00, 0x00 };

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

    /// 纯视觉地改底色：只动样式（合成层画刷），不触发重排 / 重绘
    void SetOverlayColor(Control &control, Color color)
    {
        ControlStyle style;
        style.normal.Background(color);
        control.Style(std::move(style));
    }

    /// 铺满父内容区的绝对定位（left / top / right / bottom 全 0）
    void FillParent(Control &control)
    {
        control.Position(PositionType::Absolute);
        control.Inset(Edge::Left, DimensionValue::Point(0.0f));
        control.Inset(Edge::Top, DimensionValue::Point(0.0f));
        control.Inset(Edge::Right, DimensionValue::Point(0.0f));
        control.Inset(Edge::Bottom, DimensionValue::Point(0.0f));
    }

    /// 行容器：第 0 层是渲染器生成的内容，第 1 层是选中高亮覆盖层（不参与命中）。
    ///
    /// 行容器在挂载期间保持稳定：选中变化只改高亮层颜色，不重建内容，
    /// 因此宿主持有的「按下目标 / 悬停目标」指针不会指向被销毁的控件。
    class RowHost final : public ContentControl
    {
    public:
        RowHost(std::shared_ptr<Control> content, std::shared_ptr<Control> highlight)
            : m_children{ std::move(content), std::move(highlight) }
        {
            for (auto &child : m_children)
            {
                FillParent(*child);
            }
            m_children[1]->IsHitTestVisible(false);
        }

        std::span<const std::shared_ptr<Control>> Children() const override
        {
            return std::span<const std::shared_ptr<Control>>{ m_children };
        }

    private:
        std::array<std::shared_ptr<Control>, 2> m_children{};
    };

    /// 默认行：缩进 + 折叠箭头 + 文本，样式与旧版自绘实现保持一致。
    /// 悬停底色交给伪类样式（合成层画刷），不进入重绘路径。
    class DefaultNodeRow final : public Control
    {
    public:
        DefaultNodeRow()
        {
            ControlStyle style;
            style.normal.Background(kTransparent);
            style.pointerOver.Background(Color{ 0x0A, 0x00, 0x00, 0x00 });
            Style(std::move(style));
            CornerRadius(4.0f);
        }

        void Update(const std::wstring &text, int depth, bool expanded, bool hasChildren, float indent)
        {
            if (m_text == text && m_depth == depth && m_expanded == expanded &&
                m_hasChildren == hasChildren && m_indent == indent)
            {
                return;
            }
            m_text = text;
            m_depth = depth;
            m_expanded = expanded;
            m_hasChildren = hasChildren;
            m_indent = indent;
            InvalidateRender();
        }

    protected:
        void RenderOverride() override
        {
            const auto [width, height] = ContentSize();
            if (width <= 0.0f || height <= 0.0f)
            {
                return;
            }

            D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, width, height, DpiScale());
            if (!draw)
            {
                return;
            }

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> chevronBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), textBrush.GetAddressOf());
            draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorSecondary), chevronBrush.GetAddressOf());

            const float boxX = kLeftInset + static_cast<float>(m_depth) * m_indent;
            const float cy = height * 0.5f;
            if (m_hasChildren)
            {
                DrawChevron(draw.Context(), boxX + kExpanderBox * 0.5f, cy, m_expanded, chevronBrush.Get());
            }

            const float textX = boxX + kExpanderBox + kLabelGap;
            const float textWidth = std::max(24.0f, width - textX - 16.0f);
            const float textY = (height - 17.0f) * 0.5f;

            auto layout = D2D::MakeTextLayout(Ellipsize(m_text, textWidth, 7.2f), 13.0f, textWidth);
            if (layout)
            {
                layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                draw->DrawTextLayout(D2D1_POINT_2F{ textX, textY }, layout.Get(), textBrush.Get());
            }
        }

    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        std::wstring m_text;
        int m_depth = 0;
        float m_indent = 24.0f;
        bool m_expanded = false;
        bool m_hasChildren = false;
    };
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
        m_tree->Refresh();
    }
}

void TreeViewNode::CollapseAll()
{
    if (m_tree)
    {
        m_tree->SetExpandedSubtree(this, false);
        m_tree->Refresh();
    }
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
    ClipToBounds(true);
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
    Refresh();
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
    m_selected.reset();
    m_lastClickNode.reset();
    m_lastClickTick = 0;
    ResetMounts();
    ClampScroll();
    SyncWindow();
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
    m_lastClickNode.reset();
    m_lastClickTick = 0;
    ResetMounts();
    ClampScroll();
    InvalidateRender();
}

void TreeView::Refresh()
{
    m_visibleDirty = true;
    ResetMounts();
    ClampScroll();
    SyncWindow();
    InvalidateRender();
}

//---------------- 行内容 ----------------

void TreeView::RenderNode(NodeRenderer renderer)
{
    m_renderNode = std::move(renderer);
    m_bindNode = nullptr; // 只给 create 时无法把新数据写进旧视图，不能复用
    m_recycled.clear();
    Refresh();
}

void TreeView::RenderNode(NodeRenderer create, NodeBinder bind)
{
    m_renderNode = std::move(create);
    m_bindNode = std::move(bind);

    // 创建 / 绑定规则变了：池里的旧行不再保证与新规则兼容
    m_recycled.clear();
    Refresh();
}

void TreeView::BindRow(Control &content, TreeViewNode &node, int depth, bool selected)
{
    if (m_bindNode)
    {
        m_bindNode(content, node, depth, selected);
        return;
    }
    if (auto *row = dynamic_cast<DefaultNodeRow *>(&content))
    {
        row->Update(node.Text(), depth, node.IsExpanded(), node.HasChildren(), m_indent);
    }
}

//---------------- 指标 ----------------

void TreeView::RowHeight(float value)
{
    const float clamped = std::max(24.0f, value);
    if (clamped == m_rowHeight)
    {
        return;
    }
    m_rowHeight = clamped;
    ResetMounts();
    ClampScroll();
    SyncWindow();
    InvalidateRender();
}

void TreeView::Indent(float value)
{
    const float clamped = std::max(0.0f, value);
    if (clamped == m_indent)
    {
        return;
    }
    m_indent = clamped;
    // 默认行 / 用户行都按新缩进重绑一次，不重建控件
    const TreeViewNode *selected = m_selected.lock().get();
    for (auto &slot : m_slots)
    {
        BindRow(*slot.content, *slot.node, slot.depth, slot.node == selected);
    }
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
    ApplySelectionVisual();
    m_selectionChanged(node);
}

void TreeView::ApplySelectionVisual()
{
    // 只改高亮层颜色：已挂载的行容器与内容都保持原样
    const TreeViewNode *selected = m_selected.lock().get();
    for (auto &slot : m_slots)
    {
        SetOverlayColor(*slot.highlight, slot.node == selected ? kSelectedOverlay : kTransparent);
    }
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
    Refresh();
}

void TreeView::CollapseAll()
{
    for (auto &r : m_roots)
    {
        SetExpandedSubtree(r.get(), false);
    }
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    Refresh();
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
    return ContentSize().Height;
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

int TreeView::RowAtContentY(float contentY) const
{
    EnsureVisible();
    const int count = VisibleCount();
    if (count <= 0 || contentY < 0.0f || contentY >= ContentHeight())
    {
        return -1;
    }
    const int row = static_cast<int>(contentY / m_rowHeight);
    return row < count ? row : -1;
}

int TreeView::RowAtLocalY(float localY) const
{
    return RowAtContentY(localY - static_cast<float>(m_contentBounds.Y) + m_scroll);
}

Point TreeView::ContentPoint(Point local) const
{
    return Point{ local.X - static_cast<float>(m_contentBounds.X), local.Y - static_cast<float>(m_contentBounds.Y) };
}

void TreeView::ScrollOffset(float value)
{
    StopScrollAnimation();
    m_scroll = std::clamp(value, 0.0f, MaxScroll());
    m_scrollTarget = m_scroll;
    ApplyScrollToItems();
    SyncWindow();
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
    int row = -1;
    for (int i = 0; i < static_cast<int>(m_visible.size()); ++i)
    {
        if (m_visible[i] == node)
        {
            row = i;
            break;
        }
    }
    if (row < 0)
    {
        return;
    }
    const float viewport = ViewportHeight();
    StopScrollAnimation();
    m_scroll = static_cast<float>(row) * m_rowHeight - std::max(0.0f, (viewport - m_rowHeight) * 0.5f);
    m_scrollTarget = m_scroll;
    ClampScroll();
    ApplyScrollToItems();
    SyncWindow();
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
        ApplyScrollToItems();
        SyncWindow();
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
        ApplyScrollToItems();
        SyncWindow();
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
    const float maxScroll = MaxScroll();
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, maxScroll);

    const float diff = m_scrollTarget - m_scroll;
    const bool done = std::abs(diff) < 0.4f;
    if (done)
    {
        m_scroll = m_scrollTarget;
    }
    else
    {
        // 指数缓动：15ms 一帧，约 150ms 收敛
        m_scroll += diff * 0.32f;
    }

    ApplyScrollToItems();
    SyncWindow();
    InvalidateRender(); // 滚动条位置

    if (done)
    {
        StopScrollAnimation();
    }
}

void TreeView::OnAttached()
{
    ContentControl::OnAttached(); // 把已有的行容器挂到新的宿主视觉上
    m_scrollTimer = 0;            // 旧宿主上的定时器 id 作废
}

void TreeView::OnDetached()
{
    StopScrollAnimation();
    ContentControl::OnDetached(); // 摘下所有行容器的视觉
    m_surface = nullptr;
}

void TreeView::OnLayoutApplied()
{
    // 视口尺寸可能变了：夹紧偏移 → 重算挂载窗口 → 对齐视觉
    EnsureVisible();
    ClampScroll();
    SyncWindow();
    ApplyScrollToItems();
}

//---------------- 挂载窗口 ----------------

std::span<const std::shared_ptr<Control>> TreeView::Children() const
{
    if (m_childrenViewDirty)
    {
        m_childrenView.clear();
        m_childrenView.reserve(m_slots.size());
        for (const auto &slot : m_slots)
        {
            m_childrenView.push_back(slot.host);
        }
        m_childrenViewDirty = false;
    }
    return std::span<const std::shared_ptr<Control>>{ m_childrenView };
}

void TreeView::SyncWindow()
{
    if (m_syncing)
    {
        return;
    }

    EnsureVisible();

    const int count = VisibleCount();
    if (count <= 0)
    {
        if (!m_slots.empty())
        {
            ResetMounts();
        }
        return;
    }

    // 可见区间；视口尚未测量（首帧）时至少挂上开头几行
    const int firstVisible = std::clamp(static_cast<int>(m_scroll / m_rowHeight), 0, count - 1);
    const int lastVisible = std::clamp(
        static_cast<int>((m_scroll + std::max(0.0f, ViewportHeight())) / m_rowHeight),
        firstVisible, count - 1);
    const int wantFirst = std::max(0, firstVisible - kOverscan);
    const int wantLast = std::min(count - 1, lastVisible + kOverscan);
    if (wantFirst > wantLast)
    {
        return;
    }

    m_syncing = true;

    // 先摘掉窗口外的行（倒序删除，下标不会失效）
    for (size_t i = m_slots.size(); i-- > 0;)
    {
        if (m_slots[i].row < wantFirst || m_slots[i].row > wantLast)
        {
            UnmountAt(i);
        }
    }

    // 再补齐窗口内的空缺
    for (int row = wantFirst; row <= wantLast; ++row)
    {
        const auto it = std::lower_bound(m_slots.begin(), m_slots.end(), row,
            [](const Slot &slot, int value) { return slot.row < value; });
        if (it == m_slots.end() || it->row != row)
        {
            MountRow(row);
        }
    }

    m_syncing = false;
}

void TreeView::MountRow(int row)
{
    EnsureVisible();
    if (row < 0 || row >= VisibleCount())
    {
        return;
    }

    TreeViewNode *node = m_visible[static_cast<size_t>(row)];
    const int depth = m_visibleDepth[static_cast<size_t>(row)];
    const bool selected = m_selected.lock().get() == node;

    std::shared_ptr<Control> content;
    std::shared_ptr<Control> highlight;
    std::shared_ptr<Control> host;

    // 先从回收池里取一套行：滚回访问过的区域时不再重建控件
    if (CanRecycle() && !m_recycled.empty())
    {
        content = std::move(m_recycled.back().content);
        highlight = std::move(m_recycled.back().highlight);
        host = std::move(m_recycled.back().host);
        m_recycled.pop_back();
    }

    // 池里没取到行：本次挂载需要新建整套控件树
    if (!host)
    {
        content = m_renderNode ? m_renderNode(*node, depth, selected) : std::make_shared<DefaultNodeRow>();
        if (!content)
        {
            return; // 渲染器返回空：这一行留白
        }

        // 同一个控件不能同时挂在两行上（渲染器误返回共享控件时直接忽略）
        for (const auto &slot : m_slots)
        {
            if (slot.content == content)
            {
                return;
            }
        }

        highlight = std::make_shared<Control>();
        highlight->CornerRadius(4.0f);
        highlight->Margin(DimensionThickness{
            DimensionValue::Point(4.0f), DimensionValue::Point(2.0f),
            DimensionValue::Point(4.0f), DimensionValue::Point(2.0f) });
        host = std::make_shared<RowHost>(content, highlight);
    }

    // 复用与新建统一走 bind：新建的行同样要把首个数据填进去
    BindRow(*content, *node, depth, selected);

    // 选中态 / 位置每轮都重设
    SetOverlayColor(*highlight, selected ? kSelectedOverlay : kTransparent);

    // 按行号插入，保持挂载顺序与数据顺序一致
    const auto pos = std::lower_bound(m_slots.begin(), m_slots.end(), row,
        [](const Slot &slot, int value) { return slot.row < value; });
    const size_t position = static_cast<size_t>(pos - m_slots.begin());
    m_slots.insert(m_slots.begin() + static_cast<ptrdiff_t>(position),
        Slot{ row, node, depth, host, highlight, content });
    m_childrenViewDirty = true;

    AttachChild(*host);

    // 树接管行的位置与尺寸：铺满内容区宽（右侧让出滚动条槽），top = 行号 * 行高
    host->Position(PositionType::Absolute);
    host->Inset(Edge::Left, DimensionValue::Point(0.0f));
    host->Inset(Edge::Right, DimensionValue::Point(kScrollBarGutter));
    host->Inset(Edge::Top, DimensionValue::Point(static_cast<float>(row) * m_rowHeight));
    host->Height(DimensionValue::Point(m_rowHeight));

    // 新挂载行立即对齐当前滚动位置（布局计算结果出来后会再落一次）
    host->Scroll(Point{ 0.0f, -m_scroll });

    InvalidateLayout();
}

void TreeView::UnmountAt(size_t position)
{
    if (position >= m_slots.size())
    {
        return;
    }

    Slot slot = std::move(m_slots[position]);
    m_slots.erase(m_slots.begin() + static_cast<ptrdiff_t>(position));
    m_childrenViewDirty = true;

    DetachChild(*slot.host);

    // 启用复用时整套行收进回收池，下次滚回来直接 bind 刷新数据
    if (CanRecycle())
    {
        RecycleSlot(std::move(slot));
    }

    InvalidateLayout();
}

void TreeView::RecycleSlot(Slot &&slot)
{
    if (!slot.host || !slot.content || m_recycled.size() >= kMaxRecycled)
    {
        return; // 池已满：直接丢弃，控件随 shared_ptr 一同释放
    }

    m_recycled.push_back(Recycled{ std::move(slot.host), std::move(slot.highlight), std::move(slot.content) });
}

void TreeView::ResetMounts()
{
    if (m_slots.empty())
    {
        return;
    }

    for (auto &slot : m_slots)
    {
        DetachChild(*slot.host);
        if (CanRecycle())
        {
            RecycleSlot(std::move(slot));
        }
    }
    m_slots.clear();
    m_childrenViewDirty = true;

    if (IsAttached())
    {
        InvalidateLayout(); // 下一帧按新窗口重挂
    }
}

void TreeView::ApplyScrollToItems()
{
    // 只平移视觉：不重排，命中坐标由 PointToRoot 自动换算
    const Point offset{ 0.0f, -m_scroll };
    for (auto &slot : m_slots)
    {
        slot.host->Scroll(offset);
    }
}

//---------------- 命中 ----------------

bool TreeView::IsOnExpander(float contentX, int row) const
{
    if (row < 0 || row >= static_cast<int>(m_visibleDepth.size()))
    {
        return false;
    }
    const float box = kLeftInset + static_cast<float>(m_visibleDepth[static_cast<size_t>(row)]) * m_indent;
    return contentX >= box && contentX <= box + kExpanderBox;
}

TreeView::ScrollBar TreeView::Bar() const
{
    ScrollBar bar;
    const float w = ContentSize().Width;
    const float h = ViewportHeight();
    const float content = ContentHeight();
    if (content <= h || h <= 0.0f || w <= 10.0f)
    {
        return bar;
    }
    bar.visible = true;
    bar.width = 6.0f;
    bar.x = w - 10.0f;
    bar.trackTop = 4.0f;
    bar.trackHeight = h - 8.0f;
    bar.thumbHeight = std::clamp(bar.trackHeight * h / content,
        std::min(28.0f, bar.trackHeight), bar.trackHeight);
    const float maxScroll = MaxScroll();
    const float t = maxScroll > 0.0f ? std::clamp(m_scroll / maxScroll, 0.0f, 1.0f) : 0.0f;
    bar.thumbTop = bar.trackTop + (bar.trackHeight - bar.thumbHeight) * t;
    return bar;
}

float TreeView::ScrollFromThumbY(float contentY, const ScrollBar &bar) const
{
    const float travel = std::max(1.0f, bar.trackHeight - bar.thumbHeight);
    const float t = std::clamp((contentY - bar.trackTop - bar.thumbHeight * 0.5f) / travel, 0.0f, 1.0f);
    return t * MaxScroll();
}

//---------------- 渲染（空态 + 滚动条） ----------------

void TreeView::RenderOverride()
{
    const Size content = ContentSize();
    if (content.Width <= 0.0f || content.Height <= 0.0f)
    {
        if (m_surface)
        {
            m_contentVisual.Brush(nullptr);
            m_surface = nullptr;
        }
        return;
    }

    EnsureVisible();
    const int count = VisibleCount();
    const ScrollBar bar = Bar();

    // 有行且无需画滚动条：清掉 surface，行内容全在子视觉里
    if (count > 0 && !bar.visible)
    {
        if (m_surface)
        {
            m_contentVisual.Brush(nullptr);
            m_surface = nullptr;
        }
        return;
    }

    D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
    if (!draw)
    {
        return;
    }

    if (count == 0)
    {
        auto layout = D2D::MakeTextLayout(L"暂无内容", 13.0f, content.Width);
        if (layout)
        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hintBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorSecondary), hintBrush.GetAddressOf());
            layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            draw->DrawTextLayout(D2D1_POINT_2F{ 16.0f, content.Height * 0.5f - 9.0f }, layout.Get(), hintBrush.Get());
        }
        return;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumbBrush;
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x14), barBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x59), thumbBrush.GetAddressOf());

    const D2D1_RECT_F track{ bar.x, bar.trackTop, bar.x + bar.width, bar.trackTop + bar.trackHeight };
    draw->FillRoundedRectangle(D2D1_ROUNDED_RECT{ track, 3.0f, 3.0f }, barBrush.Get());

    const D2D1_RECT_F thumb{ bar.x, bar.thumbTop, bar.x + bar.width, bar.thumbTop + bar.thumbHeight };
    draw->FillRoundedRectangle(D2D1_ROUNDED_RECT{ thumb, 3.0f, 3.0f }, thumbBrush.Get());
}

//---------------- 命中测试与指针 ----------------

Control *TreeView::HitTest(Point pointInRoot)
{
    if (EffectiveDisplay() == gui::DisplayMode::Contents)
    {
        return ContentControl::HitTest(pointInRoot);
    }
    if (EffectiveDisplay() == gui::DisplayMode::None || !IsHitTestVisible())
    {
        return nullptr;
    }

    const Point local = PointFromRoot(pointInRoot);
    if (local.X < 0.0f || local.Y < 0.0f ||
        local.X > static_cast<float>(ActualWidth()) || local.Y > static_cast<float>(ActualHeight()))
    {
        return nullptr;
    }

    // 滚动条在最上层：命中树自己，才能拖动滑块
    const Point content = ContentPoint(local);
    if (Bar().visible && content.X >= ContentSize().Width - kScrollBarGutter)
    {
        return this;
    }

    // 行内容优先命中（行内按钮等可正常点击），按下事件再冒泡回树选中该行
    for (auto it = m_slots.rbegin(); it != m_slots.rend(); ++it)
    {
        if (Control *hit = it->host->HitTest(pointInRoot))
        {
            return hit;
        }
    }

    return this;
}

void TreeView::OnPointerPressed(PointerArgs &args)
{
    const ScrollBar bar = Bar();
    const Point content = ContentPoint(args.Position);
    if (bar.visible && content.X >= ContentSize().Width - kScrollBarGutter)
    {
        // 拖动滚动条
        m_draggingThumb = true;
        StopScrollAnimation();
        m_scroll = std::clamp(ScrollFromThumbY(content.Y, bar), 0.0f, MaxScroll());
        m_scrollTarget = m_scroll;
        ApplyScrollToItems();
        SyncWindow();
        InvalidateRender();
        args.Handled = true;
        return;
    }

    const int row = RowAtLocalY(args.Position.Y);
    if (row < 0)
    {
        // 空白区域点击：吞掉事件但不改变选择
        args.Handled = true;
        return;
    }

    EnsureVisible();
    TreeViewNode *node = m_visible[static_cast<size_t>(row)];
    const bool onExpander = node->HasChildren() && IsOnExpander(content.X, row);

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

    if (!m_draggingThumb)
    {
        return;
    }

    const Point content = ContentPoint(args.Position);
    m_scroll = std::clamp(ScrollFromThumbY(content.Y, Bar()), 0.0f, MaxScroll());
    m_scrollTarget = m_scroll;
    ApplyScrollToItems();
    SyncWindow();
    InvalidateRender();
}

void TreeView::OnPointerReleased(PointerArgs &args)
{
    (void)args;
    m_draggingThumb = false;
}

void TreeView::OnPointerWheel(PointerWheelArgs &args)
{
    const float maxScroll = MaxScroll();
    if (maxScroll <= 0.0f)
    {
        return; // 不可滚动：交给祖先（例如外层 ScrollView）
    }

    m_scrollTarget = std::clamp(
        m_scrollTarget - static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA) * m_rowHeight * 3.0f,
        0.0f, maxScroll);
    StartScrollAnimation();
    args.Handled = true;
}

} // namespace gui
