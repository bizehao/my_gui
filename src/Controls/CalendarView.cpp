#include "gui/Controls/CalendarView.h"

#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1.h>
#include <dwrite_3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace gui
{
    namespace
    {
        /// 星期表头：索引与 Date::WeekDay() 一致（0 = 周日）
        constexpr std::array<const wchar_t*, 7> kWeekdayLabels{ L"日", L"一", L"二", L"三", L"四", L"五", L"六" };

        /// 月份序号，用于比较两个年月（月份从 1 开始）
        constexpr int MonthIndex(int year, int month) noexcept
        {
            return year * 12 + (month - 1);
        }

        D2D1_RECT_F ToD2DRect(const Rect& rect)
        {
            return D2D1::RectF(rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height);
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

        /// 在 rect 内绘制文本（对齐方式由 format 决定）
        void DrawTextIn(ID2D1DeviceContext* dc, IDWriteTextFormat* format,
            const std::wstring& text, const Rect& rect, ID2D1Brush* brush)
        {
            if (!format || text.empty())
            {
                return;
            }
            dc->DrawText(text.c_str(), static_cast<UINT32>(text.size()), format,
                ToD2DRect(rect), brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        }

        /// 圆形按钮的左右箭头（chevron）
        void DrawChevron(ID2D1DeviceContext* dc, const Rect& rect, bool pointLeft,
            ID2D1Brush* brush, float stroke)
        {
            const float cx = rect.X + rect.Width * 0.5f;
            const float cy = rect.Y + rect.Height * 0.5f;
            const float arm = std::min(rect.Width, rect.Height) * 0.16f;
            const float dir = pointLeft ? 1.0f : -1.0f;
            const D2D1_POINT_2F top{ cx + arm * dir, cy - arm };
            const D2D1_POINT_2F middle{ cx - arm * dir, cy };
            const D2D1_POINT_2F bottom{ cx + arm * dir, cy + arm };
            dc->DrawLine(top, middle, brush, stroke);
            dc->DrawLine(middle, bottom, brush, stroke);
        }
    } // namespace

    //====================================================================
    // 依赖属性
    //====================================================================

    const DependencyProperty& CalendarView::SelectedDateProperty()
    {
        static const auto p = DependencyProperty::Register<std::optional<Date>, CalendarView>(
            L"SelectedDate",
            std::optional<Date>{},
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e)
            {
                auto& view = static_cast<CalendarView&>(d);
                const auto value = std::any_cast<std::optional<Date>>(e.NewValue);
                if (value.has_value() && value->IsValid())
                {
                    // 选中日期不在当前显示月时，显示月跟着跳过去
                    if (value->Year != view.m_year || value->Month != view.m_month)
                    {
                        view.m_year = value->Year;
                        view.m_month = value->Month;
                    }
                }
                view.InvalidateRender();
                view.m_selectedDateChanged(value);
            });
        return p;
    }

    //====================================================================
    // 构造 / 析构
    //====================================================================

    CalendarView::CalendarView()
    {
        // 默认显示本月
        const Date today = Date::Today();
        m_year = today.Year;
        m_month = today.Month;
    }

    CalendarView::~CalendarView() = default;

    //====================================================================
    // 选中日期 / 显示月份
    //====================================================================

    void CalendarView::SelectedDate(std::optional<Date> value)
    {
        SetValue(SelectedDateProperty(), value);
    }

    std::optional<Date> CalendarView::SelectedDate() const
    {
        return GetValue<std::optional<Date>>(SelectedDateProperty());
    }

    void CalendarView::MinDate(std::optional<Date> value) noexcept
    {
        if (m_minDate == value)
        {
            return;
        }
        m_minDate = value;
        InvalidateRender();
    }

    void CalendarView::MaxDate(std::optional<Date> value) noexcept
    {
        if (m_maxDate == value)
        {
            return;
        }
        m_maxDate = value;
        InvalidateRender();
    }

    void CalendarView::FirstDayOfWeek(int value) noexcept
    {
        const int next = std::clamp(value, 0, 6);
        if (next == m_firstDayOfWeek)
        {
            return;
        }
        m_firstDayOfWeek = next;
        InvalidateRender();
    }

    void CalendarView::DisplayedDate(Date value) noexcept
    {
        if (!value.IsValid() || (value.Year == m_year && value.Month == m_month))
        {
            return;
        }
        m_year = value.Year;
        m_month = value.Month;
        InvalidateRender();
    }

    winrt::event_token CalendarView::SelectedDateChanged(winrt::delegate<std::optional<Date>> e)
    {
        return m_selectedDateChanged.add(std::move(e));
    }

    void CalendarView::SelectedDateChanged(winrt::event_token token)
    {
        m_selectedDateChanged.remove(token);
    }

    //====================================================================
    // 布局辅助
    //====================================================================

    int CalendarView::LeadingBlanks() const noexcept
    {
        const int firstWeekday = Date{ m_year, m_month, 1 }.WeekDay();
        return (firstWeekday - m_firstDayOfWeek + 7) % 7;
    }

    bool CalendarView::IsDaySelectable(int day) const noexcept
    {
        const Date date = DayDate(day);
        if (!date.IsValid())
        {
            return false;
        }
        if (m_minDate.has_value() && date < *m_minDate)
        {
            return false;
        }
        if (m_maxDate.has_value() && *m_maxDate < date)
        {
            return false;
        }
        return true;
    }

    CalendarView::CalendarLayout CalendarView::ComputeLayout(Size content) const
    {
        CalendarLayout layout{};

        const float padding = fluent::CalendarPadding;
        const float availableWidth = content.Width - padding * 2.0f;
        const float availableHeight = content.Height - padding * 2.0f
            - fluent::CalendarHeaderHeight - fluent::CalendarWeekdayHeight;
        if (availableWidth <= 0.0f || availableHeight <= 0.0f)
        {
            return layout;
        }

        layout.cellWidth = std::min(fluent::CalendarCellWidth, availableWidth / 7.0f);
        layout.cellHeight = std::min(fluent::CalendarCellHeight, availableHeight / 6.0f);
        if (layout.cellWidth <= 0.0f || layout.cellHeight <= 0.0f)
        {
            return layout;
        }

        const float gridWidth = layout.cellWidth * 7.0f;
        layout.gridX = (content.Width - gridWidth) * 0.5f;
        layout.gridY = padding + fluent::CalendarHeaderHeight + fluent::CalendarWeekdayHeight;

        // 头部：左右两个方形按钮，标题占中间
        const float nav = std::min(fluent::CalendarNavButtonSize, fluent::CalendarHeaderHeight);
        layout.previous = Rect{ layout.gridX, padding, nav, fluent::CalendarHeaderHeight };
        layout.next = Rect{ layout.gridX + gridWidth - nav, padding, nav, fluent::CalendarHeaderHeight };
        layout.title = Rect{ layout.previous.X + nav, padding,
            std::max(0.0f, gridWidth - nav * 2.0f), fluent::CalendarHeaderHeight };
        layout.valid = true;
        return layout;
    }

    //====================================================================
    // 命中换算
    //====================================================================

    CalendarView::Part CalendarView::PartAt(Point pointLocal, int& day) const noexcept
    {
        day = 0;

        const Size content = ContentSize();
        const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
        const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;
        if (x < 0.0f || y < 0.0f || x >= content.Width || y >= content.Height)
        {
            return Part::None;
        }

        const CalendarLayout layout = ComputeLayout(content);
        if (!layout.valid)
        {
            return Part::None;
        }

        const auto contains = [](const Rect& rect, float px, float py)
        {
            return px >= rect.X && px < rect.X + rect.Width && py >= rect.Y && py < rect.Y + rect.Height;
        };

        if (contains(layout.previous, x, y))
        {
            // 已到 MinDate 所在月份：箭头不可点
            if (m_minDate.has_value()
                && MonthIndex(m_year, m_month) <= MonthIndex(m_minDate->Year, m_minDate->Month))
            {
                return Part::None;
            }
            return Part::PrevMonth;
        }
        if (contains(layout.next, x, y))
        {
            if (m_maxDate.has_value()
                && MonthIndex(m_year, m_month) >= MonthIndex(m_maxDate->Year, m_maxDate->Month))
            {
                return Part::None;
            }
            return Part::NextMonth;
        }

        const float gridRight = layout.gridX + layout.cellWidth * 7.0f;
        const float gridBottom = layout.gridY + layout.cellHeight * 6.0f;
        if (x < layout.gridX || x >= gridRight || y < layout.gridY || y >= gridBottom)
        {
            return Part::None;
        }

        const int column = static_cast<int>((x - layout.gridX) / layout.cellWidth);
        const int row = static_cast<int>((y - layout.gridY) / layout.cellHeight);
        const int candidate = row * 7 + column - LeadingBlanks() + 1;
        const int daysInMonth = Date{ m_year, m_month, 1 }.DaysInMonth();
        if (candidate < 1 || candidate > daysInMonth)
        {
            return Part::None;
        }
        day = candidate;
        return Part::Day;
    }

    void CalendarView::ShiftMonth(int delta)
    {
        const Date next = Date{ m_year, m_month, 1 }.AddMonths(delta);
        if (m_minDate.has_value()
            && MonthIndex(next.Year, next.Month) < MonthIndex(m_minDate->Year, m_minDate->Month))
        {
            return;
        }
        if (m_maxDate.has_value()
            && MonthIndex(next.Year, next.Month) > MonthIndex(m_maxDate->Year, m_maxDate->Month))
        {
            return;
        }

        m_year = next.Year;
        m_month = next.Month;
        InvalidateRender();
    }

    void CalendarView::SelectDay(int day)
    {
        if (day < 1 || !IsDaySelectable(day))
        {
            return;
        }
        SelectedDate(DayDate(day));
    }

    //====================================================================
    // Measure
    //====================================================================

    Size CalendarView::MeasureOverride(const MeasureConstraints& constraints)
    {
        const float width = fluent::CalendarPadding * 2.0f + fluent::CalendarCellWidth * 7.0f;
        const float height = fluent::CalendarPadding * 2.0f + fluent::CalendarHeaderHeight
            + fluent::CalendarWeekdayHeight + fluent::CalendarCellHeight * 6.0f;

        float resultWidth = width;
        float resultHeight = height;

        const Size availableSize = constraints.Available;
        if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
        {
            resultWidth = std::min(resultWidth, static_cast<float>(availableSize.Width));
        }
        if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
        {
            resultHeight = std::min(resultHeight, static_cast<float>(availableSize.Height));
        }

        return Size{ std::max(0.0f, resultWidth), std::max(0.0f, resultHeight) };
    }

    //====================================================================
    // Render
    //====================================================================

    void CalendarView::RenderOverride()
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

        const CalendarLayout layout = ComputeLayout(content);
        if (!layout.valid)
        {
            return;
        }

        const bool enabled = IsEnabled();

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::TextFillColorPrimary), brush.GetAddressOf());
        if (!brush)
        {
            return;
        }

        //==================== 年月标题 ====================

        auto titleFormat = MakeTextFormat(fluent::CalendarHeaderFontSize,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, gui::FontWeight::SemiBold);
        {
            wchar_t buffer[32]{};
            swprintf_s(buffer, L"%d年%d月", m_year, m_month);
            brush->SetColor(Colors::ToD2DColor(enabled
                ? fluent::CalendarHeaderForeground : fluent::CalendarHeaderForegroundDisabled));
            DrawTextIn(draw.Context(), titleFormat.Get(), buffer, layout.title, brush.Get());
        }

        //==================== 星期表头 ====================

        auto weekdayFormat = MakeTextFormat(fluent::CalendarFontSize,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        brush->SetColor(Colors::ToD2DColor(fluent::CalendarWeekdayForeground));
        for (int column = 0; column < 7; ++column)
        {
            const int label = (m_firstDayOfWeek + column) % 7;
            const Rect cell{ layout.gridX + column * layout.cellWidth,
                layout.gridY - fluent::CalendarWeekdayHeight,
                layout.cellWidth, fluent::CalendarWeekdayHeight };
            DrawTextIn(draw.Context(), weekdayFormat.Get(), kWeekdayLabels[label], cell, brush.Get());
        }

        //==================== 左右翻月按钮 ====================

        const auto drawNav = [&](const Rect& rect, bool pointLeft, bool interactive)
        {
            const Part part = pointLeft ? Part::PrevMonth : Part::NextMonth;
            const float radius = std::min(rect.Width, rect.Height) * 0.5f;
            const D2D1_ELLIPSE circle{ D2D1::Point2F(rect.X + rect.Width * 0.5f, rect.Y + rect.Height * 0.5f),
                radius, radius };

            if (interactive && m_pressedPart == part)
            {
                brush->SetColor(Colors::ToD2DColor(fluent::CalendarNavFillPressed));
                draw->FillEllipse(circle, brush.Get());
            }
            else if (interactive && m_hoverPart == part)
            {
                brush->SetColor(Colors::ToD2DColor(fluent::CalendarNavFillPointerOver));
                draw->FillEllipse(circle, brush.Get());
            }

            brush->SetColor(Colors::ToD2DColor(interactive
                ? fluent::CalendarNavForeground : fluent::CalendarNavForegroundDisabled));
            DrawChevron(draw.Context(), rect, pointLeft, brush.Get(), fluent::CalendarNavGlyphStroke);
        };

        const bool prevEnabled = enabled && (!m_minDate.has_value()
            || MonthIndex(m_year, m_month) > MonthIndex(m_minDate->Year, m_minDate->Month));
        const bool nextEnabled = enabled && (!m_maxDate.has_value()
            || MonthIndex(m_year, m_month) < MonthIndex(m_maxDate->Year, m_maxDate->Month));
        drawNav(layout.previous, true, prevEnabled);
        drawNav(layout.next, false, nextEnabled);

        //==================== 日期格 ====================

        auto dayFormat = MakeTextFormat(fluent::CalendarFontSize,
            DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        const std::optional<Date> selected = SelectedDate();
        const Date today = Date::Today();
        const int daysInMonth = Date{ m_year, m_month, 1 }.DaysInMonth();
        const int leading = LeadingBlanks();
        // 相邻月份的补位日期只做展示（灰字、不可选），与 WinUI 的月历一致
        const int daysInPrevMonth = Date{ m_year, m_month, 1 }.AddMonths(-1).DaysInMonth();
        const int daysInNextMonth = Date{ m_year, m_month, 1 }.AddMonths(1).DaysInMonth();
        const float circleRadius = fluent::CalendarDayCircleDiameter * 0.5f;

        for (int row = 0; row < 6; ++row)
        {
            for (int column = 0; column < 7; ++column)
            {
                const int day = row * 7 + column - leading + 1;
                int label = 0;
                bool currentMonth = false;
                if (day >= 1 && day <= daysInMonth)
                {
                    label = day;
                    currentMonth = true;
                }
                else if (day < 1)
                {
                    label = daysInPrevMonth + day; // 上月补位
                    if (label < 1)
                    {
                        continue;
                    }
                }
                else
                {
                    label = day - daysInMonth; // 下月补位
                    if (label > daysInNextMonth)
                    {
                        continue;
                    }
                }

                const Rect cell{ layout.gridX + column * layout.cellWidth,
                    layout.gridY + row * layout.cellHeight,
                    layout.cellWidth, layout.cellHeight };
                if (cell.Width <= 0.0f || cell.Height <= 0.0f)
                {
                    continue;
                }

                const D2D1_ROUNDED_RECT cellFill{ ToD2DRect(cell),
                    fluent::CalendarDayCornerRadius, fluent::CalendarDayCornerRadius };
                const D2D1_ELLIPSE circle{ D2D1::Point2F(
                    cell.X + cell.Width * 0.5f, cell.Y + cell.Height * 0.5f), circleRadius, circleRadius };

                const bool isSelected = currentMonth && selected.has_value()
                    && selected->Year == m_year && selected->Month == m_month && selected->Day == day;
                const bool isToday = currentMonth && today.Year == m_year && today.Month == m_month
                    && today.Day == day;
                const bool isHovered = currentMonth && enabled && m_hoverPart == Part::Day && m_hoverDay == day;
                const bool isPressed = currentMonth && enabled && m_pressedPart == Part::Day && m_pressedDay == day;
                const bool selectable = currentMonth && enabled && IsDaySelectable(day);

                // 悬停 / 按下的整格圆角底，选中态改用强调色圆形
                if (isPressed && selectable)
                {
                    brush->SetColor(Colors::ToD2DColor(fluent::CalendarDayFillPressed));
                    draw->FillRoundedRectangle(cellFill, brush.Get());
                }
                else if (isHovered && selectable)
                {
                    brush->SetColor(Colors::ToD2DColor(fluent::CalendarDayFillPointerOver));
                    draw->FillRoundedRectangle(cellFill, brush.Get());
                }

                if (isSelected)
                {
                    brush->SetColor(Colors::ToD2DColor(enabled
                        ? fluent::CalendarDayFillSelected : fluent::CalendarDayFillSelectedDisabled));
                    draw->FillEllipse(circle, brush.Get());
                }
                else if (isToday)
                {
                    // 今天：未选中时用 1px 强调色圆圈标出
                    brush->SetColor(Colors::ToD2DColor(enabled
                        ? fluent::CalendarTodayStroke : fluent::CalendarTodayStrokeDisabled));
                    draw->DrawEllipse(circle, brush.Get(), fluent::CalendarTodayStrokeThickness);
                }

                Color textColor = fluent::CalendarDayForeground;
                if (!currentMonth)
                {
                    textColor = fluent::CalendarDayForegroundOutside;
                }
                else if (isSelected)
                {
                    textColor = enabled
                        ? fluent::CalendarDayForegroundSelected : fluent::CalendarDayForegroundDisabled;
                }
                else if (!selectable)
                {
                    textColor = fluent::CalendarDayForegroundDisabled;
                }
                brush->SetColor(Colors::ToD2DColor(textColor));
                DrawTextIn(draw.Context(), dayFormat.Get(), std::to_wstring(label), cell, brush.Get());
            }
        }
    }

    void CalendarView::OnPseudoClassChanged(PseudoClass, bool)
    {
        // 禁用后不能再保留日期格 / 箭头的悬停按下反馈
        if (!IsEnabled())
        {
            m_hoverPart = Part::None;
            m_hoverDay = 0;
            m_pressedPart = Part::None;
            m_pressedDay = 0;
        }
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void CalendarView::OnPointerPressed(PointerArgs& args)
    {
        int day = 0;
        const Part part = PartAt(args.Position, day);

        m_pressedPart = part;
        m_pressedDay = day;
        m_hoverPart = part;
        m_hoverDay = day;
        SetPseudoClass(PseudoClass::Pressed, part != Part::None);
        InvalidateRender();
    }

    void CalendarView::OnPointerMoved(PointerArgs& args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver

        int day = 0;
        const Part part = PartAt(args.Position, day);
        if (part != m_hoverPart || day != m_hoverDay)
        {
            m_hoverPart = part;
            m_hoverDay = day;
            InvalidateRender();
        }
    }

    void CalendarView::OnPointerReleased(PointerArgs& args)
    {
        int day = 0;
        const Part released = PartAt(args.Position, day);
        const Part pressed = m_pressedPart;
        const int pressedDay = m_pressedDay;

        m_pressedPart = Part::None;
        m_pressedDay = 0;
        m_hoverPart = released;
        m_hoverDay = day;

        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args); // 抬起后若仍在控件内，保持 hover

        // 只有「按下 → 在同一目标上抬起」才生效
        if (!args.IsCanceled && released == pressed && released != Part::None)
        {
            switch (released)
            {
            case Part::PrevMonth:
                ShiftMonth(-1);
                break;
            case Part::NextMonth:
                ShiftMonth(1);
                break;
            case Part::Day:
                if (day == pressedDay)
                {
                    SelectDay(day);
                }
                break;
            default:
                break;
            }
        }

        InvalidateRender();
    }
} // namespace gui
