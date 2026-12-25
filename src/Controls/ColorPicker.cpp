#include "gui/Controls/ColorPicker.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gui
{
    namespace
    {
        struct Hsv
        {
            float hue;
            float saturation;
            float value;
        };

        /// RGB → HSV：hue ∈ [0,360)，saturation / value ∈ [0,1]
        Hsv RgbToHsv(gui::Color color)
        {
            const float r = color.R / 255.0f;
            const float g = color.G / 255.0f;
            const float b = color.B / 255.0f;
            const float maxValue = std::max({ r, g, b });
            const float minValue = std::min({ r, g, b });
            const float delta = maxValue - minValue;

            Hsv hsv{ 0.0f, maxValue > 0.0f ? delta / maxValue : 0.0f, maxValue };
            if (delta > 1e-6f)
            {
                if (maxValue == r)
                {
                    hsv.hue = 60.0f * std::fmod((g - b) / delta, 6.0f);
                }
                else if (maxValue == g)
                {
                    hsv.hue = 60.0f * ((b - r) / delta + 2.0f);
                }
                else
                {
                    hsv.hue = 60.0f * ((r - g) / delta + 4.0f);
                }
                if (hsv.hue < 0.0f)
                {
                    hsv.hue += 360.0f;
                }
            }
            return hsv;
        }

        /// HSV → RGB
        gui::Color HsvToRgb(float hue, float saturation, float value, uint8_t alpha)
        {
            hue = std::fmod(hue, 360.0f);
            if (hue < 0.0f)
            {
                hue += 360.0f;
            }
            saturation = std::clamp(saturation, 0.0f, 1.0f);
            value = std::clamp(value, 0.0f, 1.0f);

            const float chroma = value * saturation;
            const float x = chroma * (1.0f - std::abs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
            const float minValue = value - chroma;

            float r = 0.0f, g = 0.0f, b = 0.0f;
            switch (static_cast<int>(hue / 60.0f) % 6)
            {
            case 0: r = chroma; g = x; break;
            case 1: r = x; g = chroma; break;
            case 2: g = chroma; b = x; break;
            case 3: g = x; b = chroma; break;
            case 4: r = x; b = chroma; break;
            default: r = chroma; b = x; break;
            }

            const auto channel = [minValue](float c)
            {
                return static_cast<uint8_t>(std::lround(std::clamp(c + minValue, 0.0f, 1.0f) * 255.0f));
            };
            return gui::Color{ alpha, channel(r), channel(g), channel(b) };
        }

        /// 线性渐变画刷（渐变坐标系取绝对 DIP 坐标）
        void CreateLinearGradient(ID2D1DeviceContext *dc, D2D1_POINT_2F start, D2D1_POINT_2F end,
            std::vector<D2D1_GRADIENT_STOP> stops,
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> &brush)
        {
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
            if (FAILED(dc->CreateGradientStopCollection(stops.data(),
                static_cast<UINT32>(stops.size()), collection.GetAddressOf())))
            {
                return;
            }
            dc->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(start, end), collection.Get(), brush.GetAddressOf());
        }

        D2D1_RECT_F ToD2DRect(const Rect &rect)
        {
            return D2D1::RectF(rect.X, rect.Y, rect.X + rect.Width, rect.Y + rect.Height);
        }

        bool Contains(const Rect &rect, float x, float y, float slopX = 0.0f, float slopY = 0.0f)
        {
            return rect.Width > 0.0f && rect.Height > 0.0f &&
                x >= rect.X - slopX && x < rect.X + rect.Width + slopX &&
                y >= rect.Y - slopY && y < rect.Y + rect.Height + slopY;
        }
    } // namespace

    //====================================================================
    // 依赖属性
    //====================================================================

    const DependencyProperty &ColorPicker::ColorProperty()
    {
        static const auto p = DependencyProperty::Register<gui::Color, ColorPicker>(L"Color",
            gui::Color{ 0xFF, 0x00, 0x00, 0x00 },
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &e)
            {
                auto &c = static_cast<ColorPicker &>(d);
                c.m_color = std::any_cast<gui::Color>(e.NewValue);
                // 内部由 HSV 写入的颜色不要再反推 HSV：8 位 RGB 往返会带来量化误差，
                // 色域拖动时色相会被反复微调，表现为色相滑条标记自行移动。
                if (!c.m_internalColorUpdate)
                {
                    c.SyncHsvFromColor();
                }
                c.InvalidateRender();
                c.m_colorChanged(c.m_color);
            });
        return p;
    }

    const DependencyProperty &ColorPicker::IsAlphaEnabledProperty()
    {
        static const auto p = DependencyProperty::Register<bool, ColorPicker>(L"IsAlphaEnabled", true,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &)
            {
                auto &c = static_cast<ColorPicker &>(d);
                // 滑条显隐会改变内部布局与整理尺寸
                c.InvalidateMeasure();
                c.InvalidateRender();
            });
        return p;
    }

    ColorPicker::ColorPicker()
    {
        MinWidth(DimensionValue::Point(fluent::ColorPickerMinWidth));
        MinHeight(DimensionValue::Point(fluent::ColorPickerMinHeight));
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ColorPickerCornerRadius);
        Padding(gui::LengthThickness::All(gui::LengthValue::Point(fluent::ColorPickerPadding)));
        ApplyTypeDefaultStyle(fluent::ColorPickerStyle());
        SyncHsvFromColor();
    }

    ColorPicker::~ColorPicker() = default;

    void ColorPicker::ApplyThemeDefaults()
    {
        // 主题切换：外框底色 / 描边取当前主题值，写入默认值层
        ApplyTypeDefaultStyle(fluent::ColorPickerStyle());
    }

    //====================================================================
    // 颜色
    //====================================================================

    void ColorPicker::Color(gui::Color value)
    {
        SetValue(ColorProperty(), value);
    }

    gui::Color ColorPicker::Color() const noexcept
    {
        return GetValue<gui::Color>(ColorProperty());
    }

    void ColorPicker::IsAlphaEnabled(bool value)
    {
        SetValue(IsAlphaEnabledProperty(), value);
    }

    bool ColorPicker::IsAlphaEnabled() const noexcept
    {
        return GetValue<bool>(IsAlphaEnabledProperty());
    }

    winrt::event_token ColorPicker::ColorChanged(winrt::delegate<gui::Color> e)
    {
        return m_colorChanged.add(std::move(e));
    }

    void ColorPicker::ColorChanged(winrt::event_token token)
    {
        m_colorChanged.remove(token);
    }

    void ColorPicker::SyncHsvFromColor()
    {
        const Hsv hsv = RgbToHsv(m_color);
        // 灰 / 黑状态下色相没有意义，保留用户上一次选择的色相，
        // 否则从黑色拖明度时会跳回红色。
        if (hsv.saturation > 1e-4f)
        {
            m_hue = hsv.hue;
        }
        m_saturation = hsv.saturation;
        m_value = hsv.value;
    }

    void ColorPicker::ApplyHsv()
    {
        SetColorInternal(HsvToRgb(m_hue, m_saturation, m_value, m_color.A));
        // 颜色未变化（例如黑色下拖色相）时依赖属性不会回调，这里仍需重画标记
        InvalidateRender();
    }

    void ColorPicker::SetColorInternal(gui::Color value)
    {
        m_internalColorUpdate = true;
        SetValue(ColorProperty(), value);
        m_internalColorUpdate = false;
    }

    //====================================================================
    // 布局
    //====================================================================

    ColorPicker::PickerLayout ColorPicker::ComputeLayout(Size content) const
    {
        PickerLayout layout{};

        const bool alpha = IsAlphaEnabled();
        const float barWidth = fluent::ColorPickerBarWidth;
        const float gap = fluent::ColorPickerBarGap;
        const float bars = alpha ? barWidth * 2.0f + gap * 2.0f : barWidth + gap;

        // 色域始终是正方形，边长取内容高度与剩余宽度的较小值
        const float side = std::min(content.Height, content.Width - bars);
        if (side <= 0.0f)
        {
            return layout;
        }

        const float groupWidth = side + bars;
        const float x = (content.Width - groupWidth) * 0.5f;
        const float y = (content.Height - side) * 0.5f;

        layout.spectrum = Rect{ x, y, side, side };
        layout.hue = Rect{ x + side + gap, y, barWidth, side };
        if (alpha)
        {
            layout.alpha = Rect{ layout.hue.X + barWidth + gap, y, barWidth, side };
        }
        return layout;
    }

    ColorPicker::Part ColorPicker::PartAt(Point pointLocal) const
    {
        const Size content = ContentSize();
        const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
        const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;
        if (x < 0.0f || y < 0.0f || x >= content.Width || y >= content.Height)
        {
            return Part::None;
        }

        const PickerLayout layout = ComputeLayout(content);
        if (Contains(layout.spectrum, x, y))
        {
            return Part::Spectrum;
        }
        // 滑条很窄，横向放宽一点便于抓取
        if (Contains(layout.hue, x, y, fluent::ColorPickerBarGap * 0.5f, 0.0f))
        {
            return Part::Hue;
        }
        if (IsAlphaEnabled() && Contains(layout.alpha, x, y, fluent::ColorPickerBarGap * 0.5f, 0.0f))
        {
            return Part::Alpha;
        }
        return Part::None;
    }

    void ColorPicker::UpdateColorFromPosition(Part part, Point pointLocal)
    {
        const Size content = ContentSize();
        const PickerLayout layout = ComputeLayout(content);
        const float x = static_cast<float>(pointLocal.X) - m_contentBounds.X;
        const float y = static_cast<float>(pointLocal.Y) - m_contentBounds.Y;

        switch (part)
        {
        case Part::Spectrum:
        {
            if (layout.spectrum.Width <= 0.0f || layout.spectrum.Height <= 0.0f)
            {
                return;
            }
            m_saturation = std::clamp((x - layout.spectrum.X) / layout.spectrum.Width, 0.0f, 1.0f);
            m_value = 1.0f - std::clamp((y - layout.spectrum.Y) / layout.spectrum.Height, 0.0f, 1.0f);
            ApplyHsv();
            break;
        }
        case Part::Hue:
        {
            if (layout.hue.Height <= 0.0f)
            {
                return;
            }
            m_hue = std::clamp((y - layout.hue.Y) / layout.hue.Height, 0.0f, 1.0f) * 360.0f;
            ApplyHsv();
            break;
        }
        case Part::Alpha:
        {
            if (layout.alpha.Height <= 0.0f)
            {
                return;
            }
            const float t = std::clamp((y - layout.alpha.Y) / layout.alpha.Height, 0.0f, 1.0f);
            SetColorInternal(Colors::WithAlpha(m_color, static_cast<uint8_t>(std::lround(t * 255.0f))));
            InvalidateRender();
            break;
        }
        default:
            break;
        }
    }

    //====================================================================
    // Measure
    //====================================================================

    Size ColorPicker::MeasureOverride(const MeasureConstraints &constraints)
    {
        const float barWidth = fluent::ColorPickerBarWidth;
        const float gap = fluent::ColorPickerBarGap;
        const float bars = IsAlphaEnabled() ? barWidth * 2.0f + gap * 2.0f : barWidth + gap;

        float width = fluent::ColorPickerSpectrumSize + bars;
        float height = fluent::ColorPickerSpectrumSize;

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

    void ColorPicker::RenderOverride()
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

        const PickerLayout layout = ComputeLayout(content);
        if (layout.spectrum.Width <= 0.0f || layout.spectrum.Height <= 0.0f)
        {
            return;
        }

        const float spectrumRadius = fluent::ColorPickerSpectrumCornerRadius;
        const float barRadius = fluent::ColorPickerBarCornerRadius;
        const D2D1_ROUNDED_RECT spectrumRect{ ToD2DRect(layout.spectrum), spectrumRadius, spectrumRadius };
        const D2D1_ROUNDED_RECT hueRect{ ToD2DRect(layout.hue), barRadius, barRadius };
        const D2D1_ROUNDED_RECT alphaRect{ ToD2DRect(layout.alpha), barRadius, barRadius };

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerBorderColor),
            borderBrush.GetAddressOf());

        //==================== 饱和度 / 明度色域 ====================

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hueFill;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(HsvToRgb(m_hue, 1.0f, 1.0f, 255)),
            hueFill.GetAddressOf());
        draw->FillRoundedRectangle(spectrumRect, hueFill.Get());

        // 横向白色渐变：左端饱和度为 0
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> saturationBrush;
        CreateLinearGradient(draw.Context(),
            D2D1::Point2F(layout.spectrum.X, layout.spectrum.Y),
            D2D1::Point2F(layout.spectrum.X + layout.spectrum.Width, layout.spectrum.Y),
            {
                { 0.0f, Colors::ToD2DColor(Colors::FromRgb(0xFF, 0xFF, 0xFF)) },
                { 1.0f, Colors::ToD2DColor(Colors::WithAlpha(Colors::White(), static_cast<uint8_t>(0))) },
            },
            saturationBrush);
        if (saturationBrush)
        {
            draw->FillRoundedRectangle(spectrumRect, saturationBrush.Get());
        }

        // 纵向黑色渐变：下端明度为 0
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> valueBrush;
        CreateLinearGradient(draw.Context(),
            D2D1::Point2F(layout.spectrum.X, layout.spectrum.Y),
            D2D1::Point2F(layout.spectrum.X, layout.spectrum.Y + layout.spectrum.Height),
            {
                { 0.0f, Colors::ToD2DColor(Colors::WithAlpha(Colors::Black(), static_cast<uint8_t>(0))) },
                { 1.0f, Colors::ToD2DColor(Colors::Black()) },
            },
            valueBrush);
        if (valueBrush)
        {
            draw->FillRoundedRectangle(spectrumRect, valueBrush.Get());
        }

        draw->DrawRoundedRectangle(spectrumRect, borderBrush.Get(), 1.0f);

        //==================== 色相滑条 ====================

        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> hueBrush;
        CreateLinearGradient(draw.Context(),
            D2D1::Point2F(layout.hue.X, layout.hue.Y),
            D2D1::Point2F(layout.hue.X, layout.hue.Y + layout.hue.Height),
            {
                { 0.0f, Colors::ToD2DColor(Colors::Red()) },
                { 1.0f / 6.0f, Colors::ToD2DColor(Colors::Yellow()) },
                { 2.0f / 6.0f, Colors::ToD2DColor(Colors::Green()) },
                { 3.0f / 6.0f, Colors::ToD2DColor(Colors::Cyan()) },
                { 4.0f / 6.0f, Colors::ToD2DColor(Colors::Blue()) },
                { 5.0f / 6.0f, Colors::ToD2DColor(Colors::Magenta()) },
                { 1.0f, Colors::ToD2DColor(Colors::Red()) },
            },
            hueBrush);
        if (hueBrush)
        {
            draw->FillRoundedRectangle(hueRect, hueBrush.Get());
        }
        draw->DrawRoundedRectangle(hueRect, borderBrush.Get(), 1.0f);

        //==================== 透明度滑条 ====================

        if (IsAlphaEnabled())
        {
            // 棋盘格用圆角几何做图层遮罩，避免溢出到圆角外
            Microsoft::WRL::ComPtr<ID2D1Factory> factory;
            draw->GetFactory(factory.GetAddressOf());
            Microsoft::WRL::ComPtr<ID2D1RoundedRectangleGeometry> mask;
            if (factory && SUCCEEDED(factory->CreateRoundedRectangleGeometry(alphaRect, mask.GetAddressOf())))
            {
                const D2D1_LAYER_PARAMETERS layerParams = D2D1::LayerParameters(D2D1::InfiniteRect(), mask.Get());
                draw->PushLayer(layerParams, nullptr);

                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> checkerBrush;
                draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerCheckerLight),
                    checkerBrush.GetAddressOf());

                const float checker = fluent::ColorPickerCheckerSize;
                const int columns = static_cast<int>(std::ceil(layout.alpha.Width / checker));
                const int rows = static_cast<int>(std::ceil(layout.alpha.Height / checker));
                for (int row = 0; row < rows; ++row)
                {
                    for (int column = 0; column < columns; ++column)
                    {
                        const bool dark = ((row + column) % 2) == 0;
                        checkerBrush->SetColor(Colors::ToD2DColor(dark
                            ? fluent::ColorPickerCheckerDark
                            : fluent::ColorPickerCheckerLight));

                        const float left = layout.alpha.X + column * checker;
                        const float top = layout.alpha.Y + row * checker;
                        draw->FillRectangle(D2D1::RectF(left, top,
                            std::min(left + checker, layout.alpha.X + layout.alpha.Width),
                            std::min(top + checker, layout.alpha.Y + layout.alpha.Height)),
                            checkerBrush.Get());
                    }
                }
                draw->PopLayer();
            }

            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> alphaBrush;
            CreateLinearGradient(draw.Context(),
                D2D1::Point2F(layout.alpha.X, layout.alpha.Y),
                D2D1::Point2F(layout.alpha.X, layout.alpha.Y + layout.alpha.Height),
                {
                    { 0.0f, Colors::ToD2DColor(Colors::WithAlpha(m_color, static_cast<uint8_t>(0))) },
                    { 1.0f, Colors::ToD2DColor(Colors::WithAlpha(m_color, static_cast<uint8_t>(255))) },
                },
                alphaBrush);
            if (alphaBrush)
            {
                draw->FillRoundedRectangle(alphaRect, alphaBrush.Get());
            }
            draw->DrawRoundedRectangle(alphaRect, borderBrush.Get(), 1.0f);
        }

        //==================== 标记 ====================

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> whiteBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> outlineBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barFillBrush;
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barBorderBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(Colors::White()), whiteBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerThumbOutline),
            outlineBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerBarThumbFill),
            barFillBrush.GetAddressOf());
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerBarThumbBorder),
            barBorderBrush.GetAddressOf());

        // 色域：白色内圈 + 深色外圈，任何底色下都能看清
        // 中心按半径内缩，拖到边缘时标记也完整显示，不会被绘制表面裁掉
        const float thumbRadius = fluent::ColorPickerThumbRadius;
        const float insetX = std::min(thumbRadius, layout.spectrum.Width * 0.5f);
        const float insetY = std::min(thumbRadius, layout.spectrum.Height * 0.5f);
        const float spectrumX = std::clamp(
            layout.spectrum.X + m_saturation * layout.spectrum.Width,
            layout.spectrum.X + insetX, layout.spectrum.X + layout.spectrum.Width - insetX);
        const float spectrumY = std::clamp(
            layout.spectrum.Y + (1.0f - m_value) * layout.spectrum.Height,
            layout.spectrum.Y + insetY, layout.spectrum.Y + layout.spectrum.Height - insetY);

        const D2D1_ELLIPSE outer{ D2D1::Point2F(spectrumX, spectrumY), thumbRadius, thumbRadius };
        const D2D1_ELLIPSE inner{ D2D1::Point2F(spectrumX, spectrumY), thumbRadius - 1.5f, thumbRadius - 1.5f };
        draw->DrawEllipse(outer, outlineBrush.Get(), 1.5f);
        draw->DrawEllipse(inner, whiteBrush.Get(), 2.0f);

        // 滑条：横向胶囊标记（白底 + 1px 中性描边），两端内缩避免描边被裁掉
        const float halfThickness = fluent::ColorPickerBarThumbThickness * 0.5f;
        const auto drawBarThumb = [&](const Rect &bar, float t)
        {
            const float inset = std::min(halfThickness + 1.0f, bar.Height * 0.5f);
            const float centerY = bar.Y + inset +
                std::clamp(t, 0.0f, 1.0f) * std::max(0.0f, bar.Height - inset * 2.0f);
            const D2D1_ROUNDED_RECT thumb{
                D2D1::RectF(bar.X - 2.0f, centerY - halfThickness,
                    bar.X + bar.Width + 2.0f, centerY + halfThickness),
                halfThickness, halfThickness };
            draw->FillRoundedRectangle(thumb, barFillBrush.Get());
            draw->DrawRoundedRectangle(thumb, barBorderBrush.Get(),
                fluent::ColorPickerBarThumbBorderThickness);
        };

        drawBarThumb(layout.hue, m_hue / 360.0f);
        if (IsAlphaEnabled())
        {
            drawBarThumb(layout.alpha, m_color.A / 255.0f);
        }

        // 禁用态：内容区盖一层半透明白，与按钮 / 输入框的禁用观感保持一致
        if (!IsEnabled())
        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> disabledBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(fluent::ColorPickerDisabledOverlay),
                disabledBrush.GetAddressOf());
            draw->FillRectangle(D2D1::RectF(0.0f, 0.0f, content.Width, content.Height),
                disabledBrush.Get());
        }
    }

    //====================================================================
    // 指针
    //====================================================================

    void ColorPicker::OnPointerPressed(PointerArgs &args)
    {
        const Part part = PartAt(args.Position);
        if (part == Part::None)
        {
            return;
        }
        m_activePart = part;
        SetPseudoClass(PseudoClass::Pressed, true);
        UpdateColorFromPosition(part, args.Position);
    }

    void ColorPicker::OnPointerMoved(PointerArgs &args)
    {
        Control::OnPointerMoved(args); // 维护 PointerOver

        if (m_activePart != Part::None)
        {
            UpdateColorFromPosition(m_activePart, args.Position);
        }
    }

    void ColorPicker::OnPointerReleased(PointerArgs &args)
    {
        if (m_activePart != Part::None)
        {
            if (!args.IsCanceled)
            {
                UpdateColorFromPosition(m_activePart, args.Position);
            }
            m_activePart = Part::None;
        }
        SetPseudoClass(PseudoClass::Pressed, false);
        Control::OnPointerMoved(args);
    }
} // namespace gui
