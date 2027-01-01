#include "gui/Controls/CheckBox.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1helper.h>

namespace gui
{
    RegisterControl(CheckBox)
    CheckBox::CheckBox() = default;
    CheckBox::~CheckBox() = default;

    void CheckBox::Activate()
    {
        IsChecked(!IsChecked());
    }

    void CheckBox::DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size)
    {
        const bool enabled = IsEnabled();
        const bool hovered = HasPseudoClass(PseudoClass::PointerOver);
        const bool pressed = HasPseudoClass(PseudoClass::Pressed);
        const bool checked = IsChecked();

        Color fill{};
        Color stroke{};
        if (!enabled)
        {
            fill = checked ? fluent::AccentFillColorDisabled : fluent::ControlFillColorDisabled;
            stroke = fluent::ControlStrongStrokeColorDisabled;
        }
        else if (checked)
        {
            fill = pressed ? fluent::AccentFillColorTertiary
                : hovered ? fluent::AccentFillColorSecondary
                : fluent::AccentFillColorDefault;
            stroke = fill; // 选中时外缘不需要额外的描边色
        }
        else
        {
            fill = pressed ? fluent::ControlFillColorTertiary
                : hovered ? fluent::ControlFillColorSecondary
                : fluent::ControlFillColorDefault;
            stroke = hovered || pressed ? fluent::ControlStrokeColorSecondary
                : fluent::ControlStrongStrokeColorDefault;
        }

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> fillBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> strokeBrush;
        dc->CreateSolidColorBrush(Colors::ToD2DColor(fill), fillBrush.GetAddressOf());
        dc->CreateSolidColorBrush(Colors::ToD2DColor(stroke), strokeBrush.GetAddressOf());

        const D2D1_RECT_F rect{ origin.x, origin.y, origin.x + size, origin.y + size };
        const D2D1_ROUNDED_RECT rounded{ rect, fluent::CheckGlyphCornerRadius, fluent::CheckGlyphCornerRadius };
        dc->FillRoundedRectangle(rounded, fillBrush.Get());
        dc->DrawRoundedRectangle(rounded, strokeBrush.Get(), fluent::CheckGlyphStrokeThickness);

        if (!checked)
        {
            return;
        }

        // 勾：按 20px 设计尺寸等比缩放
        if (!m_checkStroke)
        {
            const auto &res = D2D::Get().Resources();
            if (res.d2dFactory)
            {
                auto props = D2D1::StrokeStyleProperties();
                props.startCap = D2D1_CAP_STYLE_ROUND;
                props.endCap = D2D1_CAP_STYLE_ROUND;
                props.lineJoin = D2D1_LINE_JOIN_ROUND;
                res.d2dFactory->CreateStrokeStyle(props, nullptr, 0, m_checkStroke.GetAddressOf());
            }
        }

        const float s = size / 20.0f;
        const D2D1_POINT_2F p1{ origin.x + 5.5f * s, origin.y + 10.5f * s };
        const D2D1_POINT_2F p2{ origin.x + 8.5f * s, origin.y + 13.5f * s };
        const D2D1_POINT_2F p3{ origin.x + 14.5f * s, origin.y + 6.5f * s };

        const Color checkColor = enabled
            ? fluent::TextOnAccentFillColorPrimary
            : fluent::TextOnAccentFillColorDisabled;

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> checkBrush;
        dc->CreateSolidColorBrush(Colors::ToD2DColor(checkColor), checkBrush.GetAddressOf());
        dc->DrawLine(p1, p2, checkBrush.Get(), 1.6f * s, m_checkStroke.Get());
        dc->DrawLine(p2, p3, checkBrush.Get(), 1.6f * s, m_checkStroke.Get());
    }

} // namespace gui
