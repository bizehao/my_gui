#include "gui/Controls/Stepper.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gui
{
    RegisterControl(Stepper)
    namespace
    {
        /// 由步进值推导需要显示的小数位数（最多 6 位）
        int DecimalPlaces(double step)
        {
            int places = 0;
            double scaled = step;
            while (places < 6 && std::abs(scaled - std::round(scaled)) > 1e-6)
            {
                scaled *= 10.0;
                ++places;
            }
            return places;
        }

        /// 填充按钮底色：只在外侧两个角倒圆，内侧保持直角，贴合控件自身的圆角
        void FillButtonPart(ID2D1DeviceContext *dc, const D2D1_RECT_F &rect, float radius,
            bool roundLeft, bool roundRight, ID2D1Brush *brush)
        {
            Microsoft::WRL::ComPtr<ID2D1Factory> factory;
            dc->GetFactory(factory.GetAddressOf());
            Microsoft::WRL::ComPtr<ID2D1PathGeometry> geometry;
            if (!factory || FAILED(factory->CreatePathGeometry(geometry.GetAddressOf())))
            {
                return;
            }
            Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(geometry->Open(sink.GetAddressOf())))
            {
                return;
            }

            const float rl = roundLeft ? radius : 0.0f;
            const float rr = roundRight ? radius : 0.0f;

            auto arcTo = [&](D2D1_POINT_2F end)
            {
                D2D1_ARC_SEGMENT arc{};
                arc.point = end;
                arc.size = D2D1::SizeF(radius, radius);
                arc.rotationAngle = 0.0f;
                arc.sweepDirection = D2D1_SWEEP_DIRECTION_CLOCKWISE;
                arc.arcSize = D2D1_ARC_SIZE_SMALL;
                sink->AddArc(arc);
            };

            sink->BeginFigure(D2D1::Point2F(rect.left + rl, rect.top), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(D2D1::Point2F(rect.right - rr, rect.top));
            if (rr > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.right, rect.top + rr));
            }
            sink->AddLine(D2D1::Point2F(rect.right, rect.bottom - rr));
            if (rr > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.right - rr, rect.bottom));
            }
            sink->AddLine(D2D1::Point2F(rect.left + rl, rect.bottom));
            if (rl > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.left, rect.bottom - rl));
            }
            sink->AddLine(D2D1::Point2F(rect.left, rect.top + rl));
            if (rl > 0.0f)
            {
                arcTo(D2D1::Point2F(rect.left + rl, rect.top));
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();

            dc->FillGeometry(geometry.Get(), brush);
        }
    } // namespace

    Stepper::Stepper()
    {
        MinWidth(DimensionValue::Point(fluent::StepperMinWidth));
        MinHeight(DimensionValue::Point(fluent::StepperHeight));
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ControlCornerRadius);
        ApplyTypeDefaultStyle(fluent::StepperStyle());
        FormatValue();
    }

    Stepper::~Stepper() = default;

    void Stepper::ApplyThemeDefaults()
    {
        // 主题切换：四态填充 / 描边取当前主题值，写入默认值层
        ApplyTypeDefaultStyle(fluent::StepperStyle());
    }

    //====================================================================
    // 数值
    //====================================================================

    void Stepper::Minimum(double value)
    {
        m_minimum = value;
        if (m_maximum < m_minimum)
        {
            m_maximum = m_minimum;
        }
        ApplyValue(m_value, true);
        InvalidateRender();
    }

    void Stepper::Maximum(double value)
    {
        m_maximum = value;
        if (m_minimum > m_maximum)
        {
            m_minimum = m_maximum;
        }
        ApplyValue(m_value, true);
        InvalidateRender();
    }

    void Stepper::Value(double value)
    {
        ApplyValue(value, true);
    }

    void Stepper::Step(double value)
    {
        const double next = value > 0.0 ? value : 1.0;
        if (m_step == next)
        {
            return;
        }
        m_step = next;
        // 小数位数变化会改变文本宽度，测量与绘制都要重来
        m_valueLayout.Reset();
        FormatValue();
        InvalidateMeasure();
        InvalidateRender();
    }

    winrt::event_token Stepper::ValueChanged(winrt::delegate<double> e)
    {
        return m_valueChanged.add(std::move(e));
    }

    void Stepper::ValueChanged(winrt::event_token token)
    {
        m_valueChanged.remove(token);
    }

    //====================================================================
    // 内部换算
    //====================================================================

    void Stepper::ApplyValue(double value, bool notify)
    {
        const double lo = std::min(m_minimum, m_maximum);
        const double hi = std::max(m_minimum, m_maximum);
        const double next = std::clamp(value, lo, hi);

        if (std::abs(next - m_value) < 1e-9)
        {
            return;
        }

        m_value = next;
        m_valueLayout.Reset();
        FormatValue();
        InvalidateMeasure(); // 文本宽度变化会改变自动尺寸下的期望宽度
        InvalidateRender();

        if (notify)
        {
            m_valueChanged(m_value);
        }
    }

    void Stepper::StepBy(int direction)
    {
        // 连续步进会累积浮点误差（0.1 + 0.2），按显示精度收敛
        const double scale = std::pow(10.0, DisplayPlaces());
        double next = m_value + static_cast<double>(direction) * m_step;
        next = std::round(next * scale) / scale;
        ApplyValue(next, true);
    }

    int Stepper::DisplayPlaces() const
    {
        return std::max(DecimalPlaces(m_step), DecimalPlaces(m_value));
    }

    void Stepper::FormatValue()
    {
        wchar_t buffer[64]{};
        swprintf_s(buffer, 64, L"%.*f", DisplayPlaces(), m_value);
        m_valueText = buffer;

        // 去掉无意义的尾随 0（0.300000 → 0.3），整数则去掉小数点
        if (m_valueText.find(L'.') != std::wstring::npos)
        {
            while (m_valueText.back() == L'0')
            {
                m_valueText.pop_back();
            }
            if (m_valueText.back() == L'.')
            {
                m_valueText.pop_back();
            }
        }
    }

    void Stepper::EnsureValueLayout()
    {
        if (m_valueLayout)
        {
            return;
        }

        FormatValue();

        D2D &d2d = D2D::Get();
        // 空族名走系统默认字体集合
        auto format = d2d.GetTextFormat(std::wstring{});
        m_valueLayout = D2D::MakeTextLayout(m_valueText, format);
        if (m_valueLayout)
        {
            m_valueLayout->SetFontSize(fluent::StepperFontSize, { 0, INT_MAX });
        }
    }

    //====================================================================
    // 命中换算
    //====================================================================

    float Stepper::ButtonWidth() const noexcept
    {
        const Size content = ContentSize();
        if (content.Width <= 0.0f)
        {
            return 0.0f;
        }
        const float desired = std::min(fluent::StepperButtonWidth, content.Height);
        return std::min(desired, content.Width / 3.0f);
    }

    Stepper::Part Stepper::PartAt(Point pointLocal) const
    {
        const Size content = ContentSize();
        const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
        const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;

        if (x < 0.0f || y < 0.0f || x >= content.Width || y >= content.Height)
        {
            return Part::None;
        }

        const float bw = ButtonWidth();
        if (bw <= 0.0f)
        {
            return Part::None;
        }
        if (x < bw)
        {
            return Part::Decrease;
        }
        if (x >= content.Width - bw)
        {
            return Part::Increase;
        }
        return Part::None;
    }

    //====================================================================
    // Measure
    //====================================================================

    Size Stepper::MeasureOverride(const MeasureConstraints& constraints)
    {
        EnsureValueLayout();

        float textW = 0.0f;
        float textH = 0.0f;
        if (m_valueLayout)
        {
            DWRITE_TEXT_METRICS metrics{};
            m_valueLayout->GetMetrics(&metrics);
            textW = std::ceil(metrics.width);
            textH = std::ceil(metrics.height);
        }
        else
        {
            // 回退估算：数字按 8px 宽、行高 18px
            textW = static_cast<float>(m_valueText.size()) * 8.0f;
            textH = 18.0f;
        }

        float width = std::max(fluent::StepperMinWidth,
            textW + (fluent::StepperButtonWidth + fluent::StepperTextInset) * 2.0f);
        float height = std::max(fluent::StepperHeight, textH);

        const Size availableSize = constraints.Available;
        if (availableSize.Width > 0.0f && std::isfinite(availableSize.Width))
        {
            width = std::min(width, static_cast<float>(availableSize.Width));
        }
        if (availableSize.Height > 0.0f && std::isfinite(availableSize.Height))
        {
            height = std::min(height, static_cast<float>(availableSize.Height));
        }

        return Size{ width, height };
    }

    //====================================================================
    // Render
    //====================================================================

    void Stepper::RenderOverride()
    {
        const auto [contentW, contentH] = ContentSize();
        if (contentW <= 0.0f || contentH <= 0.0f)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, contentW, contentH, DpiScale());
        if (!draw)
        {
            return;
        }

        EnsureValueLayout();

        const bool enabled = IsEnabled();
        const float bw = ButtonWidth();
        const float radius = std::min(std::max(0.0f, CornerRadius() - BorderThickness()),
            std::min(contentW, contentH) * 0.5f);

        // 按钮反馈：只有「按下的就是指针当前所在的按钮」才显示按下色
        const Part hover = enabled ? m_hoverPart : Part::None;
        const Part pressed = (enabled && m_pressedPart != Part::None && m_pressedPart == m_hoverPart)
            ? m_pressedPart : Part::None;

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> fillBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glyphBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::StepperButtonFillPointerOver), fillBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::StepperGlyphFill), glyphBrush.GetAddressOf());

        auto fillPart = [&](Part part, Color color)
        {
            if (bw <= 0.0f)
            {
                return;
            }
            fillBrush->SetColor(Colors::ToD2DColor(color));
            const bool left = part == Part::Decrease;
            const D2D1_RECT_F rect = left
                ? D2D1::RectF(0.0f, 0.0f, bw, contentH)
                : D2D1::RectF(contentW - bw, 0.0f, contentW, contentH);
            FillButtonPart(draw.Context(), rect, radius, left, !left, fillBrush.Get());
        };

        // 悬停与按下只叠加一次底色：按下优先，避免两种半透明填充叠在一起
        if (pressed != Part::None)
        {
            fillPart(pressed, fluent::StepperButtonFillPressed);
        }
        else if (hover != Part::None)
        {
            fillPart(hover, fluent::StepperButtonFillPointerOver);
        }

        // 加减号
        const float half = fluent::StepperGlyphLength * 0.5f;
        const float midY = contentH * 0.5f;
        const float minusX = bw * 0.5f;
        const float plusX = contentW - bw * 0.5f;

        // 加减号统一用次要文字色（按下时由按钮底色提供反馈）
        const Color glyphColor = enabled ? fluent::StepperGlyphFill : fluent::StepperGlyphFillDisabled;

        glyphBrush->SetColor(Colors::ToD2DColor(glyphColor));
        draw->DrawLine(D2D1::Point2F(minusX - half, midY), D2D1::Point2F(minusX + half, midY),
            glyphBrush.Get(), fluent::StepperGlyphStroke);

        draw->DrawLine(D2D1::Point2F(plusX - half, midY), D2D1::Point2F(plusX + half, midY),
            glyphBrush.Get(), fluent::StepperGlyphStroke);
        draw->DrawLine(D2D1::Point2F(plusX, midY - half), D2D1::Point2F(plusX, midY + half),
            glyphBrush.Get(), fluent::StepperGlyphStroke);

        // 数值文本：居中在中段区域内，超出宽度按中段裁剪
        if (!m_valueLayout)
        {
            return;
        }

        DWRITE_TEXT_METRICS metrics{};
        m_valueLayout->GetMetrics(&metrics);
        const float middleLeft = bw;
        const float middleWidth = std::max(0.0f, contentW - bw * 2.0f);
        const float textX = middleLeft + (middleWidth - metrics.width) * 0.5f;
        const float textY = (contentH - metrics.height) * 0.5f;

        const Color textColor = enabled ? fluent::TextFillColorPrimary : fluent::TextFillColorDisabled;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(textColor), textBrush.GetAddressOf());

        draw->PushAxisAlignedClip(D2D1::RectF(middleLeft, 0.0f, middleLeft + middleWidth, contentH),
            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        draw->DrawTextLayout(D2D1::Point2F(textX, textY), m_valueLayout.Get(), textBrush.Get());
        draw->PopAxisAlignedClip();
    }

    void Stepper::OnPseudoClassChanged(PseudoClass, bool)
    {
        // 禁用后不能再保留按钮的悬停 / 按下反馈
        if (!IsEnabled())
        {
            m_hoverPart = Part::None;
            m_pressedPart = Part::None;
        }
        InvalidateRender();
    }

    //====================================================================
    // 指针
    //====================================================================

    void Stepper::OnPointerPressed(PointerArgs &args)
    {
        const Part part = PartAt(args.Position);
        m_pressedPart = part;
        m_hoverPart = part;
        SetPseudoClass(PseudoClass::Pressed, true);
        InvalidateRender();
    }

    void Stepper::OnPointerMoved(PointerArgs &args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver（变化时会触发重绘钩子）

        const Part hover = PartAt(args.Position);
        if (hover != m_hoverPart)
        {
            m_hoverPart = hover;
            InvalidateRender();
        }
    }

    void Stepper::OnPointerReleased(PointerArgs &args)
    {
        const Part pressed = m_pressedPart;
        const Part released = PartAt(args.Position);

        m_pressedPart = Part::None;
        m_hoverPart = released;

        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args); // 抬起后若仍在控件内，保持 hover

        // 只有「按下 → 在同一按钮上抬起」才步进
        if (!args.IsCanceled && pressed != Part::None && pressed == released)
        {
            StepBy(pressed == Part::Increase ? 1 : -1);
        }

        InvalidateRender();
    }

} // namespace gui
