#include "gui/Controls/RadioButton.h"
#include "gui/Core/Panel.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <cstddef>

namespace gui
{
    const DependencyProperty& RadioButton::GroupNameProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, RadioButton>(L"GroupName", L"");
        return p;
    }
    RadioButton::RadioButton()
    {
        RegisterPropertyChangedCallback(IsCheckedProperty(), [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            if (!std::any_cast<bool>(e.OldValue) && std::any_cast<bool>(e.NewValue))
                static_cast<RadioButton&>(d).UncheckSiblingsInGroup();
        });
    }
    RadioButton::~RadioButton() = default;

    void RadioButton::Activate()
    {
        IsChecked(true);
    }

    void RadioButton::UncheckSiblingsInGroup()
    {
        // 组 = 同一父容器下 GroupName 相同的单选框
        auto *panel = dynamic_cast<Panel *>(Parent());
        if (!panel)
        {
            return;
        }

        for (std::size_t i = 0; i < panel->ChildCount(); ++i)
        {
            auto *sibling = dynamic_cast<RadioButton *>(panel->GetChild(i));
            if (!sibling || sibling == this)
            {
                continue;
            }
            if (sibling->GroupName() == GroupName() && sibling->IsChecked())
            {
                sibling->IsChecked(false);
            }
        }
    }

    void RadioButton::DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size)
    {
        const bool enabled = IsEnabled();
        const bool hovered = HasPseudoClass(PseudoClass::PointerOver);
        const bool pressed = HasPseudoClass(PseudoClass::Pressed);
        const bool checked = IsChecked();

        const float r = size * 0.5f;
        const D2D1_POINT_2F center{ origin.x + r, origin.y + r };
        // 外圈以描边内缩半个线宽，避免描边被裁掉
        const float ringRadius = r - fluent::CheckGlyphStrokeThickness * 0.5f;
        const D2D1_ELLIPSE ring{ center, ringRadius, ringRadius };
        // 选中时中心实心圆直径 10（20px 设计尺寸下等比缩放）
        const float dotRadius = fluent::RadioGlyphDotSize * 0.5f * (size / fluent::CheckGlyphSize);
        const D2D1_ELLIPSE dot{ center, dotRadius, dotRadius };

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> ringBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> fillBrush;

        if (!enabled)
        {
            dc->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ControlStrongStrokeColorDisabled),
                ringBrush.GetAddressOf());
            if (checked)
            {
                dc->DrawEllipse(ring, ringBrush.Get(), fluent::CheckGlyphStrokeThickness);
                dc->CreateSolidColorBrush(Colors::ToD2DColor(fluent::AccentFillColorDisabled),
                    fillBrush.GetAddressOf());
                dc->FillEllipse(dot, fillBrush.Get());
            }
            else
            {
                dc->DrawEllipse(ring, ringBrush.Get(), fluent::CheckGlyphStrokeThickness);
            }
            return;
        }

        if (checked)
        {
            const Color accent = pressed ? fluent::AccentFillColorTertiary
                : hovered ? fluent::AccentFillColorSecondary
                : fluent::AccentFillColorDefault;
            dc->CreateSolidColorBrush(Colors::ToD2DColor(accent), ringBrush.GetAddressOf());
            dc->DrawEllipse(ring, ringBrush.Get(), fluent::CheckGlyphStrokeThickness);
            dc->FillEllipse(dot, ringBrush.Get());
            return;
        }

        const Color fill = pressed ? fluent::ControlFillColorTertiary
            : hovered ? fluent::ControlFillColorSecondary
            : fluent::ControlFillColorDefault;
        const Color stroke = hovered || pressed ? fluent::ControlStrokeColorSecondary
            : fluent::ControlStrongStrokeColorDefault;
        dc->CreateSolidColorBrush(Colors::ToD2DColor(fill), fillBrush.GetAddressOf());
        dc->CreateSolidColorBrush(Colors::ToD2DColor(stroke), ringBrush.GetAddressOf());
        dc->FillEllipse(ring, fillBrush.Get());
        dc->DrawEllipse(ring, ringBrush.Get(), fluent::CheckGlyphStrokeThickness);
    }

} // namespace gui
