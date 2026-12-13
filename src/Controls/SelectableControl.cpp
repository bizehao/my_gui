#include "gui/Controls/SelectableControl.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    SelectableControl::SelectableControl()
    {
        MinHeight(DimensionValue::Point(fluent::CheckGlyphSize));
    }

    SelectableControl::~SelectableControl() = default;

    //====================================================================
    // 文案 / 文案样式
    //====================================================================

    void SelectableControl::Text(const std::wstring &value)
    {
        if (m_text == value)
        {
            return;
        }
        m_text = value;
        MakeTextLayout();
        InvalidateMeasure();
        InvalidateRender();
    }

    void SelectableControl::FontSize(float value)
    {
        if (m_fontSize == value)
        {
            return;
        }
        m_fontSize = value;
        if (m_textLayout)
        {
            m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        }
        InvalidateMeasure();
        InvalidateRender();
    }

    void SelectableControl::FontWeight(gui::FontWeight value)
    {
        if (m_fontWeight == value)
        {
            return;
        }
        m_fontWeight = value;
        if (m_textLayout)
        {
            m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(value), { 0, INT_MAX });
        }
        InvalidateMeasure();
        InvalidateRender();
    }

    void SelectableControl::FontFamily(const std::wstring &value)
    {
        if (m_fontFamily == value)
        {
            return;
        }
        m_fontFamily = value;
        // 换族名可能意味着换字体集合（图标字体），重建 layout
        MakeTextLayout();
        InvalidateMeasure();
        InvalidateRender();
    }

    void SelectableControl::Foreground(Color value)
    {
        m_foreground = value;
        m_foregroundOverridden = true;
        InvalidateRender();
    }

    //====================================================================
    // 选中状态
    //====================================================================

    void SelectableControl::IsChecked(bool value)
    {
        CommitChecked(value, true);
    }

    void SelectableControl::CommitChecked(bool value, bool notify)
    {
        if (m_checked == value)
        {
            return;
        }
        m_checked = value;
        InvalidateRender();
        if (notify)
        {
            m_checkedChanged(m_checked);
        }
    }

    winrt::event_token SelectableControl::CheckedChanged(winrt::delegate<bool> e)
    {
        return m_checkedChanged.add(std::move(e));
    }

    void SelectableControl::CheckedChanged(winrt::event_token token)
    {
        m_checkedChanged.remove(token);
    }

    //====================================================================
    // 挂载 / 卸载
    //====================================================================

    void SelectableControl::OnAttached()
    {
        // 宿主就绪后补建文本布局（构造期 D2D 可能还没初始化）
        MakeTextLayout();
    }

    void SelectableControl::OnDetached()
    {
        if (m_focused)
        {
            m_focused = false;
            if (m_uiHost)
            {
                m_uiHost->SetKeyboardTarget(nullptr);
            }
        }
    }

    //====================================================================
    // 文本布局
    //====================================================================

    void SelectableControl::MakeTextLayout()
    {
        m_textLayout.Reset();
        if (m_text.empty())
        {
            return;
        }

        D2D &d2d = D2D::Get();
        auto format = d2d.GetTextFormat(m_fontFamily);
        // 不折行：单行文案，宽度不限
        m_textLayout = D2D::MakeTextLayout(m_text, format);
        if (!m_textLayout)
        {
            return;
        }
        m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
        if (!m_fontFamily.empty())
        {
            m_textLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
        }
    }

    //====================================================================
    // Measure
    //====================================================================

    Size SelectableControl::MeasureOverride(Size availableSize)
    {
        float textW = 0.0f;
        float textH = 0.0f;

        if (m_textLayout)
        {
            DWRITE_TEXT_METRICS m{};
            m_textLayout->GetMetrics(&m);
            textW = std::ceil(m.width);
            textH = std::ceil(m.height);
        }
        else if (!m_text.empty())
        {
            // 回退估算：ASCII 8px / 其他 14px，行高 18px
            for (wchar_t c : m_text)
            {
                textW += (c > 0x7F) ? 14.0f : 8.0f;
            }
            textH = 18.0f;
        }

        const float glyph = fluent::CheckGlyphSize;
        float w = glyph;
        if (textW > 0.0f)
        {
            w += fluent::CheckLabelGap + textW;
        }
        float h = std::max(glyph, textH);

        // availableSize 是父容器给的上限（已是内容区，扣过 padding），不能超过
        if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
        {
            w = std::min(w, static_cast<float>(availableSize.Width));
        }
        if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
        {
            h = std::min(h, static_cast<float>(availableSize.Height));
        }

        return Size{ w, h };
    }

    //====================================================================
    // Render：左侧标记 + 右侧文案，均垂直居中
    //====================================================================

    void SelectableControl::RenderOverride()
    {
        const auto pad = m_padding;
        const float contentW = std::max(0.0f,
            static_cast<float>(ActualWidth()) - static_cast<float>(pad.Left + pad.Right));
        const float contentH = std::max(0.0f,
            static_cast<float>(ActualHeight()) - static_cast<float>(pad.Top + pad.Bottom));
        if (contentW <= 0.0f || contentH <= 0.0f)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, contentW, contentH, DpiScale());
        if (!draw)
        {
            return;
        }

        const float glyphSize = fluent::CheckGlyphSize;
        const float glyphY = (contentH - glyphSize) * 0.5f;
        DrawGlyph(draw.Context(), D2D1::Point2F(0.0f, glyphY), glyphSize);

        if (!m_textLayout)
        {
            return;
        }

        DWRITE_TEXT_METRICS tm{};
        m_textLayout->GetMetrics(&tm);
        const float tx = glyphSize + fluent::CheckLabelGap;
        const float ty = (contentH - static_cast<float>(tm.height)) * 0.5f;

        // 禁用固定用 Fluent 禁用色；用户显式设过前景时用用户色
        const Color fg = !IsEnabled() ? fluent::TextFillColorDisabled
            : (m_foregroundOverridden ? m_foreground : fluent::TextFillColorPrimary);

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fg), brush.GetAddressOf());
        draw->DrawTextLayout({ tx, ty }, m_textLayout.Get(), brush.Get());
    }

    void SelectableControl::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        (void)value;
        (void)on;
        // 选择标记和禁用文案都由 D2D 自绘，颜色随悬停 / 按下 / 禁用变化。
        InvalidateRender();
    }

    //====================================================================
    // 指针 / 键盘
    //====================================================================

    void SelectableControl::OnPointerPressed(PointerArgs &args)
    {
        (void)args;
        SetPseudoClass(PseudoClass::Pressed, true);
        EnsureKeyboardFocus();
    }

    void SelectableControl::OnPointerMoved(PointerArgs &args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver（变化时会触发重绘钩子）
    }

    void SelectableControl::OnPointerReleased(PointerArgs &args)
    {
        const bool wasPressed = HasPseudoClass(PseudoClass::Pressed);
        const bool releasedInside = IsInBounds(args.Position);

        SetPseudoClass(PseudoClass::Pressed, false);
        SetPseudoClass(PseudoClass::PointerOver, releasedInside);

        if (wasPressed && releasedInside)
        {
            Activate();
        }
    }

    void SelectableControl::OnKeyDown(UINT vk)
    {
        if (vk == VK_SPACE && IsEnabled())
        {
            Activate();
        }
    }

    void SelectableControl::OnHostBlur()
    {
        m_focused = false;
    }

    //====================================================================
    // 辅助
    //====================================================================

    void SelectableControl::EnsureKeyboardFocus()
    {
        if (!IsAttached())
        {
            return;
        }
        // 与 TextBox::Focus 同理：键盘目标可能已被别的控件抢走，
        // 不能因为 m_focused 残留为 true 就跳过重新登记。
        if (m_uiHost)
        {
            m_uiHost->SetKeyboardTarget(this);
        }
        m_focused = true;
    }

    bool SelectableControl::IsInBounds(Point pointLocal) const
    {
        // 右 / 下边界取开区间，避免相邻兄弟控件共用边界线时同时保持 hover
        return pointLocal.X >= 0.0f && pointLocal.X < static_cast<float>(ActualWidth())
            && pointLocal.Y >= 0.0f && pointLocal.Y < static_cast<float>(ActualHeight());
    }

} // namespace gui
