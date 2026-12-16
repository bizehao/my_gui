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

        void Dots(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const SpectrumHistory& history)
        {
            const float dx = .9f * size.Width / history.front().size();
            const int rows = std::clamp(int(.43f * size.Height / std::max(dx, 1.f)), 4, 20);
            const float dy = .43f * size.Height / rows;
            const float radius = .37f * std::min(dx, dy);
            for (size_t i = 0; i < history.front().size(); ++i)
            {
                const float x = .05f * size.Width + (i + .5f) * dx;
                float peak = 0;
                for (size_t age = 0; age < history.size(); ++age)
                    peak = std::max(peak, history[age][i] - age * .012f);
                for (int j = -rows; j <= rows; ++j)
                {
                    const float y = .5f * size.Height + j * dy;
                    const float fill = std::clamp(1 + rows * history.front()[i] - std::abs(j), 0.f, 1.f);
                    const bool tip = std::abs(j) == std::lround(peak * rows);
                    const float r = radius * (tip ? 1.16f : .45f + .55f * fill);
                    brush->SetOpacity(tip ? 1.f : .12f + .68f * fill);
                    dc.FillEllipse({ { x, y }, r, r }, brush);
                }
            }
        }

        void Petals(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const SpectrumHistory& history)
        {
            const float radius = .47f * std::min(size.Width, size.Height);
            ComPtr<ID2D1Factory> factory;
            dc.GetFactory(&factory);
            for (int age = int(history.size()) - 1; age >= 0; --age)
            {
                const auto& bins = history[age];
                const float t = float(age) / (history.size() - 1);
                ComPtr<ID2D1PathGeometry> path;
                winrt::check_hresult(factory->CreatePathGeometry(&path));
                ComPtr<ID2D1GeometrySink> sink;
                winrt::check_hresult(path->Open(&sink));
                for (int j = 0; j < 256; ++j)
                {
                    const float a = Tau * j / 256;
                    const int k = j / 4;
                    auto smooth = [&](int i) {
                        return .25f * (bins[(i+63)%64] + 2*bins[i%64] + bins[(i+1)%64]);
                    };
                    const float v = std::lerp(smooth(k), smooth(k+1), (j % 4) * .25f);
                    const float petal = .5f + .5f * std::cos(8*a);
                    const float r = radius * (.15f + (.22f + .63f*v) * (.25f + .75f*petal)) * (1 - .5f*t);
                    const float angle = a + .66f*t;
                    D2D1_POINT_2F p{ size.Width/2 + r*std::cos(angle), size.Height/2 + r*std::sin(angle) };
                    if (j == 0) sink->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW);
                    else sink->AddLine(p);
                }
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                winrt::check_hresult(sink->Close());
                brush->SetOpacity(age == 0 ? 1.f : .55f - .4f*t);
                dc.DrawGeometry(path.Get(), brush, age == 0 ? 2.f : 1.f);
            }
        }

        void Waterfall(ID2D1DeviceContext& dc, gui::Size size, const SpectrumHistory& history)
        {
            constexpr unsigned colors[]{ 0x221E40, 0x543094, 0xD43F73, 0xFF893D, 0xFFF0A6 };
            const float dx = size.Width * .9f / history.front().size();
            const float dy = size.Height * .78f / history.size();
            ComPtr<ID2D1SolidColorBrush> brush;
            winrt::check_hresult(dc.CreateSolidColorBrush(D2D1::ColorF(colors[0]), &brush));
            for (size_t age = 0; age < history.size(); ++age)
            {
                const float y = .11f * size.Height + age * dy;
                for (size_t i = 0; i < history[age].size(); ++i)
                {
                    const float x = .05f * size.Width + i * dx;
                    const float value = 4 * std::clamp(history[age][i], 0.f, 1.f);
                    const int k = std::min(int(value), 3);
                    const D2D1::ColorF a(colors[k]), b(colors[k+1]);
                    brush->SetColor(D2D1::ColorF(std::lerp(a.r,b.r,value-k), std::lerp(a.g,b.g,value-k),
                        std::lerp(a.b,b.b,value-k), 1 - .65f * age / history.size()));
                    dc.FillRectangle({ x, y, x + .93f*dx, y + .93f*dy }, brush.Get());
                }
            }
        }

        void Shockwave(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const Bands& levels,
            Rhythm pulse, float seconds)
        {
            const D2D1_POINT_2F center{ size.Width/2, size.Height/2 };
            const float r = .46f * std::min(size.Width, size.Height);
            const float hit = pulse.Impact();
            Glow(dc, center, r, r, 0xFE3859);
            for (float scale : { 1.f, .84f, .68f })
            {
                const float front = r * (.38f + .62f * (1-hit) * scale);
                brush->SetOpacity(.06f + .85f * std::sqrt(hit) * scale);
                dc.DrawEllipse({ center, front, front }, brush, 1 + 3*hit*scale);
            }
            for (int i = 0; i < 128; ++i)
            {
                const float a = Tau * i / 128 + .23f*seconds;
                const float v = levels[i < 64 ? i : 127-i];
                auto point = [&](float k) -> D2D1_POINT_2F {
                    return { center.x + r*k*std::sin(a), center.y + r*k*std::cos(a) };
                };
                const float start = .26f + .18f*hit;
                const float end = start + .05f + v*(.24f + .16f*hit);
                brush->SetOpacity(.55f + .45f*v);
                dc.DrawLine(point(start), point(end), brush, r*(i%4 ? .009f : .024f));
                const float spark = 1 + 2*pulse.high;
                dc.FillEllipse({ point(end+.06f+.07f*pulse.high), spark, spark }, brush);
            }
            const float core = r*(.10f + .13f*hit);
            brush->SetOpacity(1);
            dc.DrawEllipse({ center, core, core }, brush, r*(.025f+.045f*hit));
            dc.FillEllipse({ center, core*.58f, core*.58f }, brush);
        }

        void Lightning(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size, const Bands& levels,
            Rhythm pulse, float seconds)
        {
            const float hit = std::max(pulse.Impact(), pulse.high);
            const float h = size.Height;
            Glow(dc, {size.Width/2, h/2}, size.Width*.45f, h*(.08f+.32f*hit), 0x496CFF);
            for (int bolt = 3; bolt >= 0; --bolt)
            {
                D2D1_POINT_2F last{};
                for (int j = 0; j <= 192; ++j)
                {
                    const float t = j/192.f;
                    const float v = levels[std::min(j/3,63)];
                    const float phase = j*.12f + seconds*4 + bolt*.8f;
                    const float noise = .58f*std::sin(phase) + .27f*std::sin(phase*3.1f)
                        + .15f*std::sin(phase*12.7f + pulse.high*3);
                    const float amp = (.035f + v*.21f + .21f*hit)*std::sin(t*Tau/2);
                    const D2D1_POINT_2F p{ size.Width*(.066f+.868f*t), h*(.5f+amp*noise) };
                    if (j)
                    {
                        brush->SetOpacity(.045f + .08f*hit);
                        dc.DrawLine(last,p,brush,4+4*hit);
                        brush->SetOpacity(bolt == 0 ? 1.f : .23f+.42f*hit);
                        dc.DrawLine(last,p,brush,bolt == 0 ? 1.8f+hit : .9f);
                    }
                    last = p;
                }
            }
            for (float x : { .066f, .934f })
            {
                const float r = std::min(size.Width,h)*(.019f+.014f*hit);
                brush->SetOpacity(1);
                dc.FillEllipse({ {size.Width*x,h/2},r,r }, brush);
                dc.DrawEllipse({ {size.Width*x,h/2},r*1.6f,r*1.6f }, brush, 2);
            }
        }

        void Pads(ID2D1DeviceContext& dc, gui::Size size, const Bands& levels, Rhythm pulse)
        {
            constexpr unsigned colors[]{ 0xFF4763, 0xFFA046, 0x43F9BE, 0x3BB5FF };
            const float step = std::min(size.Width*.114f, size.Height*.216f);
            ComPtr<ID2D1SolidColorBrush> brush;
            winrt::check_hresult(dc.CreateSolidColorBrush(D2D1::ColorF(colors[0]), &brush));
            for (int i = 0; i < 32; ++i)
            {
                const int row = i / 8;
                const float x = size.Width/2 + (i%8-3.5f)*step;
                const float y = size.Height/2 + (1.5f-row)*step;
                const float v = std::max(levels[2*i],levels[2*i+1]);
                const float hit = row == 0 ? pulse.bass : (row == 3 ? pulse.high : pulse.mid);
                const float power = std::min(1.f, v*v + hit*(.24f + .65f*v));
                const float r = step * (.36f + .095f*power);
                const float corner = step*.085f;
                const D2D1_ROUNDED_RECT pad{ { x-r,y-r,x+r,y+r }, corner,corner };
                brush->SetColor(D2D1::ColorF(colors[row]));
                brush->SetOpacity(.09f + .87f*power);
                dc.FillRoundedRectangle(pad, brush.Get());
                brush->SetOpacity(.45f + .55f*power);
                dc.DrawRoundedRectangle(pad, brush.Get(), step*.024f);
                brush->SetColor(D2D1::ColorF(0xFFFFFF, .12f+.8f*power));
                dc.DrawLine({x-r*.6f,y+r*.65f},{x+r*(1.2f*v-.6f),y+r*.65f},brush.Get(),step*.043f);
            }
        }

        // Each stored frame launches a fan of particles at its measured impulse strength.
        void Fountain(ID2D1DeviceContext& dc, ID2D1Brush* brush, gui::Size size,
            const SpectrumHistory& history, std::span<const Rhythm> pulses)
        {
            const auto [w,h] = size;
            Glow(dc, {w/2,h*.85f}, w*.34f,h*.24f,0xF8574B);
            for (size_t age = 0; age < history.size(); ++age)
            {
                const float t = (age + .5f) / history.size();
                const auto hit = pulses[age].Impact();
                for (int i = 0; i < 64; ++i)
                {
                    const float v = history[age][i];
                    const float speed = .16f + .45f*v + .39f*hit;
                    const float spread = (i-31.5f)/32;
                    const float vx = spread * (.32f + .29f*speed);
                    const float vy = 3.05f * speed * (1-.42f*spread*spread);
                    auto position = [&](float s) -> D2D1_POINT_2F {
                        return { w*(.5f+vx*s), h*(.87f - vy*s + 2.85f*s*s) };
                    };
                    const auto p = position(t);
                    if (p.y > .93f*h) continue;
                    const float r = .7f + 1.8f*v + 1.5f*pulses[age].high;
                    brush->SetOpacity((.08f+.4f*speed)*(1-t));
                    dc.DrawLine(position(t-.022f),p,brush,r);
                    brush->SetOpacity(std::min(1.f,.12f+speed));
                    dc.FillEllipse({p,r,r},brush);
                }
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
        m_seconds = 0;
        for (size_t row = 0; row < m_history.size(); ++row)
        {
            m_pulses[row] = { .82f * std::exp(-.22f * float(row % 12)), .65f, .52f };
            auto& levels = m_history[row];
            for (size_t i = 0; i < levels.size(); ++i)
            {
                const float t = i * Tau / levels.size() + row * .032f;
                levels[i] = .57f + .17f * std::sin(3 * t + 2) + .13f * std::sin(7 * t) + .09f * std::cos(17 * t);
            }
        }
        if (Visibility() == gui::Visibility::Visible) InvalidateRender();
    }

    void Spectrum::StyleIndex(int index)
    {
        m_style = index;
        InvalidateRender();
    }

    void Spectrum::ClearHistory()
    {
        m_history = {};
        m_pulses = {};
        m_seconds = 0;
        m_flux = {};
        m_cooldown = {};
        m_previous = {};
        m_preview = false;
        if (Visibility() == gui::Visibility::Visible) InvalidateRender();
    }

    void Spectrum::Update(const Bands& bands, double seconds)
    {
        if (m_preview || seconds < m_seconds || seconds - m_seconds > 1.) ClearHistory();
        const float dt = static_cast<float>(std::clamp(seconds - m_seconds, 0., 1.));
        m_seconds = seconds;
        // Positive spectral flux before smoothing. Track the background separately
        // below 150 Hz, from 150 Hz to 2 kHz, and above 2 kHz.
        auto onset = [&](int zone, int first, int end, float previous, float decay)
        {
            float flux = 0;
            for (int i = first; i < end; ++i)
            {
                const float rise = std::max(0.f, bands[i] - m_previous[i]);
                flux += rise * rise * bands[i];
            }
            flux = std::sqrt(flux / (end - first));
            const float threshold = .013f + 1.55f * m_flux[zone];
            m_flux[zone] = std::lerp(m_flux[zone], flux, 1.f - std::exp(-dt * 2.f));
            m_cooldown[zone] -= dt;
            float pulse = previous * std::exp(-dt / decay);
            if (flux > threshold && m_cooldown[zone] <= 0)
            {
                m_cooldown[zone] = decay * .85f;
                pulse = std::max(pulse, std::min(1.f, .42f + 9 * (flux - threshold)));
            }
            return pulse;
        };
        const auto last = Pulse();
        std::move_backward(m_pulses.begin(), m_pulses.end() - 1, m_pulses.end());
        m_pulses.front() = { onset(0, 0, 16, last.bass, .155f), onset(1, 16, 42, last.mid, .112f),
            onset(2, 42, 64, last.high, .078f) };
        m_previous = bands;
        std::move_backward(m_history.begin(), m_history.end() - 1, m_history.end());
        auto& levels = m_history.front();
        for (size_t i = 0; i < bands.size(); ++i)
            levels[i] = std::lerp(levels[i], bands[i], bands[i] > levels[i] ? .65f : .19f);
        if (Visibility() == gui::Visibility::Visible) InvalidateRender();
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
        const float span = (m_style == 2 || m_style == 4) ? std::min(h, w) : w;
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
        case 0: Ribbons(dc, brush.Get(), size, m_history.front()); break;
        case 1: Bars(dc, brush.Get(), size, m_history.front()); break;
        case 2: Orbit(dc, brush.Get(), size, m_history.front()); break;
        case 3: Dots(dc, brush.Get(), size, m_history); break;
        case 4: Petals(dc, brush.Get(), size, m_history); break;
        case 5: Waterfall(dc, size, m_history); break;
        case 6: Shockwave(dc, brush.Get(), size, m_history.front(), Pulse(), float(m_seconds)); break;
        case 7: Lightning(dc, brush.Get(), size, m_history.front(), Pulse(), float(m_seconds)); break;
        case 8: Pads(dc, size, m_history.front(), Pulse()); break;
        case 9: Fountain(dc, brush.Get(), size, m_history, m_pulses); break;
        }
    }
}
