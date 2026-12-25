#include "gui/Controls/DatePicker.h"

#include "gui/Controls/CalendarView.h"
#include "gui/Controls/Popup.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1.h>

#include <algorithm>
#include <cmath>

namespace gui
{
    namespace
    {
        D2D1_RECT_F ToD2DRect(float left, float top, float right, float bottom)
        {
            return D2D1::RectF(left, top, right, bottom);
        }

        /// 日历图标：外框 + 头部分隔线 + 两个挂环
        void DrawCalendarGlyph(ID2D1DeviceContext* dc, const Rect& rect, ID2D1Brush* brush)
        {
            const float stroke = 1.2f;
            const float left = rect.X;
            const float right = rect.X + rect.Width;
            const float top = rect.Y + rect.Height * 0.16f;
            const float bottom = rect.Y + rect.Height;

            const D2D1_ROUNDED_RECT frame{
                D2D1::RectF(left, top, right, bottom), 2.0f, 2.0f };
            dc->DrawRoundedRectangle(frame, brush, stroke);

            const float headLine = rect.Y + rect.Height * 0.42f;
            dc->DrawLine(D2D1::Point2F(left, headLine), D2D1::Point2F(right, headLine), brush, stroke);

            const float tabTop = rect.Y;
            const float tabBottom = top + rect.Height * 0.10f;
            dc->DrawLine(D2D1::Point2F(left + rect.Width * 0.3f, tabTop),
                D2D1::Point2F(left + rect.Width * 0.3f, tabBottom), brush, stroke + 0.2f);
            dc->DrawLine(D2D1::Point2F(left + rect.Width * 0.7f, tabTop),
                D2D1::Point2F(left + rect.Width * 0.7f, tabBottom), brush, stroke + 0.2f);
        }
    } // namespace

    //====================================================================
    // 依赖属性
    //====================================================================

    const DependencyProperty& DatePicker::DateProperty()
    {
        static const auto p = DependencyProperty::Register<std::optional<gui::Date>, DatePicker>(
            L"Date",
            std::optional<gui::Date>{},
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&)
            {
                auto& picker = static_cast<DatePicker&>(d);
                picker.UpdateText();
                picker.InvalidateMeasure(); // 文本宽度变化会改变自动尺寸下的期望宽度
                picker.InvalidateRender();
                picker.m_dateChanged(picker.Date());
            });
        return p;
    }

    //====================================================================
    // 构造 / 析构
    //====================================================================

    DatePicker::DatePicker()
    {
        MinWidth(DimensionValue::Point(fluent::PickerMinWidth));
        MinHeight(DimensionValue::Point(fluent::PickerHeight));
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ControlCornerRadius);
        ApplyTypeDefaultStyle(fluent::PickerStyle());
        m_placeholderText = L"选择日期";
        UpdateText();
    }

    void DatePicker::ApplyThemeDefaults()
    {
        // 主题切换：输入框四态配色取当前主题值，写入默认值层
        ApplyTypeDefaultStyle(fluent::PickerStyle());
    }

    DatePicker::~DatePicker()
    {
        // 浮层里的月历持有指向本控件的回调：先退订再关闭，避免销毁后仍被回调
        if (m_calendar)
        {
            m_calendar->SelectedDateChanged(m_calendarToken);
        }
        if (m_popup)
        {
            m_popup->Close();
        }
    }

    //====================================================================
    // 日期
    //====================================================================

    void DatePicker::Date(std::optional<gui::Date> value)
    {
        SetValue(DateProperty(), value);
    }

    std::optional<gui::Date> DatePicker::Date() const
    {
        return GetValue<std::optional<gui::Date>>(DateProperty());
    }

    void DatePicker::PlaceholderText(std::wstring text)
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

    void DatePicker::MinDate(std::optional<gui::Date> value) noexcept
    {
        m_minDate = value;
        if (m_calendar)
        {
            m_calendar->MinDate(value);
        }
    }

    void DatePicker::MaxDate(std::optional<gui::Date> value) noexcept
    {
        m_maxDate = value;
        if (m_calendar)
        {
            m_calendar->MaxDate(value);
        }
    }

    winrt::event_token DatePicker::DateChanged(winrt::delegate<std::optional<gui::Date>> e)
    {
        return m_dateChanged.add(std::move(e));
    }

    void DatePicker::DateChanged(winrt::event_token token)
    {
        m_dateChanged.remove(token);
    }

    void DatePicker::UpdateText()
    {
        const std::optional<gui::Date> value = Date();
        const std::wstring text = value.has_value() ? value->ToString() : m_placeholderText;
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

    void DatePicker::EnsurePopup()
    {
        if (m_popup)
        {
            return;
        }

        auto calendar = std::make_shared<CalendarView>();
        // 浮层外观沿用 Flyout 通用资源：浅色底 + 1px 浮层描边 + 8 圆角
        calendar->Background(PseudoClass::None, fluent::PickerFlyoutBackground);
        calendar->BorderColor(PseudoClass::None, fluent::PickerFlyoutBorderColor);
        calendar->BorderThickness(fluent::PickerFlyoutBorderThickness);
        calendar->CornerRadius(fluent::CalendarFlyoutCornerRadius);
        calendar->MinDate(m_minDate);
        calendar->MaxDate(m_maxDate);

        std::weak_ptr<DatePicker> weak = std::static_pointer_cast<DatePicker>(weak_from_this().lock());
        m_calendarToken = calendar->SelectedDateChanged([weak](std::optional<gui::Date> value)
        {
            auto self = weak.lock();
            if (!self || self->m_syncingCalendar)
            {
                return;
            }
            self->Date(value);
            self->Close(); // 月历选中后收起浮层
        });

        auto popup = std::make_shared<Popup>();
        popup->Placement(PopupPlacement::Bottom);
        popup->Offset(0.0f, fluent::PickerFlyoutGap);
        popup->Content(calendar);

        m_calendar = std::move(calendar);
        m_popup = std::move(popup);
    }

    void DatePicker::Open()
    {
        if (!IsEnabled())
        {
            return;
        }
        EnsurePopup();
        if (!m_popup || !m_calendar)
        {
            return;
        }

        // 打开前把范围与当前值同步给月历；期间月历回传的变更要忽略
        m_syncingCalendar = true;
        m_calendar->MinDate(m_minDate);
        m_calendar->MaxDate(m_maxDate);
        m_calendar->SelectedDate(Date());
        if (const auto value = Date())
        {
            m_calendar->DisplayedDate(*value);
        }
        m_syncingCalendar = false;

        m_popup->Open(*this);
    }

    void DatePicker::Close()
    {
        if (m_popup)
        {
            m_popup->Close();
        }
    }

    bool DatePicker::IsOpen() const
    {
        return m_popup && m_popup->IsOpen();
    }

    //====================================================================
    // Measure
    //====================================================================

    Size DatePicker::MeasureOverride(const MeasureConstraints& constraints)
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
            // 回退估算：按半角字符宽 8px、行高 18px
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

    void DatePicker::RenderOverride()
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
        const bool hasValue = Date().has_value();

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
                    ToD2DRect(0.0f, 0.0f, textRight, content.Height),
                    D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                draw->DrawTextLayout(D2D1::Point2F(fluent::PickerTextInset, textY), m_layout.Get(),
                    textBrush.Get());
                draw->PopAxisAlignedClip();
            }
        }

        //==================== 日历图标 ====================

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glyphBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(enabled
            ? fluent::PickerGlyphForeground : fluent::PickerGlyphForegroundDisabled),
            glyphBrush.GetAddressOf());
        if (glyphBrush)
        {
            const Rect glyphRect{ content.Width - fluent::PickerTextInset - glyph,
                (content.Height - glyph) * 0.5f, glyph, glyph };
            DrawCalendarGlyph(draw.Context(), glyphRect, glyphBrush.Get());
        }
    }

    void DatePicker::OnPseudoClassChanged(PseudoClass, bool)
    {
        // 禁用态下文本 / 图标颜色要跟着变，自绘内容需要重画
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void DatePicker::OnPointerPressed(PointerArgs& args)
    {
        (void)args;
        SetPseudoClass(PseudoClass::Pressed, true);
    }

    void DatePicker::OnPointerReleased(PointerArgs& args)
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
