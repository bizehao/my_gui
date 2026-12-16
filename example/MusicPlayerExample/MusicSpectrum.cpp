#include "MusicSpectrum.h"

#include <gui/Rendering/D2D.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace music
{
    namespace
    {
        using Microsoft::WRL::ComPtr;
        constexpr float Tau = 2 * std::numbers::pi_v<float>;

        void Glow(ID2D1DeviceContext& dc, D2D1_POINT_2F center, float rx, float ry, unsigned tint)
        {
            D2D1_GRADIENT_STOP stops[]{
                { 0, D2D1::ColorF(tint, .36f) }, { 1, D2D1::ColorF(tint, 0.f) }
            };
            ComPtr<ID2D1GradientStopCollection> colors;
            winrt::check_hresult(dc.CreateGradientStopCollection(stops, 2, &colors));
            ComPtr<ID2D1RadialGradientBrush> glow;
            winrt::check_hresult(dc.CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(center, { 0, 0 }, rx, ry), colors.Get(), &glow));
            dc.FillEllipse({ center, rx, ry }, glow.Get());
        }

        void Ribbons(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const Bands& levels)
        {
            // Interpolate neighbouring bins so the lines stay continuous as the peaks move.
            constexpr int steps = 160;
            std::array<float, steps + 1> envelope;
            for (int i = 0; i <= steps; ++i)
            {
                const float bin = i * (levels.size() - 1.f) / steps;
                const int k = static_cast<int>(bin);
                const auto smooth = [&](int j)
                {
                    float sum = 0;
                    for (int n = -2; n <= 2; ++n)
                        sum += (3 - std::abs(n)) * levels[std::clamp(j + n, 0, int(levels.size()) - 1)];
                    return sum / 9;
                };
                envelope[i] = std::lerp(smooth(k), smooth(k + 1), bin - k)
                    * std::sin(i * Tau * .5f / steps) * size.Height * .51f;
            }

            ComPtr<ID2D1Factory> factory;
            dc.GetFactory(&factory);
            for (int line = 0; line < 42; ++line)
            {
                const float t = line / 41.f;
                ComPtr<ID2D1PathGeometry> path;
                winrt::check_hresult(factory->CreatePathGeometry(&path));
                ComPtr<ID2D1GeometrySink> sink;
                winrt::check_hresult(path->Open(&sink));
                for (int i = 0; i <= steps; ++i)
                {
                    const float x = float(i) / steps;
                    const float wave = .72f * std::sin(Tau * (1.86f * x - .53f * t))
                        + .28f * std::sin(Tau * (3.f * x + .32f * t));
                    D2D1_POINT_2F p{ x * size.Width, size.Height * .5f + wave * envelope[i] };
                    if (!i) sink->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW);
                    else sink->AddLine(p);
                }
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                winrt::check_hresult(sink->Close());
                const bool edge = line == 0 || line == 41;
                brush->SetOpacity(edge ? .95f : .19f + .18f * std::abs(2 * t - 1));
                dc.DrawGeometry(path.Get(), brush, edge ? 1.8f : .95f);
            }
        }

        void Bars(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const Bands& levels)
        {
            const float stride = size.Width * .88f / levels.size();
            const float r = stride * .32f;
            const float y = size.Height * .74f;
            for (size_t i = 0; i < levels.size(); ++i)
            {
                const float x = size.Width * .06f + (i + .5f) * stride;
                const float h = 2 * r + size.Height * .65f * levels[i];
                brush->SetOpacity(1);
                dc.FillRoundedRectangle({ { x - r, y - h, x + r, y }, r, r }, brush);
                brush->SetOpacity(.20f);
                dc.FillRoundedRectangle({ { x - r, y + 5, x + r, y + 5 + h * .26f }, r, r }, brush);
            }
        }

        void Orbit(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const Bands& levels)
        {
            const D2D1_POINT_2F center{ size.Width / 2, size.Height / 2 };
            const float r = std::min(size.Width, size.Height) * .23f;
            for (int i = 0; i < 12; ++i)
            {
                const float radius = r * (.45f + i * .041f);
                brush->SetOpacity(.16f);
                dc.DrawEllipse({ center, radius, radius }, brush);
            }
            brush->SetOpacity(1);
            dc.FillEllipse({ center, r * .34f, r * .34f }, brush);
            ComPtr<ID2D1SolidColorBrush> hole;
            winrt::check_hresult(dc.CreateSolidColorBrush(D2D1::ColorF(0x151326), &hole));
            dc.FillEllipse({ center, r * .065f, r * .065f }, hole.Get());
            for (size_t i = 0; i < levels.size() * 2; ++i)
            {
                const float angle = i * Tau / (levels.size() * 2);
                const float level = levels[i < levels.size() ? i : levels.size() * 2 - i - 1];
                auto point = [&](float radius) -> D2D1_POINT_2F
                {
                    return { center.x + radius * std::sin(angle), center.y + radius * std::cos(angle) };
                };
                dc.DrawLine(point(r), point(r * (1.05f + level * .92f)), brush, r * .028f);
                dc.FillEllipse({ point(r * (1.12f + level * .92f)), 1.1f, 1.1f }, brush);
            }
        }
    }

    void Spectrum::Preview()
    {
        // Static style preview only while the library has no active track.
        m_preview = true;
        for (size_t i = 0; i < m_levels.size(); ++i)
        {
            const float t = i * Tau / m_levels.size();
            m_levels[i] = .57f + .17f * std::sin(3 * t + 2) + .13f * std::sin(7 * t) + .09f * std::cos(17 * t);
        }
        InvalidateRender();
    }

    void Spectrum::StyleIndex(int index)
    {
        m_style = index;
        InvalidateRender();
    }

    void Spectrum::Update(const Bands& bands)
    {
        if (m_preview)
        {
            m_levels.fill(0);
            m_preview = false;
        }
        for (size_t i = 0; i < bands.size(); ++i)
            m_levels[i] = std::lerp(m_levels[i], bands[i], bands[i] > m_levels[i] ? .65f : .19f);
        InvalidateRender();
    }

    void Spectrum::RenderOverride()
    {
        auto size = ContentSize();
        const auto [w, h] = size;
        gui::D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, w, h, DpiScale());
        if (!draw || w <= 0 || h <= 0) return;
        auto& dc = *draw.Context();
        Glow(dc, { w * .36f, h * .5f }, w * .36f, h * .50f, 0x633EDF);
        Glow(dc, { w * .64f, h * .5f }, w * .36f, h * .49f, 0xB63377);

        D2D1_GRADIENT_STOP stops[]{
            { 0, D2D1::ColorF(0x62CDFF) }, { .32f, D2D1::ColorF(0xA289FF) },
            { .56f, D2D1::ColorF(0xF5AEFA) }, { .77f, D2D1::ColorF(0xFF809F) },
            { 1, D2D1::ColorF(0xFFCA87) }
        };
        ComPtr<ID2D1GradientStopCollection> colors;
        winrt::check_hresult(dc.CreateGradientStopCollection(stops, 5, &colors));
        ComPtr<ID2D1LinearGradientBrush> brush;
        const float span = m_style == 2 ? std::min(h, w) : w;
        winrt::check_hresult(dc.CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({ (w - span) / 2, 0 }, { (w + span) / 2, 0 }),
            colors.Get(), &brush));
        for (int i = 1; i <= 108; ++i)
        {
            const float x = (i * 197 % 991) / 991.f;
            const float y = (i * i * 31 % 983) / 983.f;
            const float radius = .6f + .5f * (i % 3);
            brush->SetOpacity(.46f * std::sin(y * Tau * .5f));
            dc.FillEllipse({ { w * x, h * y }, radius, radius }, brush.Get());
        }
        switch (m_style)
        {
        case 0: Ribbons(dc, brush.Get(), size, m_levels); break;
        case 1: Bars(dc, brush.Get(), size, m_levels); break;
        case 2: Orbit(dc, brush.Get(), size, m_levels); break;
        }
    }
}
