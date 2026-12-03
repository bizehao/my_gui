#include "gui/Controls/RadioButton.h"
#include "gui/Core/Panel.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <cstddef>

namespace gui
{
    RadioButton::RadioButton() = default;
    RadioButton::~RadioButton() = default;

    void RadioButton::Activate()
    {
        IsChecked(true);
    }

    void RadioButton::IsChecked(bool value)
    {
        // 单选框只能"被选中"，取消由同组其它项抢占时发生
        if (value && !IsChecked())
        {
            UncheckSiblingsInGroup();
        }
        CommitChecked(value, true);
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
            if (sibling->m_groupName == m_groupName && sibling->IsChecked())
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
        const D2D1_ELLIPSE ring{ center, r - 1.0f, r - 1.0f };
        const float dotRadius = size * 0.225f; // 20px 设计下约 4.5px
        const D2D1_ELLIPSE dot{ center, dotRadius, dotRadius };

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> ringBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> fillBrush;

        if (!enabled)
        {
            dc->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ControlStrongStrokeColorDisabled),
                ringBrush.GetAddressOf());
            if (checked)
            {
                dc->DrawEllipse(ring, ringBrush.Get(), 1.5f);
                dc->CreateSolidColorBrush(Colors::ToD2DColor(fluent::AccentFillColorDisabled),
                    fillBrush.GetAddressOf());
                dc->FillEllipse(dot, fillBrush.Get());
            }
            else
            {
                dc->DrawEllipse(ring, ringBrush.Get(), 1.0f);
            }
            return;
        }

        if (checked)
        {
            const Color accent = pressed ? fluent::AccentFillColorTertiary
                : hovered ? fluent::AccentFillColorSecondary
                : fluent::AccentFillColorDefault;
            dc->CreateSolidColorBrush(Colors::ToD2DColor(accent), ringBrush.GetAddressOf());
            dc->DrawEllipse(ring, ringBrush.Get(), 1.5f);
            dc->FillEllipse(dot, ringBrush.Get());
            return;
        }

        const Color fill = pressed ? fluent::ControlAltFillColorQuarternary
            : hovered ? fluent::ControlAltFillColorTertiary
            : fluent::ControlAltFillColorSecondary;
        dc->CreateSolidColorBrush(Colors::ToD2DColor(fill), fillBrush.GetAddressOf());
        dc->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ControlStrongStrokeColorDefault),
            ringBrush.GetAddressOf());
        dc->FillEllipse(ring, fillBrush.Get());
        dc->DrawEllipse(ring, ringBrush.Get(), 1.0f);
    }

} // namespace gui
