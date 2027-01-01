#include "gui/Controls/TabView.h"

#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1.h>

#include <algorithm>
#include <cmath>

namespace gui
{
    RegisterControl(TabView)
    namespace
    {
        D2D1_RECT_F ToD2DRect(float left, float top, float right, float bottom)
        {
            return D2D1::RectF(left, top, right, bottom);
        }

        /// 建一个单行、指定对齐方式的 TextFormat
        Microsoft::WRL::ComPtr<IDWriteTextFormat> MakeTextFormat(float fontSize,
            DWRITE_TEXT_ALIGNMENT alignment, DWRITE_PARAGRAPH_ALIGNMENT paragraph,
            gui::FontWeight weight = gui::FontWeight::Normal)
        {
            Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
            const auto factory = D2D::Get().DWriteFactory();
            if (!factory)
            {
                return format;
            }
            if (FAILED(factory->CreateTextFormat(L"Segoe UI", nullptr,
                static_cast<DWRITE_FONT_WEIGHT>(weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                fontSize, L"", format.GetAddressOf())))
            {
                return nullptr;
            }
            format->SetTextAlignment(alignment);
            format->SetParagraphAlignment(paragraph);
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            return format;
        }

        /// 只在上方两角倒圆的填充路径：标签贴在标签条底部，下方保持直角
        void FillTopRoundedRect(ID2D1DeviceContext* dc, const D2D1_RECT_F& rect, float radius, ID2D1Brush* brush)
        {
            Microsoft::WRL::ComPtr<ID2D1Factory> factory;
            dc->GetFactory(factory.GetAddressOf());
            Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
            if (!factory || FAILED(factory->CreatePathGeometry(geometry.GetAddressOf())))
            {
                return;
            }
            Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(geometry->Open(sink.GetAddressOf())))
            {
                return;
            }

            const float r = std::max(0.0f, std::min(radius, (rect.right - rect.left) * 0.5f));
            auto arcTo = [&](D2D1_POINT_2F end)
            {
                D2D1_ARC_SEGMENT arc{};
                arc.point = end;
                arc.size = D2D1::SizeF(r, r);
                arc.rotationAngle = 0.0f;
                arc.sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE;
                arc.arcSize = D2D1_ARC_SIZE_SMALL;
                sink->AddArc(arc);
            };

            sink->BeginFigure(D2D1::Point2F(rect.left, rect.bottom), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(rect.left, rect.top + r));
            if (r > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.left + r, rect.top));
            }
            sink->AddLine(D2D1::Point2F(rect.right - r, rect.top));
            if (r > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.right, rect.top + r));
            }
            sink->AddLine(D2D1::Point2F(rect.right, rect.bottom));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();

            dc->FillGeometry(geometry.Get(), brush);
        }
    } // namespace

    //====================================================================
    // 构造 / 析构
    //====================================================================

    TabView::TabView()
    {
        m_headerHeight = fluent::TabViewHeaderHeight;
        MinWidth(DimensionValue::Point(fluent::TabViewMinWidth));
        MinHeight(DimensionValue::Point(fluent::TabViewMinHeight));
    }

    TabView::~TabView()
    {
        // 先把当前内容从 Yoga / 视觉树上摘下来，再释放标签列表
        DetachSelectedContent();
        m_items.clear();
    }

    //====================================================================
    // 标签管理
    //====================================================================

    std::size_t TabView::AddItem(std::wstring title, std::shared_ptr<Control> content)
    {
        InsertItem(m_items.size(), std::move(title), std::move(content));
        return m_items.size() - 1;
    }

    void TabView::InsertItem(std::size_t index, std::wstring title, std::shared_ptr<Control> content)
    {
        Item item;
        item.Title = std::move(title);
        item.Content = std::move(content);
        if (index > m_items.size())
        {
            index = m_items.size();
        }
        m_items.insert(m_items.begin() + static_cast<std::ptrdiff_t>(index), std::move(item));

        UpdateTabWidths();
        if (m_selectedIndex < 0)
        {
            // 第一个标签自动选中（与 WinUI 一致）
            m_selectedIndex = static_cast<int>(index);
            SyncSelectedContent();
            InvalidateLayout();
            InvalidateRender();
            m_selectionChanged(m_selectedIndex);
            return;
        }
        if (static_cast<int>(index) <= m_selectedIndex)
        {
            // 插到当前选中项之前，选中下标跟着后移
            ++m_selectedIndex;
        }
        InvalidateLayout();
        InvalidateRender();
    }

    void TabView::RemoveItem(std::size_t index)
    {
        if (index >= m_items.size())
        {
            return;
        }

        const bool removingSelected = static_cast<int>(index) == m_selectedIndex;
        if (removingSelected)
        {
            // 先摘内容再删条目：Yoga / 视觉子节点不能留在已删除的对象上
            DetachSelectedContent();
            m_selectedIndex = -1;
        }

        m_items.erase(m_items.begin() + static_cast<std::ptrdiff_t>(index));

        if (removingSelected)
        {
            const int count = static_cast<int>(m_items.size());
            const int next = count == 0 ? -1 : std::min(static_cast<int>(index), count - 1);
            m_selectedIndex = next;
            SyncSelectedContent();
            m_selectionChanged(next);
        }
        else if (static_cast<int>(index) < m_selectedIndex)
        {
            --m_selectedIndex;
        }

        UpdateTabWidths();
        InvalidateLayout();
        InvalidateRender();
    }

    void TabView::ClearItems()
    {
        if (m_items.empty())
        {
            return;
        }
        DetachSelectedContent();
        m_items.clear();
        m_selectedIndex = -1;
        UpdateTabWidths();
        InvalidateLayout();
        InvalidateRender();
        m_selectionChanged(-1);
    }

    const std::wstring& TabView::ItemTitle(std::size_t index) const
    {
        static const std::wstring empty;
        return index < m_items.size() ? m_items[index].Title : empty;
    }

    void TabView::ItemTitle(std::size_t index, std::wstring title)
    {
        if (index >= m_items.size() || m_items[index].Title == title)
        {
            return;
        }
        m_items[index].Title = std::move(title);
        UpdateTabWidths();
        InvalidateMeasure(); // 标签宽度变化不影响容器尺寸，但标签矩形要重算
        InvalidateRender();
    }

    //====================================================================
    // 选中
    //====================================================================

    void TabView::SelectedIndex(int value)
    {
        const int count = static_cast<int>(m_items.size());
        const int next = count == 0 ? -1 : std::clamp(value, -1, count - 1);
        if (next == m_selectedIndex)
        {
            return;
        }

        m_selectedIndex = next;
        SyncSelectedContent();
        InvalidateLayout();
        InvalidateRender();
        m_selectionChanged(m_selectedIndex);
    }

    Control* TabView::SelectedContent() const noexcept
    {
        if (m_selectedIndex < 0 || m_selectedIndex >= static_cast<int>(m_items.size()))
        {
            return nullptr;
        }
        return m_items[m_selectedIndex].Content.get();
    }

    void TabView::HeaderHeight(float value)
    {
        const float next = std::max(0.0f, value);
        if (next == m_headerHeight)
        {
            return;
        }
        m_headerHeight = next;
        if (m_attachedContent)
        {
            // 内容起点跟着标签条高度走
            m_attachedContent->Margin(Edge::Top, DimensionValue::Point(m_headerHeight));
        }
        m_tabRectsDirty = true;
        InvalidateMeasure();
        InvalidateRender();
    }

    winrt::event_token TabView::SelectionChanged(winrt::delegate<int> e)
    {
        return m_selectionChanged.add(std::move(e));
    }

    void TabView::SelectionChanged(winrt::event_token token)
    {
        m_selectionChanged.remove(token);
    }

    //====================================================================
    // 内容挂载
    //====================================================================

    void TabView::DetachSelectedContent()
    {
        if (!m_attachedContent)
        {
            return;
        }
        UnlinkChild(*m_attachedContent);
        m_attachedContent.reset();
    }

    void TabView::SyncSelectedContent()
    {
        DetachSelectedContent();

        Control* content = SelectedContent();
        if (!content)
        {
            return;
        }

        // 内容从标签条下方开始：用上外边距把内容推到标签条之后
        content->Margin(Edge::Top, DimensionValue::Point(m_headerHeight));
        LinkChild(*content);
        m_attachedContent = m_items[m_selectedIndex].Content;
    }

    //====================================================================
    // 标签几何
    //====================================================================

    void TabView::UpdateTabWidths()
    {
        for (auto& item : m_items)
        {
            item.Layout = D2D::MakeTextLayout(item.Title, fluent::TabViewFontSize);
            float textWidth = 0.0f;
            if (item.Layout)
            {
                item.Layout->SetFontSize(fluent::TabViewFontSize, { 0, UINT32_MAX });
                item.Layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                DWRITE_TEXT_METRICS metrics{};
                item.Layout->GetMetrics(&metrics);
                textWidth = std::ceil(metrics.widthIncludingTrailingWhitespace);
            }
            else
            {
                textWidth = static_cast<float>(item.Title.size()) * 8.0f;
            }
            item.Width = std::max(fluent::TabViewTabMinWidth, textWidth + fluent::TabViewTabPadding * 2.0f);
        }
        m_tabRectsDirty = true;
    }

    const std::vector<Rect>& TabView::TabRects() const
    {
        if (!m_tabRectsDirty)
        {
            return m_tabRects;
        }

        m_tabRects.clear();
        m_tabRects.reserve(m_items.size());
        float x = 0.0f;
        for (const auto& item : m_items)
        {
            m_tabRects.push_back(Rect{ x, 0.0f, item.Width, m_headerHeight });
            x += item.Width;
        }
        m_tabRectsDirty = false;
        return m_tabRects;
    }

    int TabView::TabAt(Point pointLocal) const
    {
        const Size content = ContentSize();
        const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
        const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;
        if (x < 0.0f || y < 0.0f || x >= content.Width || y >= m_headerHeight)
        {
            return -1;
        }

        const auto& rects = TabRects();
        for (std::size_t i = 0; i < rects.size(); ++i)
        {
            const Rect& rect = rects[i];
            if (x >= rect.X && x < rect.X + rect.Width)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    //====================================================================
    // 渲染
    //====================================================================

    void TabView::RenderOverride()
    {
        const Size content = ContentSize();
        if (content.Width <= 0.0f || content.Height <= 0.0f || m_headerHeight <= 0.0f)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
        if (!draw)
        {
            return;
        }

        const bool enabled = IsEnabled();
        const auto& rects = TabRects();
        if (rects.empty())
        {
            return;
        }

        // 标题与选中下划线都以标签为中心对称排布
        const auto normalFormat = MakeTextFormat(fluent::TabViewFontSize,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const auto selectedFormat = MakeTextFormat(fluent::TabViewFontSize,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, gui::FontWeight::SemiBold);

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), brush.GetAddressOf());
        if (!brush)
        {
            return;
        }

        // 标签只画在标签条范围内，超出容器宽度的部分直接裁掉
        draw->PushAxisAlignedClip(ToD2DRect(0.0f, 0.0f, content.Width, m_headerHeight),
            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        for (std::size_t i = 0; i < rects.size(); ++i)
        {
            const Rect& rect = rects[i];
            if (rect.X >= content.Width)
            {
                break; // 后面的标签完全在可视区外
            }

            const int index = static_cast<int>(i);
            const bool selected = index == m_selectedIndex;
            const bool hovered = enabled && index == m_hoverIndex;
            const bool pressed = enabled && index == m_pressedIndex;

            const D2D1_RECT_F tabRect = ToD2DRect(rect.X, rect.Y,
                rect.X + rect.Width, rect.Y + rect.Height);
            if (selected || pressed || hovered)
            {
                Color fill = fluent::ControlFillColorDefault;
                if (pressed)
                {
                    fill = fluent::ControlAltFillColorTertiary;
                }
                else if (hovered && !selected)
                {
                    fill = fluent::ControlAltFillColorSecondary;
                }
                brush->SetColor(Colors::ToD2DColor(fill));
                FillTopRoundedRect(draw.Context(), tabRect, fluent::TabViewTabCornerRadius, brush.Get());
            }

            // 标题（选中标签用半粗体）
            const auto& item = m_items[i];
            const float textWidth = std::max(0.0f, rect.Width - fluent::TabViewTabPadding * 2.0f);
            if (!item.Title.empty() && textWidth > 0.0f)
            {
                IDWriteTextFormat* format = selected ? selectedFormat.Get() : normalFormat.Get();
                if (format)
                {
                    Color textColor = fluent::TextFillColorSecondary;
                    if (!enabled)
                    {
                        textColor = fluent::TextFillColorDisabled;
                    }
                    else if (selected)
                    {
                        textColor = fluent::TextFillColorPrimary;
                    }
                    brush->SetColor(Colors::ToD2DColor(textColor));

                    const D2D1_RECT_F textRect = ToD2DRect(rect.X + fluent::TabViewTabPadding, 0.0f,
                        rect.X + fluent::TabViewTabPadding + textWidth, m_headerHeight);
                    draw->DrawText(item.Title.c_str(), static_cast<UINT32>(item.Title.size()), format,
                        textRect, brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                }
            }

            // 选中标签底部的强调色横条
            if (selected)
            {
                const float inset = fluent::TabViewTabPadding;
                const float barLeft = rect.X + inset;
                const float barRight = rect.X + rect.Width - inset;
                if (barRight > barLeft)
                {
                    brush->SetColor(Colors::ToD2DColor(enabled
                        ? fluent::AccentFillColorDefault : fluent::AccentFillColorDisabled));
                    const float barTop = m_headerHeight - fluent::TabViewIndicatorHeight;
                    const D2D1_ROUNDED_RECT bar{
                        ToD2DRect(barLeft, barTop, barRight, m_headerHeight),
                        fluent::TabViewIndicatorHeight * 0.5f, fluent::TabViewIndicatorHeight * 0.5f };
                    draw->FillRoundedRectangle(bar, brush.Get());
                }
            }
        }

        draw->PopAxisAlignedClip();

        // 标签条底部的细分割线
        brush->SetColor(Colors::ToD2DColor(fluent::ControlStrokeColorDefault));
        draw->FillRectangle(ToD2DRect(0.0f, m_headerHeight - 1.0f, content.Width, m_headerHeight),
            brush.Get());
    }

    void TabView::OnContentSizeChanged(Size)
    {
        // 宽度变化会让标签可视范围与命中范围变化
        m_tabRectsDirty = true;
        InvalidateRender();
    }

    void TabView::OnPseudoClassChanged(PseudoClass, bool)
    {
        if (!IsEnabled())
        {
            m_hoverIndex = -1;
            m_pressedIndex = -1;
        }
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void TabView::OnPointerPressed(PointerArgs& args)
    {
        const int index = TabAt(args.Position);
        if (index < 0)
        {
            return;
        }
        m_pressedIndex = index;
        m_hoverIndex = index;
        SetPseudoClass(PseudoClass::Pressed, true);
        InvalidateRender();
    }

    void TabView::OnPointerMoved(PointerArgs& args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver

        const int index = IsEnabled() ? TabAt(args.Position) : -1;
        if (index != m_hoverIndex)
        {
            m_hoverIndex = index;
            InvalidateRender();
        }
    }

    void TabView::OnPointerReleased(PointerArgs& args)
    {
        const int released = IsEnabled() ? TabAt(args.Position) : -1;
        const int pressed = m_pressedIndex;

        m_pressedIndex = -1;
        m_hoverIndex = released;

        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args); // 抬起后若仍在控件内，保持 hover

        // 只有「按下 → 在同一标签上抬起」才切换
        if (!args.IsCanceled && pressed >= 0 && pressed == released)
        {
            SelectedIndex(pressed);
        }
        InvalidateRender();
    }
} // namespace gui
