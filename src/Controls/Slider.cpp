#include "gui/Controls/Slider.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>

namespace gui
{
    const DependencyProperty& Slider::MinimumProperty()
    {
        static const auto p = DependencyProperty::Register<double, Slider>(L"Minimum", 0.0,
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
                auto& c = static_cast<Slider&>(d); c.m_minimum = c.GetValue<double>(MinimumProperty());
                if (c.m_maximum < c.m_minimum) c.SetValue(MaximumProperty(), c.m_minimum);
                c.ApplyValue(c.m_value, false, true); c.InvalidateRender();
            }); return p;
    }
    const DependencyProperty& Slider::MaximumProperty()
    {
        static const auto p = DependencyProperty::Register<double, Slider>(L"Maximum", 100.0,
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
                auto& c = static_cast<Slider&>(d); c.m_maximum = c.GetValue<double>(MaximumProperty());
                if (c.m_minimum > c.m_maximum) c.SetValue(MinimumProperty(), c.m_maximum);
                c.ApplyValue(c.m_value, false, true); c.InvalidateRender();
            }); return p;
    }
    const DependencyProperty& Slider::ValueProperty()
    {
        static const auto p = DependencyProperty::Register<double, Slider>(L"Value", 0.0,
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
                auto& c = static_cast<Slider&>(d); const double requested = std::any_cast<double>(e.NewValue);
                const double clamped = std::clamp(requested,
                    std::min(c.m_minimum, c.m_maximum), std::max(c.m_minimum, c.m_maximum));
                if (clamped != requested) { c.SetValue(ValueProperty(), clamped); return; }
                c.m_value = clamped;
                c.InvalidateRender(); c.m_valueChanged(c.m_value);
            }); return p;
    }
    const DependencyProperty& Slider::StepFrequencyProperty()
    {
        static const auto p = DependencyProperty::Register<double, Slider>(L"StepFrequency", 0.0,
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
                auto& c = static_cast<Slider&>(d); c.m_stepFrequency = std::max(0.0, c.GetValue<double>(StepFrequencyProperty()));
            }); return p;
    }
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
        SetValue(MinimumProperty(), value);
    }

    void Slider::Maximum(double value)
    {
        SetValue(MaximumProperty(), value);
    }

    void Slider::Value(double value)
    {
        ApplyValue(value, false, true);
    }

    void Slider::StepFrequency(double value)
    {
        SetValue(StepFrequencyProperty(), value);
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

        if (!notify)
        {
            m_value = next;
            InvalidateRender();
            return;
        }
        SetValue(ValueProperty(), next);
    }

    double Slider::ValueFromPosition(float localX) const
    {
        const float contentWidth = ContentSize().Width;
        const float inset = fluent::SliderThumbRadiusActive + 1.0f;
        const float usable = std::max(1.0f, contentWidth - inset * 2.0f);

        const float x = localX - m_contentBounds.X - inset;
        const double t = std::clamp(static_cast<double>(x) / static_cast<double>(usable), 0.0, 1.0);
        return m_minimum + t * (m_maximum - m_minimum);
    }

    bool Slider::IsActiveVisual() const noexcept
    {
        return HasPseudoClass(PseudoClass::Pressed) || HasPseudoClass(PseudoClass::PointerOver);
    }

    //====================================================================
    // Measure
    //====================================================================

    Size Slider::MeasureOverride(const MeasureConstraints& constraints)
    {
        const Size availableSize = constraints.Available;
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
        const auto [contentW, contentH] = ContentSize();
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

    void Slider::OnPseudoClassChanged(PseudoClass, bool)
    {
        // 滑块颜色随悬停 / 按下 / 禁用变化，属于 D2D 自绘内容。
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void Slider::OnPointerPressed(PointerArgs &args)
    {
        SetPseudoClass(PseudoClass::Pressed, true);
        ApplyValue(ValueFromPosition(args.Position.X), true, true);
        InvalidateRender(); // 拖动中滑块半径变化，即使数值没变也要重画
    }

    void Slider::OnPointerMoved(PointerArgs &args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver（变化时会触发重绘钩子）

        if (HasPseudoClass(PseudoClass::Pressed))
        {
            ApplyValue(ValueFromPosition(args.Position.X), true, true);
        }
    }

    void Slider::OnPointerReleased(PointerArgs &args)
    {
        if (HasPseudoClass(PseudoClass::Pressed) && !args.IsCanceled)
        {
            ApplyValue(ValueFromPosition(args.Position.X), true, true);
        }

        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args);
        InvalidateRender(); // 退出拖动后滑块半径恢复
    }

} // namespace gui
