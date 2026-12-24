#include "gui/Controls/VirtualListView.h"

#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <cmath>

namespace gui
{
namespace
{
    /// 可见区间上下各多挂几项，滚动时不会露出空白
    constexpr int kOverscan = 2;

    /// 回收池上限：一次刷新最多卸载整屏行，留够一次回填的量即可，
    /// 超出直接丢弃（再多的行下次也会重新滚回视口）
    constexpr size_t kMaxRecycled = 32;

    /// 右侧留给滚动条的宽度
    constexpr float kScrollBarGutter = fluent::ScrollBarHitWidth;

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

    /// 行容器：内容 + 行分隔线 + 悬停高亮层 + 选中胶囊，后三层都不参与命中。
    ///
    /// 行容器在挂载期间保持稳定：悬停 / 选中变化只改这几层的颜色与位置，
    /// 不重建内容，因此宿主持有的「按下目标 / 悬停目标」指针不会指向被销毁的控件。
    class RowHost final : public ContentControl
    {
    public:
        explicit RowHost(std::shared_ptr<Control> content)
            : m_content(std::move(content))
        {
            FillParent(*m_content);
            // 子控件以 Yoga 子列表为准：构造时就建立父子关系（视觉随宿主挂载）
            LinkChild(*m_content);

            // 行底部的 1px 分隔线
            m_separator = std::make_shared<Control>();
            m_separator->IsHitTestVisible(false);
            m_separator->Position(PositionType::Absolute);
            m_separator->Inset(Edge::Left, DimensionValue::Point(0.0f));
            m_separator->Inset(Edge::Right, DimensionValue::Point(0.0f));
            m_separator->Inset(Edge::Bottom, DimensionValue::Point(0.0f));
            m_separator->Height(DimensionValue::Point(fluent::VirtualListRowSeparatorThickness));
            SetOverlayColor(*m_separator, fluent::VirtualListRowSeparatorColor);
            LinkChild(*m_separator);

            // 悬停底色：整行铺满、圆角 4
            m_highlight = std::make_shared<Control>();
            FillParent(*m_highlight);
            m_highlight->IsHitTestVisible(false);
            m_highlight->CornerRadius(fluent::VirtualListRowCornerRadius);
            SetOverlayColor(*m_highlight, fluent::Transparent);
            LinkChild(*m_highlight);

            // 选中胶囊：3 × 16 的强调色圆角条，垂直居中贴左边
            m_pill = std::make_shared<Control>();
            m_pill->IsHitTestVisible(false);
            m_pill->Position(PositionType::Absolute);
            m_pill->Inset(Edge::Left, DimensionValue::Point(fluent::VirtualListSelectionPillInsetX));
            m_pill->Width(DimensionValue::Point(fluent::VirtualListSelectionPillWidth));
            m_pill->Height(DimensionValue::Point(fluent::VirtualListSelectionPillHeight));
            m_pill->CornerRadius(fluent::VirtualListSelectionPillCornerRadius);
            SetOverlayColor(*m_pill, fluent::Transparent);
            LinkChild(*m_pill);
        }

        /// 悬停 / 选中：只改高亮层与胶囊的颜色，行内容保持原样
        void SetState(bool hovered, bool selected, float rowHeight)
        {
            SetOverlayColor(*m_highlight, hovered && !selected
                ? fluent::VirtualListRowFillPointerOver : fluent::Transparent);
            SetOverlayColor(*m_pill, selected
                ? fluent::VirtualListSelectionPillFill : fluent::Transparent);
            if (selected)
            {
                const float top = std::max(0.0f,
                    (rowHeight - fluent::VirtualListSelectionPillHeight) * 0.5f);
                m_pill->Inset(Edge::Top, DimensionValue::Point(top));
            }
        }

    private:
        std::shared_ptr<Control> m_content;
        std::shared_ptr<Control> m_separator;
        std::shared_ptr<Control> m_highlight;
        std::shared_ptr<Control> m_pill;
    };
} // namespace

VirtualListView::VirtualListView()
{
    // 尺寸由父容器的 flex 布局决定；给一个可见的最小高度，避免忘了设高度时整块塌成 0
    MinHeight(DimensionValue::Point(100.0f));
    // 列表必须裁掉视口外的行（局部滚出可见区的行仍挂在视觉树里）
    ClipToBounds(true);
}

VirtualListView::~VirtualListView()
{
    StopScrollAnimation();
}

//====================================================================
// 数据
//====================================================================

void VirtualListView::ItemCount(ItemCountProvider provider)
{
    m_count = std::move(provider);

    // 数据源换了：滚动与选中都从头开始
    StopScrollAnimation();
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    m_selected = -1;
    Refresh();
}

void VirtualListView::RenderItem(ItemRenderer renderer)
{
    m_renderItem = std::move(renderer);
    m_bindItem = nullptr; // 只给 create 时无法把新数据写进旧视图，不能复用
    m_recycled.clear();
    Refresh();
}

void VirtualListView::RenderItem(ItemRenderer create, ItemBinder bind)
{
    m_renderItem = std::move(create);
    m_bindItem = std::move(bind);

    // 创建 / 绑定规则变了：池里的旧行不再保证与新规则兼容
    m_recycled.clear();
    Refresh();
}

void VirtualListView::ItemViewType(ItemViewTypeProvider provider)
{
    m_viewType = std::move(provider);

    // 类型划分变了：池里的行不能再按新类型复用
    m_recycled.clear();
    Refresh();
}

int VirtualListView::ViewTypeAt(int index) const
{
    return m_viewType ? m_viewType(index) : 0;
}

void VirtualListView::ItemHeight(ItemHeightProvider provider)
{
    m_itemHeight = std::move(provider);
    Refresh();
}

void VirtualListView::Refresh()
{
    const int count = ItemCount();
    if (m_selected >= count)
    {
        m_selected = -1; // 选中的项被删掉了
    }
    if (m_hoverIndex >= count)
    {
        m_hoverIndex = -1;
    }

    // 项数 / 项高都可能变了：偏移缓存作废，已挂载项按新内容重建
    m_offsets.clear();
    ResetMounts();
    EnsureOffsets();
    ClampScroll();
    SyncWindow();
    InvalidateRender();
    UpdateScrollBarVisual();
}

int VirtualListView::ItemCount() const
{
    return m_count ? std::max(0, m_count()) : 0;
}

float VirtualListView::ItemHeightAt(int index) const
{
    if (m_itemHeight)
    {
        const float height = m_itemHeight(index);
        if (std::isfinite(height) && height > 0.0f)
        {
            return height;
        }
    }
    return m_rowHeight;
}

void VirtualListView::RowHeight(float value)
{
    const float clamped = std::max(1.0f, value);
    if (clamped == m_rowHeight)
    {
        return;
    }
    m_rowHeight = clamped;
    if (!m_itemHeight)
    {
        Refresh(); // 所有项的高度都跟着变
    }
}

//====================================================================
// 偏移缓存
//====================================================================

void VirtualListView::EnsureOffsets()
{
    const int count = ItemCount();
    if (static_cast<int>(m_offsets.size()) == count + 1)
    {
        return;
    }

    m_offsets.assign(static_cast<size_t>(count) + 1, 0.0f);
    float y = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        m_offsets[static_cast<size_t>(i)] = y;
        y += ItemHeightAt(i);
    }
    m_offsets[static_cast<size_t>(count)] = y;

    // 索引与偏移都变了：已挂载项的 top 全部失效，等 SyncWindow 重挂
    ResetMounts();
}

float VirtualListView::ContentHeight() const
{
    return m_offsets.empty() ? 0.0f : m_offsets.back();
}

float VirtualListView::ViewportHeight() const
{
    return ContentSize().Height;
}

float VirtualListView::MaxScroll() const
{
    return std::max(0.0f, ContentHeight() - ViewportHeight());
}

void VirtualListView::ClampScroll()
{
    const float maxScroll = MaxScroll();
    m_scroll = std::clamp(m_scroll, 0.0f, maxScroll);
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, maxScroll);
}

int VirtualListView::IndexAt(float contentY) const
{
    const int count = ItemCount();
    if (count <= 0 || contentY < 0.0f || contentY >= ContentHeight())
    {
        return -1;
    }

    const auto it = std::upper_bound(m_offsets.begin(), m_offsets.end(), contentY);
    const int index = static_cast<int>(it - m_offsets.begin()) - 1;
    return std::clamp(index, 0, count - 1);
}

int VirtualListView::RowAtLocalY(float localY) const
{
    return IndexAt(localY - m_contentBounds.Y + m_scroll);
}

Point VirtualListView::ContentPoint(Point local) const
{
    return Point{ local.X - m_contentBounds.X, local.Y - m_contentBounds.Y };
}

//====================================================================
// 挂载窗口
//====================================================================

void VirtualListView::SyncWindow()
{
    if (m_syncing)
    {
        return;
    }

    EnsureOffsets();

    const int count = ItemCount();
    if (count <= 0 || !m_renderItem)
    {
        if (!m_slots.empty())
        {
            ResetMounts();
        }
        return;
    }

    // 可见区间；视口尚未测量（首帧）时至少挂上开头几项
    const int firstVisible = IndexAt(m_scroll);
    const int lastVisible = IndexAt(m_scroll + ViewportHeight());
    const int wantFirst = std::max(0, (firstVisible >= 0 ? firstVisible : 0) - kOverscan);
    const int wantLast = std::min(count - 1,
        (lastVisible >= 0 ? lastVisible : count - 1) + kOverscan);
    if (wantFirst > wantLast)
    {
        return;
    }

    m_syncing = true;

    // 先摘掉窗口外的项（倒序删除，下标不会失效）
    for (size_t i = m_slots.size(); i-- > 0;)
    {
        if (m_slots[i].index < wantFirst || m_slots[i].index > wantLast)
        {
            UnmountAt(i);
        }
    }

    // 再补齐窗口内的空缺
    for (int index = wantFirst; index <= wantLast; ++index)
    {
        const auto it = std::lower_bound(m_slots.begin(), m_slots.end(), index,
            [](const Slot &slot, int value) { return slot.index < value; });
        if (it == m_slots.end() || it->index != index)
        {
            MountItem(index);
        }
    }

    m_syncing = false;
}

void VirtualListView::MountItem(int index)
{
    const int viewType = ViewTypeAt(index);
    const bool selected = index == m_selected;
    const float height = ItemHeightAt(index);

    std::shared_ptr<Control> content;
    std::shared_ptr<Control> host;

    // 先从回收池里取一套同类型的行：滚回访问过的区域时不再重建控件
    if (m_bindItem)
    {
        for (auto it = m_recycled.begin(); it != m_recycled.end(); ++it)
        {
            if (it->viewType != viewType)
            {
                continue; // 类型不同：结构不一样，不能互相复用
            }
            content = std::move(it->content);
            host = std::move(it->host);
            m_recycled.erase(it);
            break;
        }
    }

    // 池里没取到同类型的行：本次挂载需要新建整套控件树
    if (!host)
    {
        content = m_renderItem(index, selected);
        if (!content)
        {
            return; // 渲染器返回空：这一项留白
        }

        // 同一个控件不能同时挂在两项上（渲染器误返回共享控件时直接忽略）
        for (const auto &slot : m_slots)
        {
            if (slot.content == content)
            {
                return;
            }
        }

        host = std::make_shared<RowHost>(content);
    }

    // 复用与新建统一走 bind：新建的行同样要把首个数据填进去
    if (m_bindItem)
    {
        m_bindItem(*content, index, selected);
    }

    // 悬停 / 选中态每轮都重设：复用来的行状态可能与上一份数据不同
    static_cast<RowHost *>(host.get())->SetState(index == m_hoverIndex, selected, height);

    // 按索引插入，保持挂载顺序与数据顺序一致
    const auto pos = std::lower_bound(m_slots.begin(), m_slots.end(), index,
        [](const Slot &slot, int value) { return slot.index < value; });
    const size_t position = static_cast<size_t>(pos - m_slots.begin());
    m_slots.insert(m_slots.begin() + static_cast<ptrdiff_t>(position),
        Slot{ index, viewType, host, content });

    // Yoga 子列表顺序即 Children() 顺序：插到与数据顺序一致的位置
    LinkChild(*host, position);

    // 列表接管项的位置与尺寸：铺满内容区宽（右侧让出滚动条槽），top = 偏移，height = 该项高度
    host->Position(PositionType::Absolute);
    host->Inset(Edge::Left, DimensionValue::Point(0.0f));
    host->Inset(Edge::Right, DimensionValue::Point(kScrollBarGutter));
    host->Inset(Edge::Top, DimensionValue::Point(m_offsets[static_cast<size_t>(index)]));
    host->Height(DimensionValue::Point(height));

    // 新挂载项立即对齐当前滚动位置（布局计算结果出来后会再落一次）
    host->Scroll(Point{ 0.0f, -m_scroll });

    InvalidateLayout();
}

void VirtualListView::UnmountAt(size_t position)
{
    if (position >= m_slots.size())
    {
        return;
    }

    Slot slot = std::move(m_slots[position]);
    m_slots.erase(m_slots.begin() + static_cast<ptrdiff_t>(position));

    UnlinkChild(*slot.host);

    // 启用复用时整套行收进回收池，下次滚回来直接 bind 刷新数据
    if (m_bindItem)
    {
        RecycleSlot(std::move(slot));
    }

    InvalidateLayout();
}

void VirtualListView::RecycleSlot(Slot &&slot)
{
    if (!slot.host || !slot.content || m_recycled.size() >= kMaxRecycled)
    {
        return; // 池已满：直接丢弃，控件随 shared_ptr 一同释放
    }

    m_recycled.push_back(Recycled{
        slot.viewType, std::move(slot.host), std::move(slot.content) });
}

void VirtualListView::ResetMounts()
{
    if (m_slots.empty())
    {
        return;
    }

    for (auto &slot : m_slots)
    {
        UnlinkChild(*slot.host);
        if (m_bindItem)
        {
            RecycleSlot(std::move(slot));
        }
    }
    m_slots.clear();

    if (IsAttached())
    {
        InvalidateLayout(); // 下一帧按新窗口重挂
    }
}

void VirtualListView::ApplyScrollToItems()
{
    // 只平移视觉：不重排，命中坐标由 PointToRoot 自动换算
    const Point offset{ 0.0f, -m_scroll };
    for (auto &slot : m_slots)
    {
        slot.host->Scroll(offset);
    }
    UpdateScrollBarVisual();
}

//====================================================================
// 选择
//====================================================================

winrt::event_token VirtualListView::SelectionChanged(winrt::delegate<int> e)
{
    return m_selectionChanged.add(std::move(e));
}

void VirtualListView::SelectionChanged(winrt::event_token token)
{
    m_selectionChanged.remove(token);
}

void VirtualListView::SelectRow(int index)
{
    if (index == m_selected)
    {
        return;
    }
    m_selected = index;
    ApplySelectionVisual();
    m_selectionChanged(m_selected);
}

void VirtualListView::SelectedIndex(int value)
{
    SelectRow(std::clamp(value, -1, ItemCount() - 1));
}

void VirtualListView::ApplySelectionVisual()
{
    // 只改高亮层与胶囊：已挂载的行容器与内容都保持原样
    for (auto &slot : m_slots)
    {
        static_cast<RowHost *>(slot.host.get())->SetState(
            slot.index == m_hoverIndex, slot.index == m_selected, ItemHeightAt(slot.index));
    }
}

void VirtualListView::UpdateHover(int index)
{
    if (index == m_hoverIndex)
    {
        return;
    }

    const int previous = m_hoverIndex;
    m_hoverIndex = index;

    // 只刷新新旧两行的悬停层，不重建内容
    for (auto &slot : m_slots)
    {
        if (slot.index != previous && slot.index != m_hoverIndex)
        {
            continue;
        }
        static_cast<RowHost *>(slot.host.get())->SetState(
            slot.index == m_hoverIndex, slot.index == m_selected, ItemHeightAt(slot.index));
    }
}

//====================================================================
// 滚动
//====================================================================

void VirtualListView::ScrollOffset(float value)
{
    EnsureOffsets();
    StopScrollAnimation();
    m_scroll = std::clamp(value, 0.0f, MaxScroll());
    m_scrollTarget = m_scroll;
    ApplyScrollToItems();
    SyncWindow();
}

void VirtualListView::ScrollToIndex(int index)
{
    EnsureOffsets();

    const int count = ItemCount();
    if (count <= 0)
    {
        return;
    }
    index = std::clamp(index, 0, count - 1);

    const float height = ItemHeightAt(index);
    const float viewport = ViewportHeight();
    StopScrollAnimation();
    m_scroll = m_offsets[static_cast<size_t>(index)] - std::max(0.0f, (viewport - height) * 0.5f);
    m_scrollTarget = m_scroll;
    ClampScroll();
    ApplyScrollToItems();
    SyncWindow();
}

//====================================================================
// 像素滚动动画
//====================================================================

void VirtualListView::StartScrollAnimation()
{
    // 动画已在跑：目标值刚被更新过，继续用现有定时器缓动即可
    if (m_scrollTimer)
    {
        return;
    }

    std::weak_ptr<VirtualListView> weak =
        std::static_pointer_cast<VirtualListView>(weak_from_this().lock());
    const bool started = m_scrollTimer.Start(15, [weak]
    {
        if (auto self = weak.lock())
        {
            self->TickScroll();
        }
    });

    if (!started)
    {
        // 没有可用定时器（无 DispatcherQueue）时直接落到目标位置，避免卡在半路
        m_scroll = m_scrollTarget;
        ApplyScrollToItems();
        SyncWindow();
    }
}

void VirtualListView::StopScrollAnimation()
{
    m_scrollTimer.Stop();
}

void VirtualListView::TickScroll()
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

    if (done)
    {
        StopScrollAnimation();
    }
}

void VirtualListView::OnAttached()
{
    ContentControl::OnAttached(); // 把已有的行容器挂到新的宿主视觉上
    m_scrollTimer.Stop();         // 旧宿主上的滚动动画作废

    const auto compositor = m_elementVisual.Compositor();
    m_scrollBarVisual = compositor.CreateShapeVisual();
    m_scrollBarVisual.IsVisible(false);
    m_scrollTrack = compositor.CreateRoundedRectangleGeometry();
    m_scrollThumb = compositor.CreateRoundedRectangleGeometry();
    auto track = compositor.CreateSpriteShape(m_scrollTrack);
    auto thumb = compositor.CreateSpriteShape(m_scrollThumb);
    // 与 ScrollView 一致：轨道透明，只画 ControlStrongFillColorDefault 的滑块
    track.FillBrush(compositor.CreateColorBrush(fluent::Transparent));
    thumb.FillBrush(compositor.CreateColorBrush(fluent::ScrollBarThumbFill));
    m_scrollBarVisual.Shapes().Append(track);
    m_scrollBarVisual.Shapes().Append(thumb);
    m_elementVisual.Children().InsertAtTop(m_scrollBarVisual);
}

void VirtualListView::OnDetached()
{
    StopScrollAnimation();
    ContentControl::OnDetached(); // 摘下所有行容器的视觉
    m_scrollBarVisual = nullptr;
    m_scrollTrack = nullptr;
    m_scrollThumb = nullptr;
    m_surface = nullptr;
}

void VirtualListView::OnLayoutApplied()
{
    // 视口尺寸可能变了：夹紧偏移 → 重算挂载窗口 → 对齐视觉
    EnsureOffsets();
    ClampScroll();
    SyncWindow();
    ApplyScrollToItems();
}

//====================================================================
// 滚动条
//====================================================================

VirtualListView::ScrollBar VirtualListView::Bar()
{
    EnsureOffsets();

    ScrollBar bar;
    const float height = ViewportHeight();
    const float contentHeight = ContentHeight();
    if (height <= 8.0f || ContentSize().Width <= 10.0f || contentHeight <= height)
    {
        return bar;
    }

    bar.visible = true;
    bar.width = fluent::ScrollBarThumbThickness;
    bar.x = static_cast<float>(ContentSize().Width) - fluent::ScrollBarEdgeMargin - bar.width;
    bar.trackTop = fluent::ScrollBarEdgeMargin;
    bar.trackHeight = height - fluent::ScrollBarEdgeMargin * 2.0f;
    bar.thumbHeight = std::clamp(bar.trackHeight * height / contentHeight,
        std::min(fluent::ScrollBarMinThumbLength, bar.trackHeight), bar.trackHeight);
    const float maxScroll = MaxScroll();
    const float t = maxScroll > 0.0f ? std::clamp(m_scroll / maxScroll, 0.0f, 1.0f) : 0.0f;
    bar.thumbTop = bar.trackTop + (bar.trackHeight - bar.thumbHeight) * t;
    return bar;
}

void VirtualListView::UpdateScrollBarVisual()
{
    if (!m_scrollBarVisual)
    {
        return;
    }

    const ScrollBar bar = Bar();
    m_scrollBarVisual.IsVisible(bar.visible);
    if (!bar.visible)
    {
        return;
    }

    const float scale = DpiScale();
    m_scrollBarVisual.Offset({ DipToPx(m_contentBounds.X, scale), DipToPx(m_contentBounds.Y, scale), 0.0f });
    m_scrollBarVisual.Size({ DipToPx(m_contentBounds.Width, scale), DipToPx(m_contentBounds.Height, scale) });
    m_scrollTrack.Offset({ bar.x * scale, bar.trackTop * scale });
    m_scrollTrack.Size({ bar.width * scale, bar.trackHeight * scale });
    m_scrollTrack.CornerRadius({ fluent::ScrollBarThumbCornerRadiusThin * scale,
        fluent::ScrollBarThumbCornerRadiusThin * scale });
    m_scrollThumb.Offset({ bar.x * scale, bar.thumbTop * scale });
    m_scrollThumb.Size({ bar.width * scale, bar.thumbHeight * scale });
    m_scrollThumb.CornerRadius({ fluent::ScrollBarThumbCornerRadiusThin * scale,
        fluent::ScrollBarThumbCornerRadiusThin * scale });
}

float VirtualListView::ScrollFromThumbY(float contentY, const ScrollBar &bar) const
{
    const float travel = std::max(1.0f, bar.trackHeight - bar.thumbHeight);
    const float t = std::clamp((contentY - bar.trackTop - bar.thumbHeight * 0.5f) / travel, 0.0f, 1.0f);
    return t * MaxScroll();
}

//====================================================================
// 自绘空态提示
//====================================================================

void VirtualListView::RenderOverride()
{
    const Size content = ContentSize();
    if (ItemCount() != 0 || content.Width <= 0.0f || content.Height <= 0.0f)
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

    auto layout = D2D::MakeTextLayout(L"暂无内容", fluent::TextBlockFontSize, content.Width);
    if (layout)
    {
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hintBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorSecondary), hintBrush.GetAddressOf());
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        draw->DrawTextLayout(D2D1_POINT_2F{ 16.0f, content.Height * 0.5f - 9.0f }, layout.Get(), hintBrush.Get());
    }
}

//====================================================================
// 命中测试与指针
//====================================================================

Control *VirtualListView::HitTest(Point pointInRoot)
{
    if (Visibility() == gui::Visibility::Collapsed || !IsHitTestVisible())
    {
        return nullptr;
    }

    const Point local = PointFromRoot(pointInRoot);
    if (local.X < 0.0f || local.Y < 0.0f ||
        local.X > static_cast<float>(ActualWidth()) || local.Y > static_cast<float>(ActualHeight()))
    {
        UpdateHover(-1);
        return nullptr;
    }

    // 滚动条在最上层：命中列表自己，才能拖动滑块
    const Point content = ContentPoint(local);
    if (Bar().visible && content.X >= static_cast<float>(ContentSize().Width) - kScrollBarGutter)
    {
        UpdateHover(-1);
        return this;
    }

    // 悬停底色由列表按行统一维护：行内容命中前先记下当前悬停的行
    UpdateHover(RowAtLocalY(local.Y));

    // 行的内容优先命中（项内按钮等可正常点击），按下事件再冒泡回列表选中该行
    for (auto it = m_slots.rbegin(); it != m_slots.rend(); ++it)
    {
        if (Control *hit = it->host->HitTest(pointInRoot))
        {
            return hit;
        }
    }

    return this;
}

void VirtualListView::OnPointerPressed(PointerArgs &args)
{
    EnsureOffsets();

    const ScrollBar bar = Bar();
    const Point content = ContentPoint(args.Position);
    if (bar.visible && content.X >= static_cast<float>(ContentSize().Width) - kScrollBarGutter)
    {
        // 拖动滚动条
        m_draggingThumb = true;
        StopScrollAnimation();
        m_scroll = std::clamp(ScrollFromThumbY(content.Y, bar), 0.0f, MaxScroll());
        m_scrollTarget = m_scroll;
        ApplyScrollToItems();
        SyncWindow();
        args.Handled = true;
        return;
    }

    // 按下落在某一行上：选中（点项内容 / 项内控件都会冒泡到这里）
    const int row = RowAtLocalY(args.Position.Y);
    if (row >= 0)
    {
        SelectRow(row);
        args.Handled = true;
    }
}

void VirtualListView::OnPointerMoved(PointerArgs &args)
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
}

void VirtualListView::OnPointerReleased(PointerArgs &args)
{
    (void)args;
    m_draggingThumb = false;
}

void VirtualListView::OnPointerWheel(PointerWheelArgs &args)
{
    EnsureOffsets();

    const float maxScroll = MaxScroll();
    if (maxScroll <= 0.0f)
    {
        return; // 不可滚动：交给祖先（例如外层 ScrollView）
    }

    // 一格滚轮 = 3 行，但以像素为单位缓动过去，而不是直接跳行
    m_scrollTarget = std::clamp(
        m_scrollTarget - static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA) * m_rowHeight * 3.0f,
        0.0f, maxScroll);
    StartScrollAnimation();
    args.Handled = true;
}

} // namespace gui
