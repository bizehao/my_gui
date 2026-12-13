#include "gui/Controls/Slider.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>

namespace gui
{
    Slider::Slider()
    {
        MinWidth(DimensionValue::Point(fluent::SliderMinWidth));
        MinHeight(DimensionValue::Point(fluent::SliderHeight));
    }

    Slider::~Slider() = default;

    //====================================================================
    // 数值
    //====================================================================

    void Slider::Minimum(double value)
    {
        m_minimum = value;
        if (m_maximum < m_minimum)
        {
            m_maximum = m_minimum;
        }
        ApplyValue(m_value, false, true);
        InvalidateRender();
    }

    void Slider::Maximum(double value)
    {
        m_maximum = value;
        if (m_minimum > m_maximum)
        {
            m_minimum = m_maximum;
        }
        ApplyValue(m_value, false, true);
        InvalidateRender();
    }

    void Slider::Value(double value)
    {
        ApplyValue(value, false, true);
    }

    void Slider::StepFrequency(double value)
    {
        m_stepFrequency = std::max(0.0, value);
    }

    double Slider::NormalizedValue() const noexcept
    {
        const double range = m_maximum - m_minimum;
        if (std::abs(range) < 1e-9)
        {
            return 0.0;
        }
        return std::clamp((m_value - m_minimum) / range, 0.0, 1.0);
    }

    winrt::event_token Slider::ValueChanged(winrt::delegate<double> e)
    {
        return m_valueChanged.add(std::move(e));
    }

    void Slider::ValueChanged(winrt::event_token token)
    {
        m_valueChanged.remove(token);
    }

    //====================================================================
    // 内部换算
    //====================================================================

    double Slider::ClampValue(double value) const
    {
        const double lo = std::min(m_minimum, m_maximum);
        const double hi = std::max(m_minimum, m_maximum);
        return std::clamp(value, lo, hi);
    }

    void Slider::ApplyValue(double value, bool snap, bool notify)
    {
        double next = ClampValue(value);

        if (snap && m_stepFrequency > 0.0)
        {
            const double anchor = std::min(m_minimum, m_maximum);
            next = anchor + std::round((next - anchor) / m_stepFrequency) * m_stepFrequency;
            next = ClampValue(next);
        }

        if (std::abs(next - m_value) < 1e-9)
        {
            return;
        }

        m_value = next;
        InvalidateRender();

        if (notify)
        {
            m_valueChanged(m_value);
        }
    }

    double Slider::ValueFromPosition(float localX) const
    {
        const auto pad = m_padding;
        const float contentWidth = std::max(0.0f,
            static_cast<float>(ActualWidth()) - static_cast<float>(pad.Left + pad.Right));
        const float inset = fluent::SliderThumbRadiusActive + 1.0f;
        const float usable = std::max(1.0f, contentWidth - inset * 2.0f);

        const float x = localX - static_cast<float>(pad.Left) - inset;
        const double t = std::clamp(static_cast<double>(x) / static_cast<double>(usable), 0.0, 1.0);
        return m_minimum + t * (m_maximum - m_minimum);
    }

    bool Slider::IsActiveVisual() const noexcept
    {
        return m_dragging || HasPseudoClass(PseudoClass::PointerOver);
    }

    //====================================================================
    // Measure
    //====================================================================

    Size Slider::MeasureOverride(Size availableSize)
    {
        float width = 200.0f;
        if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
        {
            width = static_cast<float>(availableSize.Width);
        }

        float height = fluent::SliderHeight;
        if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
        {
            height = std::min(height, static_cast<float>(availableSize.Height));
        }

        return Size{ width, height };
    }

    //====================================================================
    // Render
    //====================================================================

    void Slider::RenderOverride()
    {
        const auto pad = m_padding;
        const float contentW = std::max(0.0f,
            static_cast<float>(ActualWidth()) - static_cast<float>(pad.Left + pad.Right));
        const float contentH = std::max(0.0f,
            static_cast<float>(ActualHeight()) - static_cast<float>(pad.Top + pad.Bottom));
        if (contentW <= 0.f || contentH <= 0.f)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, contentW, contentH, DpiScale());
        if (!draw)
        {
            return;
        }

        const bool enabled = IsEnabled();
        const bool active = IsActiveVisual();

        const float inset = fluent::SliderThumbRadiusActive + 1.0f;
        const float left = inset;
        const float right = std::max(left + 1.0f, contentW - inset);
        const float midY = contentH * 0.5f;
        const float trackRadius = fluent::SliderTrackThickness * 0.5f;

        const float t = static_cast<float>(NormalizedValue());
        const float thumbX = left + (right - left) * t;

        auto fillTrack = [&](ID2D1SolidColorBrush *brush, float from, float to, float radius)
        {
            const D2D1_RECT_F rect{ from, midY - radius, std::max(from, to), midY + radius };
            const D2D1_ROUNDED_RECT rounded{ rect, radius, radius };
            draw->FillRoundedRectangle(rounded, brush);
        };

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> trackBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> valueBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumbBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumbBorderBrush;

        const Color trackColor = enabled ? fluent::SliderTrackFill : fluent::SliderTrackFillDisabled;
        const Color valueColor = enabled ? fluent::AccentFillColorDefault : fluent::SliderTrackFillDisabled;

        draw->CreateSolidColorBrush(Colors::ToD2DColor(trackColor), trackBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(valueColor), valueBrush.GetAddressOf());

        fillTrack(trackBrush.Get(), left, right, trackRadius);
        fillTrack(valueBrush.Get(), left, thumbX, trackRadius);

        Color thumbColor = fluent::SliderThumbFillDisabled;
        if (enabled)
        {
            if (HasPseudoClass(PseudoClass::Pressed))
            {
                thumbColor = fluent::AccentFillColorTertiary;
            }
            else if (HasPseudoClass(PseudoClass::PointerOver))
            {
                thumbColor = fluent::AccentFillColorSecondary;
            }
            else
            {
                thumbColor = fluent::AccentFillColorDefault;
            }
        }

        const Color borderColor = enabled ? fluent::SliderThumbBorder : fluent::SliderThumbBorderDisabled;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(thumbColor), thumbBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(borderColor), thumbBorderBrush.GetAddressOf());

        const float thumbRadius = (enabled && active) ? fluent::SliderThumbRadiusActive : fluent::SliderThumbRadius;
        const D2D1_ELLIPSE thumb{ D2D1_POINT_2F{ thumbX, midY }, thumbRadius, thumbRadius };
        draw->FillEllipse(thumb, thumbBrush.Get());
        draw->DrawEllipse(thumb, thumbBorderBrush.Get(), 2.0f);
    }

    void Slider::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        (void)value;
        (void)on;
        // 滑块颜色随悬停 / 按下 / 禁用变化，属于 D2D 自绘内容。
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void Slider::OnPointerPressed(PointerArgs &args)
    {
        m_dragging = true;
        SetPseudoClass(PseudoClass::Pressed, true);
        ApplyValue(ValueFromPosition(args.Position.X), true, true);
        InvalidateRender(); // 拖动中滑块半径变化，即使数值没变也要重画
    }

    void Slider::OnPointerMoved(PointerArgs &args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver（变化时会触发重绘钩子）

        if (m_dragging)
        {
            ApplyValue(ValueFromPosition(args.Position.X), true, true);
        }
    }

    void Slider::OnPointerReleased(PointerArgs &args)
    {
        if (m_dragging)
        {
            ApplyValue(ValueFromPosition(args.Position.X), true, true);
        }

        m_dragging = false;
        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args);
        InvalidateRender(); // 退出拖动后滑块半径恢复
    }

} // namespace gui
