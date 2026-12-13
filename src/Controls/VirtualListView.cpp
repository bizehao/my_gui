#include "gui/Controls/VirtualListView.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

namespace gui
{
namespace
{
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
} // namespace

VirtualListView::VirtualListView()
{
    MinHeight(DimensionValue::Point(100.0f));
    ControlStyle style;
    //style.normal.ClipToBounds(true);
    Style(std::move(style));
}

VirtualListView::~VirtualListView()
{
    StopScrollAnimation();
}

//====================================================================
// 数据
//====================================================================

void VirtualListView::SetItems(RowCountProvider count, RowProvider row)
{
    m_rowCount = std::move(count);
    m_rowAt = std::move(row);
    m_scroll = 0.0f;
    m_scrollTarget = 0.0f;
    m_selected = -1;
    m_hovered = -1;
    InvalidateRender();
}

void VirtualListView::Refresh()
{
    m_selected = std::min(m_selected, RowCount() - 1);
    if (m_selected < -1)
    {
        m_selected = -1;
    }
    ClampScroll();
    InvalidateRender();
}

int VirtualListView::RowCount() const
{
    return m_rowCount ? std::max(0, m_rowCount()) : 0;
}

void VirtualListView::RowHeight(float value)
{
    m_rowHeight = std::max(24.0f, value);
    ClampScroll();
    InvalidateRender();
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

    if (!m_uiHost)
    {
        // 宿主不支持定时器时直接落到目标位置，避免卡在半路
        m_scroll = m_scrollTarget;
        InvalidateRender();
        return;
    }

    std::weak_ptr<VirtualListView> weak =
        std::static_pointer_cast<VirtualListView>(weak_from_this().lock());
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

void VirtualListView::StopScrollAnimation()
{
    if (m_scrollTimer && m_uiHost)
    {
        m_uiHost->UnregisterTimer(m_scrollTimer);
    }
    m_scrollTimer = 0;
}

void VirtualListView::TickScroll()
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

    // 指数缓动：15ms 一帧，约 150ms 收敛
    m_scroll += diff * 0.32f;
    InvalidateRender();
}

void VirtualListView::OnAttached()
{
    // 定时器按需启动；这里只需确保新宿主上旧 id 已清空
    m_scrollTimer = 0;
}

void VirtualListView::OnDetached()
{
    StopScrollAnimation();
}

//====================================================================
// 选择与滚动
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
    InvalidateRender();
    m_selectionChanged(m_selected);
}

void VirtualListView::SelectedIndex(int value)
{
    const int count = RowCount();
    SelectRow(std::clamp(value, -1, count - 1));
}

void VirtualListView::ScrollOffset(float value)
{
    StopScrollAnimation();
    m_scroll = value;
    m_scrollTarget = value;
    ClampScroll();
    InvalidateRender();
}

float VirtualListView::ViewportHeight() const
{
    return static_cast<float>(ActualHeight() - m_padding.Top - m_padding.Bottom);
}

float VirtualListView::ContentHeight() const
{
    return static_cast<float>(RowCount()) * m_rowHeight;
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

void VirtualListView::ScrollToRow(int index)
{
    const int count = RowCount();
    if (count <= 0)
    {
        return;
    }
    index = std::clamp(index, 0, count - 1);
    const float viewport = ViewportHeight();
    StopScrollAnimation();
    m_scroll = static_cast<float>(index) * m_rowHeight - (viewport - m_rowHeight) * 0.5f;
    m_scrollTarget = m_scroll;
    ClampScroll();
    InvalidateRender();
}

int VirtualListView::RowAtY(float y) const
{
    // 绘制按整数像素偏移，命中测试也用同一个偏移，避免行内上下差异
    const float local = y + std::floor(m_scroll);
    if (local < 0.0f)
    {
        return -1;
    }
    const int index = static_cast<int>(local / m_rowHeight);
    return index < RowCount() ? index : -1;
}

//====================================================================
// Measure / Render
//====================================================================

Size VirtualListView::MeasureOverride(Size availableSize)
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

VirtualListView::ScrollBar VirtualListView::Bar() const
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

float VirtualListView::ScrollFromThumbY(float y, const ScrollBar &bar) const
{
    const float travel = std::max(1.0f, bar.trackHeight - bar.thumbHeight);
    const float t = std::clamp((y - bar.trackTop - bar.thumbHeight * 0.5f) / travel, 0.0f, 1.0f);
    return t * MaxScroll();
}

void VirtualListView::RenderOverride()
{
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

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> titleBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> subtitleBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> separatorBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hoverBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> selectedBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> iconBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumbBrush;

    const Color accent = fluent::AccentFillColorDefault;
    draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), titleBrush.GetAddressOf());
    draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorSecondary), subtitleBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x12), separatorBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x0A), hoverBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(accent, 0x22), selectedBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x14), barBrush.GetAddressOf());
    draw->CreateSolidColorBrush(WithAlpha(Color{ 0xFF, 0x00, 0x00, 0x00 }, 0x59), thumbBrush.GetAddressOf());

    const float width = contentW;
    const float height = contentH;
    const int count = RowCount();

    if (count == 0)
    {
        auto layout = D2D::MakeTextLayout(L"暂无内容", 13.0f, width);
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        draw->DrawTextLayout(D2D1_POINT_2F{ 16.0f, height * 0.5f - 9.0f }, layout.Get(), subtitleBrush.Get());
        return;
    }

    // 像素滚动：位置取整，文字始终落在整像素上，滚动时不会发虚
    const float offset = std::floor(m_scroll);
    const int first = std::max(0, static_cast<int>(offset / m_rowHeight));
    const int last = std::min(count - 1, static_cast<int>((offset + height) / m_rowHeight));

    for (int i = first; i <= last; ++i)
    {
        const float top = static_cast<float>(i) * m_rowHeight - offset;
        if (top + m_rowHeight < 0.0f || top > height)
        {
            continue;
        }

        const bool selected = (i == m_selected);
        const bool hovered = (i == m_hovered);

        if (selected || hovered)
        {
            const D2D1_RECT_F rect{ 4.0f, top + 2.0f, width - 14.0f, top + m_rowHeight - 2.0f };
            const D2D1_ROUNDED_RECT rounded{ rect, 8.0f, 8.0f };
            draw->FillRoundedRectangle(rounded, selected ? selectedBrush.Get() : hoverBrush.Get());
        }

        const ListItem item = m_rowAt ? m_rowAt(i) : ListItem{};

        // 图标占位：圆角色块
        const float iconSize = 32.0f;
        const float iconTop = top + (m_rowHeight - iconSize) * 0.5f;
        iconBrush.Reset();
        draw->CreateSolidColorBrush(Colors::ToD2DColor(item.iconColor), iconBrush.GetAddressOf());
        const D2D1_RECT_F iconRect{ 12.0f, iconTop, 12.0f + iconSize, iconTop + iconSize };
        const D2D1_ROUNDED_RECT iconRounded{ iconRect, 8.0f, 8.0f };
        draw->FillRoundedRectangle(iconRounded, iconBrush.Get());

        const float textX = 56.0f;
        const float textWidth = std::max(24.0f, width - textX - 24.0f);
        const float titleY = item.subtitle.empty() ? top + (m_rowHeight - 18.0f) * 0.5f : top + 7.0f;

        auto title = D2D::MakeTextLayout(Ellipsize(item.title, textWidth, 7.6f), 14.0f, textWidth);
        title->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        draw->DrawTextLayout(D2D1_POINT_2F{ textX, titleY }, title.Get(), titleBrush.Get());

        if (!item.subtitle.empty())
        {
            auto subtitle = D2D::MakeTextLayout(Ellipsize(item.subtitle, textWidth, 6.2f), 12.0f, textWidth);
            subtitle->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            draw->DrawTextLayout(D2D1_POINT_2F{ textX, top + 27.0f }, subtitle.Get(), subtitleBrush.Get());
        }

        if (i < count - 1)
        {
            const D2D1_RECT_F line{ textX, top + m_rowHeight - 1.0f, width - 16.0f, top + m_rowHeight };
            draw->FillRectangle(line, separatorBrush.Get());
        }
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

//====================================================================
// 指针
//====================================================================

void VirtualListView::OnPointerPressed(PointerArgs &args)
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

    const int row = RowAtY(args.Position.Y);
    if (row >= 0)
    {
        SelectRow(row);
        args.Handled = true;
    }
}

void VirtualListView::OnPointerMoved(PointerArgs &args)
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

    const int hovered = RowAtY(args.Position.Y);
    if (hovered != m_hovered)
    {
        m_hovered = hovered;
        InvalidateRender();
    }
}

void VirtualListView::OnPointerReleased(PointerArgs &args)
{
    (void)args;
    m_draggingThumb = false;
}

void VirtualListView::OnPointerWheel(PointerWheelArgs &args)
{
    // 一格滚轮 = 3 行，但以像素为单位缓动过去，而不是直接跳行
    m_scrollTarget -= static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA) * m_rowHeight * 3.0f;
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, MaxScroll());
    StartScrollAnimation();
    args.Handled = true;
}

} // namespace gui
