#include "gui/Controls/Switch.h"
#include "gui/Theme/Fluent.h"
#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"

#include <algorithm>

namespace gui
{
    const DependencyProperty& Switch::TextProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, Switch>(L"Text", L"",
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
                auto& c = static_cast<Switch&>(d); c.m_text = c.GetValue<std::wstring>(TextProperty());
                c.InvalidateMeasure(); c.InvalidateRender();
            }); return p;
    }
    const DependencyProperty& Switch::ForegroundProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Switch>(L"Foreground", Color{ 0xE4, 0, 0, 0 },
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
                auto& c = static_cast<Switch&>(d); c.m_foreground = c.GetValue<Color>(ForegroundProperty()); c.InvalidateRender();
            }); return p;
    }
    const DependencyProperty& Switch::IsCheckedProperty()
    {
        static const auto p = DependencyProperty::Register<bool, Switch>(L"IsChecked", false,
            [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
                auto& c = static_cast<Switch&>(d); c.m_checked = std::any_cast<bool>(e.NewValue);
                c.InvalidateRender(); c.m_checkedChanged(c.m_checked);
            }); return p;
    }
    Switch::Switch()
    {
        MinHeight(DimensionValue::Point(32.f));
    }

    void Switch::Text(const std::wstring& value) { SetValue(TextProperty(), value); }


    winrt::event_token Switch::CheckedChanged(winrt::delegate<bool> callback)
    {
        return m_checkedChanged.add(std::move(callback));
    }

    void Switch::CheckedChanged(winrt::event_token token) { m_checkedChanged.remove(token); }

    Size Switch::MeasureOverride(const MeasureConstraints& constraints)
    {
        auto layout = D2D::MakeTextLayout(m_text,D2D::Get().GetTextFormat(L""));
        DWRITE_TEXT_METRICS metrics{};
        if (layout) layout->GetMetrics(&metrics);
        const float width = 40.f + 10.f + metrics.width;
        return {constraints.Available.Width > 0 ? std::min(width,float(constraints.Available.Width)) : width,
            std::min(32.f,constraints.Available.Height > 0 ? float(constraints.Available.Height) : 32.f)};
    }

    void Switch::RenderOverride()
    {
        const auto [width,height] = ContentSize();
        if (width <= 0 || height <= 0) return;
        D2D::SurfaceDrawScope draw(m_surface,m_contentVisual,width,height,DpiScale());
        if (!draw) return;
        const float trackWidth = 40.f, trackHeight = 20.f;
        const float x = 0.f, y = (height-trackHeight)*.5f;
        const float radius = trackHeight*.5f;
        Color track = !IsEnabled() ? fluent::SliderTrackFillDisabled :
            (m_checked ? fluent::AccentFillColorDefault : fluent::ControlStrongStrokeColorDefault);
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(track),brush.GetAddressOf());
        draw->FillRoundedRectangle({{x,y,x+trackWidth,y+trackHeight},radius,radius},brush.Get());
        const float thumbRadius = 7.f;
        const float thumbX = m_checked ? x+trackWidth-thumbRadius-2.f : x+thumbRadius+2.f;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(IsEnabled()?fluent::SliderThumbFill:fluent::SliderThumbFillDisabled),brush.ReleaseAndGetAddressOf());
        draw->FillEllipse({{thumbX,y+radius},thumbRadius,thumbRadius},brush.Get());
        if (!m_text.empty())
        {
            auto layout = D2D::MakeTextLayout(m_text,D2D::Get().GetTextFormat(L""));
            if (!layout) return;
            DWRITE_TEXT_METRICS metrics{};
            layout->GetMetrics(&metrics);
            draw->CreateSolidColorBrush(Colors::ToD2DColor(IsEnabled()?m_foreground:fluent::TextFillColorDisabled),brush.ReleaseAndGetAddressOf());
            draw->DrawTextLayout({trackWidth+10.f,(height-metrics.height)*.5f},layout.Get(),brush.Get());
        }
    }

    bool Switch::IsInBounds(Point local) const
    {
        return local.X >= 0 && local.Y >= 0 && local.X < ActualWidth() && local.Y < ActualHeight();
    }

    void Switch::OnPseudoClassChanged(PseudoClass,bool) { InvalidateRender(); }
    void Switch::OnPointerPressed(PointerArgs& args)
    {
        if (m_uiHost) m_uiHost->SetKeyboardTarget(this);
        SetPseudoClass(PseudoClass::Pressed,true);
    }
    void Switch::OnPointerMoved(PointerArgs& args) { SetPseudoClass(PseudoClass::PointerOver,IsInBounds(args.Position)); }
    void Switch::OnPointerReleased(PointerArgs& args)
    {
        const bool toggle = HasPseudoClass(PseudoClass::Pressed) && !args.IsCanceled && IsInBounds(args.Position);
        SetPseudoClass(PseudoClass::Pressed,false);
        SetPseudoClass(PseudoClass::PointerOver,IsInBounds(args.Position));
        if (toggle) IsChecked(!IsChecked());
    }
    void Switch::OnKeyDown(UINT key) { if (key == VK_SPACE && IsEnabled()) IsChecked(!IsChecked()); }
}
