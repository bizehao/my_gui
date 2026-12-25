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
                auto& c = static_cast<Switch&>(d); c.m_foreground = c.GetValue<Color>(ForegroundProperty());
                c.InvalidateRender();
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
        MinHeight(DimensionValue::Point(fluent::SwitchMinHeight));
    }

    void Switch::ApplyThemeDefaults()
    {
        // 只更新默认值层；用户显式设置的 Foreground 本地值继续优先。
        SetDefaultValue(ForegroundProperty(), fluent::SwitchTextFill);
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
        if (layout)
        {
            layout->SetFontSize(fluent::SwitchFontSize, { 0, INT_MAX });
            layout->GetMetrics(&metrics);
        }

        float width = fluent::SwitchTrackWidth;
        if (!m_text.empty())
        {
            width += fluent::SwitchLabelGap + metrics.width;
        }
        float height = std::max(fluent::SwitchMinHeight, metrics.height);

        if (constraints.Available.Width > 0)
        {
            width = std::min(width, static_cast<float>(constraints.Available.Width));
        }
        if (constraints.Available.Height > 0)
        {
            height = std::min(height, static_cast<float>(constraints.Available.Height));
        }
        return { width, height };
    }

    void Switch::RenderOverride()
    {
        const auto [width,height] = ContentSize();
        if (width <= 0 || height <= 0) return;
        D2D::SurfaceDrawScope draw(m_surface,m_contentVisual,width,height,DpiScale());
        if (!draw) return;

        // 状态全部走伪类：轨道颜色按 开/关 × 悬停/按下/禁用 取 Fluent 资源
        const bool enabled = IsEnabled();
        const bool pressed = HasPseudoClass(PseudoClass::Pressed);
        const bool hovered = HasPseudoClass(PseudoClass::PointerOver);

        const float trackWidth = std::min(fluent::SwitchTrackWidth, static_cast<float>(width));
        const float trackHeight = fluent::SwitchTrackHeight;
        const float x = 0.f;
        const float y = (height-trackHeight)*.5f;

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(
            Colors::ToD2DColor(fluent::SwitchTrackFill(m_checked, enabled, pressed, hovered)),
            brush.GetAddressOf());

        const D2D1_ROUNDED_RECT track{
            { x, y, x + trackWidth, y + trackHeight },
            fluent::SwitchTrackCornerRadius, fluent::SwitchTrackCornerRadius };
        draw->FillRoundedRectangle(track, brush.Get());

        // 关态再描一圈中性描边；开态由强调色填充自身勾边，不再加描边
        if (!m_checked)
        {
            brush->SetColor(Colors::ToD2DColor(fluent::SwitchTrackStroke(false, enabled)));
            draw->DrawRoundedRectangle(track, brush.Get(), fluent::ControlBorderThickness);
        }

        // 滑块：关态 12 靠左、开态 14 靠右，都贴轨道内侧；
        // 关态滑块是深灰小圆点（WinUI 3 ToggleSwitch），开态是白色圆点
        const float thumbDiameter = m_checked ? fluent::SwitchThumbDiameterOn : fluent::SwitchThumbDiameterOff;
        const float thumbRadius = thumbDiameter * 0.5f;
        const float thumbX = m_checked
            ? x + trackWidth - fluent::SwitchThumbInset - thumbRadius
            : x + fluent::SwitchThumbInset + thumbRadius;
        const D2D1_ELLIPSE thumb{ { thumbX, y + trackHeight * 0.5f }, thumbRadius, thumbRadius };

        Color thumbFill = m_checked ? fluent::SwitchThumbFill : fluent::SwitchThumbFillOff;
        if (!enabled)
        {
            thumbFill = m_checked ? fluent::SwitchThumbFillDisabled : fluent::SwitchThumbFillOffDisabled;
        }
        brush->SetColor(Colors::ToD2DColor(thumbFill));
        draw->FillEllipse(thumb, brush.Get());

        if (m_text.empty()) return;

        auto layout = D2D::MakeTextLayout(m_text,D2D::Get().GetTextFormat(L""));
        if (!layout) return;
        layout->SetFontSize(fluent::SwitchFontSize, { 0, INT_MAX });
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);

        // 文案色：用户显式设置优先，禁用时统一降到禁用色
        const Color textColor = enabled ? m_foreground : fluent::SwitchTextFillDisabled;
        brush->SetColor(Colors::ToD2DColor(textColor));
        draw->DrawTextLayout({ x + trackWidth + fluent::SwitchLabelGap,
            (height-metrics.height)*.5f }, layout.Get(), brush.Get());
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
