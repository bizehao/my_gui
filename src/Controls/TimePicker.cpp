#include "gui/Controls/TimePicker.h"

#include "gui/Controls/Popup.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace gui
{
    namespace
    {
        D2D1_RECT_F ToD2DRect(const Rect& rect)
        {
            return D2D1::RectF(rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height);
        }

        /// 建一个居中、单行的 TextFormat
        Microsoft::WRL::ComPtr<IDWriteTextFormat> MakeCenteredFormat(float fontSize, gui::FontWeight weight)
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
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            return format;
        }

        /// 时钟图标：圆 + 时针 + 分针
        void DrawClockGlyph(ID2D1DeviceContext* dc, const Rect& rect, ID2D1Brush* brush)
        {
            const float stroke = 1.2f;
            const D2D1_POINT_2F center{ rect.X + rect.Width * 0.5f, rect.Y + rect.Height * 0.5f };
            const float radius = std::min(rect.Width, rect.Height) * 0.5f - stroke * 0.5f;
            dc->DrawEllipse(D2D1::Ellipse(center, radius, radius), brush, stroke);

            dc->DrawLine(center, D2D1::Point2F(center.x, center.y - radius * 0.55f), brush, stroke);
            dc->DrawLine(center, D2D1::Point2F(center.x + radius * 0.42f, center.y), brush, stroke);
        }

        /// 12 小时制下把 0..23 映射成 1..12
        int ToDisplayHour(int hour) noexcept
        {
            const int value = hour % 12;
            return value == 0 ? 12 : value;
        }
    } // namespace

    //====================================================================
    // 浮层内容：时 / 分 / 上午下午三列选择器
    //====================================================================

    /// 列选择器：每列固定 5 行，当前值在正中间一行，上下循环。
    /// 只在 TimePicker.cpp 内使用，所以不放进头文件。
    class TimeColumns final : public Control
    {
    public:
        TimeColumns()
        {
            Background(PseudoClass::None, fluent::PickerFlyoutBackground);
            BorderColor(PseudoClass::None, fluent::PickerFlyoutBorderColor);
            BorderThickness(fluent::PickerFlyoutBorderThickness);
            CornerRadius(fluent::PickerFlyoutCornerRadius);
        }

        ~TimeColumns() override = default;

        /// 用户操作（点击 / 滚轮）选中的时间
        std::function<void(TimeOfDay)> TimeChanged;

        void Use24Hour(bool value)
        {
            if (m_use24Hour == value)
            {
                return;
            }
            m_use24Hour = value;
            InvalidateMeasure(); // 12 小时制多一列
            InvalidateRender();
        }

        void SetTime(TimeOfDay value)
        {
            if (m_time == value)
            {
                return;
            }
            m_time = value;
            InvalidateRender();
        }

        TimeOfDay GetTime() const noexcept { return m_time; }

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override
        {
            const int count = ColumnCount();
            float width = count * fluent::TimeColumnWidth + (count - 1) * fluent::TimeColumnGap;
            float height = fluent::TimeColumnVisibleItems * fluent::TimeColumnItemHeight;

            const Size availableSize = constraints.Available;
            if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
            {
                width = std::min(width, static_cast<float>(availableSize.Width));
            }
            if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
            {
                height = std::min(height, static_cast<float>(availableSize.Height));
            }
            return Size{ std::max(0.0f, width), std::max(0.0f, height) };
        }

        bool HasIntrinsicSize() const noexcept override { return true; }

        void RenderOverride() override
        {
            const Size content = ContentSize();
            if (content.Width <= 0.0f || content.Height <= 0.0f)
            {
                return;
            }

            D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
            if (!draw)
            {
                return;
            }

            const ColumnsLayout layout = ComputeLayout(content);
            if (!layout.valid)
            {
                return;
            }

            const auto normalFormat = MakeCenteredFormat(fluent::PickerFontSize, gui::FontWeight::Normal);
            const auto selectedFormat = MakeCenteredFormat(fluent::PickerFontSize, gui::FontWeight::SemiBold);

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), brush.GetAddressOf());
            if (!brush)
            {
                return;
            }

            const bool enabled = IsEnabled();
            const int centerRow = kVisibleItems / 2;

            for (int column = 0; column < layout.count; ++column)
            {
                const Rect columnRect = ColumnRect(layout, column);
                const int selected = SelectedIndex(column);
                const int itemCount = ItemCount(column);

                for (int row = 0; row < kVisibleItems; ++row)
                {
                    const int offset = row - centerRow;
                    const int index = WrapIndex(selected + offset, itemCount);
                    const Rect rowRect{ columnRect.X, columnRect.Y + row * layout.itemHeight,
                        columnRect.Width, layout.itemHeight };

                    const bool isCenter = offset == 0;
                    const bool isHovered = enabled && m_hoverColumn == column && m_hoverRow == row;
                    const bool isPressed = enabled && m_pressedColumn == column && m_pressedRow == row;

                    if (isCenter || isPressed || isHovered)
                    {
                        Color fill = isCenter ? fluent::TimeColumnItemFill : fluent::TimeColumnItemFillPointerOver;
                        if (isPressed)
                        {
                            fill = fluent::TimeColumnItemFillPressed;
                        }
                        brush->SetColor(Colors::ToD2DColor(fill));
                        const D2D1_ROUNDED_RECT band{ ToD2DRect(rowRect),
                            fluent::TimeColumnItemCornerRadius, fluent::TimeColumnItemCornerRadius };
                        draw->FillRoundedRectangle(band, brush.Get());
                    }

                    Color textColor = fluent::TimeColumnForegroundTertiary;
                    if (isCenter)
                    {
                        textColor = enabled
                            ? fluent::TimeColumnForeground : fluent::TimeColumnForegroundDisabled;
                    }
                    else if (std::abs(offset) == 1)
                    {
                        textColor = enabled
                            ? fluent::TimeColumnForegroundSecondary : fluent::TimeColumnForegroundDisabled;
                    }
                    else if (!enabled)
                    {
                        textColor = fluent::TimeColumnForegroundDisabled;
                    }

                    brush->SetColor(Colors::ToD2DColor(textColor));
                    const std::wstring text = ItemText(column, index);
                    IDWriteTextFormat* format = isCenter ? selectedFormat.Get() : normalFormat.Get();
                    if (format && !text.empty())
                    {
                        draw->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format,
                            ToD2DRect(rowRect), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                    }
                }
            }
        }

        void OnPseudoClassChanged(PseudoClass, bool) override
        {
            if (!IsEnabled())
            {
                m_hoverColumn = -1;
                m_hoverRow = -1;
                m_pressedColumn = -1;
                m_pressedRow = -1;
            }
            InvalidateRender();
        }

        void OnPointerPressed(PointerArgs& args) override
        {
            int column = -1;
            int row = -1;
            if (!CellAt(args.Position, column, row))
            {
                return;
            }
            m_pressedColumn = column;
            m_pressedRow = row;
            m_hoverColumn = column;
            m_hoverRow = row;
            SetPseudoClass(PseudoClass::Pressed, true);
            InvalidateRender();
        }

        void OnPointerMoved(PointerArgs& args) override
        {
            Control::OnPointerMoved(args); // 维护 PointerOver

            int column = -1;
            int row = -1;
            CellAt(args.Position, column, row);
            if (column != m_hoverColumn || row != m_hoverRow)
            {
                m_hoverColumn = column;
                m_hoverRow = row;
                InvalidateRender();
            }
        }

        void OnPointerReleased(PointerArgs& args) override
        {
            int column = -1;
            int row = -1;
            CellAt(args.Position, column, row);

            const int pressedColumn = m_pressedColumn;
            const int pressedRow = m_pressedRow;
            m_pressedColumn = -1;
            m_pressedRow = -1;
            m_hoverColumn = column;
            m_hoverRow = row;

            SetPseudoClass(PseudoClass::Pressed, false);
            Control::OnPointerMoved(args); // 抬起后若仍在控件内，保持 hover

            // 只有「按下 → 在同一行上抬起」才生效
            if (!args.IsCanceled && column == pressedColumn && row == pressedRow && column >= 0)
            {
                PickOffset(column, row - kVisibleItems / 2);
            }
            InvalidateRender();
        }

        void OnPointerWheel(PointerWheelArgs& args) override
        {
            const Size content = ContentSize();
            const ColumnsLayout layout = ComputeLayout(content);
            if (!layout.valid)
            {
                return;
            }

            const float x = static_cast<float>(args.Position.X) - m_contentBounds.X;
            const float y = static_cast<float>(args.Position.Y) - m_contentBounds.Y;
            for (int column = 0; column < layout.count; ++column)
            {
                const Rect rect = ColumnRect(layout, column);
                if (x >= rect.X && x < rect.X + rect.Width && y >= rect.Y && y < rect.Y + rect.Height)
                {
                    // 滚轮向上 = 上一项
                    PickOffset(column, args.Delta > 0 ? -1 : 1);
                    args.Handled = true;
                    return;
                }
            }
        }

    private:
        static constexpr int kVisibleItems = fluent::TimeColumnVisibleItems;

        struct ColumnsLayout
        {
            float left = 0.0f;
            float top = 0.0f;
            float columnWidth = 0.0f;
            float itemHeight = 0.0f;
            int count = 0;
            bool valid = false;
        };

        int ColumnCount() const noexcept { return m_use24Hour ? 2 : 3; }

        int ItemCount(int column) const noexcept
        {
            switch (column)
            {
            case 0: return m_use24Hour ? 24 : 12;
            case 1: return 60;
            default: return 2;
            }
        }

        int SelectedIndex(int column) const noexcept
        {
            switch (column)
            {
            case 0:
                return m_use24Hour ? m_time.Hour : (m_time.Hour % 12);
            case 1:
                return m_time.Minute;
            default:
                return m_time.Hour < 12 ? 0 : 1;
            }
        }

        /// 循环取模，保证结果落在 [0, count)
        static int WrapIndex(int index, int count) noexcept
        {
            if (count <= 0)
            {
                return 0;
            }
            const int result = index % count;
            return result < 0 ? result + count : result;
        }

        std::wstring ItemText(int column, int index) const
        {
            wchar_t buffer[16]{};
            switch (column)
            {
            case 0:
                if (m_use24Hour)
                {
                    swprintf_s(buffer, L"%02d", index);
                }
                else
                {
                    // 12 小时制：index 0 是 12 点，其余与 24 小时制的 0..11 段一致
                    swprintf_s(buffer, L"%d", index == 0 ? 12 : index);
                }
                return buffer;
            case 1:
                swprintf_s(buffer, L"%02d", index);
                return buffer;
            default:
                return index == 0 ? L"上午" : L"下午";
            }
        }

        ColumnsLayout ComputeLayout(Size content) const
        {
            ColumnsLayout layout{};
            layout.count = ColumnCount();
            layout.itemHeight = std::min(fluent::TimeColumnItemHeight,
                content.Height / static_cast<float>(kVisibleItems));
            if (layout.itemHeight <= 0.0f)
            {
                return layout;
            }

            const float totalGap = (layout.count - 1) * fluent::TimeColumnGap;
            layout.columnWidth = std::min(fluent::TimeColumnWidth,
                (content.Width - totalGap) / static_cast<float>(layout.count));
            if (layout.columnWidth <= 0.0f)
            {
                return layout;
            }

            const float totalWidth = layout.columnWidth * static_cast<float>(layout.count) + totalGap;
            const float totalHeight = layout.itemHeight * static_cast<float>(kVisibleItems);
            layout.left = (content.Width - totalWidth) * 0.5f;
            layout.top = (content.Height - totalHeight) * 0.5f;
            layout.valid = true;
            return layout;
        }

        static Rect ColumnRect(const ColumnsLayout& layout, int column)
        {
            return Rect{ layout.left + column * (layout.columnWidth + fluent::TimeColumnGap),
                layout.top, layout.columnWidth,
                layout.itemHeight * static_cast<float>(kVisibleItems) };
        }

        /// 本地坐标 → 列 / 行；不在任何列上时返回 false
        bool CellAt(Point pointLocal, int& column, int& row) const
        {
            column = -1;
            row = -1;

            const Size content = ContentSize();
            const ColumnsLayout layout = ComputeLayout(content);
            if (!layout.valid)
            {
                return false;
            }

            const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
            const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;
            const float bottom = layout.top + layout.itemHeight * static_cast<float>(kVisibleItems);
            if (y < layout.top || y >= bottom)
            {
                return false;
            }

            for (int index = 0; index < layout.count; ++index)
            {
                const Rect rect = ColumnRect(layout, index);
                if (x >= rect.X && x < rect.X + rect.Width)
                {
                    column = index;
                    row = std::clamp(static_cast<int>((y - layout.top) / layout.itemHeight),
                        0, kVisibleItems - 1);
                    return true;
                }
            }
            return false;
        }

        /// 把当前列的中心值移动 offset 项（offset 为 0 时不变）
        void PickOffset(int column, int offset)
        {
            if (column < 0 || offset == 0)
            {
                return;
            }

            const int itemCount = ItemCount(column);
            const int index = WrapIndex(SelectedIndex(column) + offset, itemCount);
            SetColumnIndex(column, index);
        }

        void SetColumnIndex(int column, int index)
        {
            TimeOfDay next = m_time;
            switch (column)
            {
            case 0:
                if (m_use24Hour)
                {
                    next.Hour = index;
                }
                else
                {
                    next.Hour = (index % 12) + (m_time.Hour >= 12 ? 12 : 0);
                }
                break;
            case 1:
                next.Minute = index;
                break;
            default:
                next.Hour = (m_time.Hour % 12) + (index == 1 ? 12 : 0);
                break;
            }

            if (next == m_time)
            {
                return;
            }
            m_time = next;
            InvalidateRender();

            if (TimeChanged)
            {
                TimeChanged(m_time);
            }
        }

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        TimeOfDay m_time{};
        bool m_use24Hour = true;

        int m_hoverColumn = -1;
        int m_hoverRow = -1;
        int m_pressedColumn = -1;
        int m_pressedRow = -1;
    };

    //====================================================================
    // 依赖属性
    //====================================================================

    const DependencyProperty& TimePicker::TimeProperty()
    {
        static const auto p = DependencyProperty::Register<std::optional<TimeOfDay>, TimePicker>(
            L"Time",
            std::optional<TimeOfDay>{},
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&)
            {
                auto& picker = static_cast<TimePicker&>(d);
                picker.UpdateText();
                picker.InvalidateMeasure(); // 文本宽度变化会改变自动尺寸下的期望宽度
                picker.InvalidateRender();
                if (picker.m_columns)
                {
                    static_cast<TimeColumns*>(picker.m_columns.get())
                        ->SetTime(picker.Time().value_or(TimeOfDay{}));
                }
                picker.m_timeChanged(picker.Time());
            });
        return p;
    }

    //====================================================================
    // 构造 / 析构
    //====================================================================

    TimePicker::TimePicker()
    {
        MinWidth(DimensionValue::Point(fluent::PickerMinWidth));
        MinHeight(DimensionValue::Point(fluent::PickerHeight));
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ControlCornerRadius);
        ApplyTypeDefaultStyle(fluent::PickerStyle());
        m_placeholderText = L"选择时间";
        UpdateText();
    }

    void TimePicker::ApplyThemeDefaults()
    {
        // 主题切换：输入框四态配色取当前主题值，写入默认值层
        ApplyTypeDefaultStyle(fluent::PickerStyle());
    }

    TimePicker::~TimePicker()
    {
        // 浮层里的列选择器持有指向本控件的回调：销毁前先关闭浮层释放内容
        if (m_popup)
        {
            m_popup->Close();
        }
    }

    //====================================================================
    // 时间
    //====================================================================

    void TimePicker::Time(std::optional<TimeOfDay> value)
    {
        SetValue(TimeProperty(), value);
    }

    std::optional<TimeOfDay> TimePicker::Time() const
    {
        return GetValue<std::optional<TimeOfDay>>(TimeProperty());
    }

    void TimePicker::PlaceholderText(std::wstring text)
    {
        if (text == m_placeholderText)
        {
            return;
        }
        m_placeholderText = std::move(text);
        UpdateText();
        InvalidateMeasure();
        InvalidateRender();
    }

    void TimePicker::Use24Hour(bool value)
    {
        if (m_use24Hour == value)
        {
            return;
        }
        m_use24Hour = value;
        UpdateText();
        InvalidateMeasure();
        InvalidateRender();
        if (m_columns)
        {
            static_cast<TimeColumns*>(m_columns.get())->Use24Hour(value);
        }
    }

    winrt::event_token TimePicker::TimeChanged(winrt::delegate<std::optional<TimeOfDay>> e)
    {
        return m_timeChanged.add(std::move(e));
    }

    void TimePicker::TimeChanged(winrt::event_token token)
    {
        m_timeChanged.remove(token);
    }

    void TimePicker::UpdateText()
    {
        const std::optional<TimeOfDay> value = Time();
        std::wstring text = m_placeholderText;
        if (value.has_value())
        {
            if (m_use24Hour)
            {
                text = value->ToString();
            }
            else
            {
                wchar_t buffer[32]{};
                swprintf_s(buffer, L"%s %d:%02d", value->Hour < 12 ? L"上午" : L"下午",
                    ToDisplayHour(value->Hour), value->Minute);
                text = buffer;
            }
        }

        if (text == m_text && m_layout)
        {
            return;
        }
        m_text = text;
        m_layout = D2D::MakeTextLayout(m_text, fluent::PickerFontSize);
        if (m_layout)
        {
            m_layout->SetFontSize(fluent::PickerFontSize, { 0, UINT32_MAX });
            m_layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }

    //====================================================================
    // 浮层
    //====================================================================

    void TimePicker::EnsurePopup()
    {
        if (m_popup)
        {
            return;
        }

        auto columns = std::make_shared<TimeColumns>();
        columns->Use24Hour(m_use24Hour);
        columns->SetTime(Time().value_or(TimeOfDay{}));

        std::weak_ptr<TimePicker> weak = std::static_pointer_cast<TimePicker>(weak_from_this().lock());
        columns->TimeChanged = [weak](TimeOfDay value)
        {
            if (auto self = weak.lock())
            {
                self->ApplyTimeFromFlyout(value);
            }
        };

        auto popup = std::make_shared<Popup>();
        popup->Placement(PopupPlacement::Bottom);
        popup->Offset(0.0f, fluent::PickerFlyoutGap);
        popup->Content(columns);

        m_columns = std::move(columns);
        m_popup = std::move(popup);
    }

    void TimePicker::ApplyTimeFromFlyout(TimeOfDay value)
    {
        Time(value);
    }

    void TimePicker::Open()
    {
        if (!IsEnabled())
        {
            return;
        }
        EnsurePopup();
        if (!m_popup || !m_columns)
        {
            return;
        }

        auto* columns = static_cast<TimeColumns*>(m_columns.get());
        columns->Use24Hour(m_use24Hour);
        columns->SetTime(Time().value_or(TimeOfDay{}));
        m_popup->Open(*this);
    }

    void TimePicker::Close()
    {
        if (m_popup)
        {
            m_popup->Close();
        }
    }

    bool TimePicker::IsOpen() const
    {
        return m_popup && m_popup->IsOpen();
    }

    //====================================================================
    // Measure
    //====================================================================

    Size TimePicker::MeasureOverride(const MeasureConstraints& constraints)
    {
        UpdateText();

        float textWidth = 0.0f;
        float textHeight = 0.0f;
        if (m_layout)
        {
            DWRITE_TEXT_METRICS metrics{};
            m_layout->GetMetrics(&metrics);
            textWidth = std::ceil(metrics.width);
            textHeight = std::ceil(metrics.height);
        }
        else
        {
            textWidth = static_cast<float>(m_text.size()) * 8.0f;
            textHeight = 18.0f;
        }

        const float chrome = fluent::PickerTextInset * 2.0f
            + fluent::PickerGlyphSize + fluent::PickerGlyphGap;
        float width = std::max(fluent::PickerMinWidth, textWidth + chrome);
        float height = std::max(fluent::PickerHeight, textHeight + fluent::PickerTextPaddingY * 2.0f);

        const Size availableSize = constraints.Available;
        if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
        {
            width = std::min(width, static_cast<float>(availableSize.Width));
        }
        if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
        {
            height = std::min(height, static_cast<float>(availableSize.Height));
        }

        return Size{ std::max(0.0f, width), std::max(0.0f, height) };
    }

    //====================================================================
    // Render
    //====================================================================

    void TimePicker::RenderOverride()
    {
        const Size content = ContentSize();
        if (content.Width <= 0.0f || content.Height <= 0.0f)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
        if (!draw)
        {
            return;
        }

        UpdateText();

        const bool enabled = IsEnabled();
        const bool hasValue = Time().has_value();

        //==================== 文本 ====================

        const float glyph = fluent::PickerGlyphSize;
        const float textRight = std::max(0.0f, content.Width - fluent::PickerTextInset
            - glyph - fluent::PickerGlyphGap);

        if (m_layout)
        {
            DWRITE_TEXT_METRICS metrics{};
            m_layout->GetMetrics(&metrics);

            Color textColor = fluent::PickerForeground;
            if (!enabled)
            {
                textColor = fluent::PickerForegroundDisabled;
            }
            else if (!hasValue)
            {
                textColor = fluent::PickerPlaceholderForeground;
            }

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(textColor), textBrush.GetAddressOf());
            if (textBrush)
            {
                const float textY = (content.Height - metrics.height) * 0.5f;
                draw->PushAxisAlignedClip(
                    D2D1::RectF(0.0f, 0.0f, textRight, content.Height),
                    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                draw->DrawTextLayout(D2D1::Point2F(fluent::PickerTextInset, textY), m_layout.Get(),
                    textBrush.Get());
                draw->PopAxisAlignedClip();
            }
        }

        //==================== 时钟图标 ====================

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glyphBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(enabled
            ? fluent::PickerGlyphForeground : fluent::PickerGlyphForegroundDisabled),
            glyphBrush.GetAddressOf());
        if (glyphBrush)
        {
            const Rect glyphRect{ content.Width - fluent::PickerTextInset - glyph,
                (content.Height - glyph) * 0.5f, glyph, glyph };
            DrawClockGlyph(draw.Context(), glyphRect, glyphBrush.Get());
        }
    }

    void TimePicker::OnPseudoClassChanged(PseudoClass, bool)
    {
        // 禁用态下文本 / 图标颜色要跟着变，自绘内容需要重画
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void TimePicker::OnPointerPressed(PointerArgs& args)
    {
        (void)args;
        SetPseudoClass(PseudoClass::Pressed, true);
    }

    void TimePicker::OnPointerReleased(PointerArgs& args)
    {
        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args); // 抬起后若仍在控件内，保持 hover

        // 只有「在控件内按下 → 在控件内抬起」才展开浮层
        const bool inside = args.Position.X >= 0.0f && args.Position.Y >= 0.0f
            && args.Position.X < ActualWidth() && args.Position.Y < ActualHeight();
        if (!args.IsCanceled && inside)
        {
            Open();
        }
    }
} // namespace gui
