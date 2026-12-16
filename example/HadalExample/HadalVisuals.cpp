#include "HadalVisuals.h"

#include <gui/Util/Colors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

namespace hadal
{
    namespace
    {
        using Microsoft::WRL::ComPtr;
        constexpr auto Pi = std::numbers::pi_v<float>;
        constexpr auto Tau = 2.0f * Pi;
        constexpr std::array contacts{
            Echo{ 7, L"Ridge return", 53, 1430, 82, Cyan },
            Echo{ 12, L"Sediment plume", 131, 1140, 68, Amber },
            Echo{ 19, L"Bottom scatter", 230, 1620, 57, Blue },
            Echo{ 24, L"Near-field return", 312, 690, 76, Cyan },
            Echo{ 28, L"Water column", 185, 840, 49, Blue },
            Echo{ 31, L"Slope reflection", 274, 1310, 72, Amber },
        };

        ComPtr<ID2D1SolidColorBrush> Brush(ID2D1DeviceContext& dc, gui::Color color)
        {
            ComPtr<ID2D1SolidColorBrush> brush;
            winrt::check_hresult(dc.CreateSolidColorBrush(gui::Colors::ToD2DColor(color), brush.GetAddressOf()));
            return brush;
        }

        void Color(ID2D1SolidColorBrush& brush, gui::Color color)
        {
            brush.SetColor(gui::Colors::ToD2DColor(color));
        }

        gui::Color Alpha(gui::Color color, unsigned alpha)
        {
            color.A = static_cast<uint8_t>(alpha);
            return color;
        }

        D2D1_POINT_2F Polar(D2D1_POINT_2F origin, float angle, float radius)
        {
            return { origin.x + std::sin(angle) * radius, origin.y - std::cos(angle) * radius };
        }

        struct Scope
        {
            D2D1_POINT_2F center;
            float radius;

            explicit Scope(gui::Size size)
                : center{ size.Width * 0.51f, size.Height * 0.53f },
                  radius(std::max(1.0f, std::min(size.Height * 0.397f, size.Width * 0.33f))) {}

            D2D1_POINT_2F Position(const Echo& echo, int range) const
            {
                return Polar(center, echo.bearing * Pi / 180.0f, radius * echo.meters / (1000.0f * range));
            }
        };

        void Caption(ID2D1DeviceContext& dc, ID2D1SolidColorBrush& brush, const std::wstring& text,
            D2D1_POINT_2F point, float size = 10.0f, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
            float width = 96.0f)
        {
            auto& d2d = gui::D2D::Get();
            auto layout = gui::D2D::MakeTextLayout(text, d2d.GetTextFormat(L"JetBrains Mono"), width, 24.0f);
            if (layout)
            {
                layout->SetFontFamilyName(L"JetBrains Mono", { 0, static_cast<UINT32>(text.size()) });
                layout->SetFontSize(size, { 0, static_cast<UINT32>(text.size()) });
                layout->SetTextAlignment(align);
                layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                dc.DrawTextLayout(point, layout.Get(), &brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }
        }

        void FillTrace(ID2D1DeviceContext& dc, const D2D1_POINT_2F* points, size_t count,
            float baseline, gui::Color tint, float top)
        {
            ComPtr<ID2D1Factory> factory;
            dc.GetFactory(factory.GetAddressOf());
            ComPtr<ID2D1PathGeometry> path;
            winrt::check_hresult(factory->CreatePathGeometry(path.GetAddressOf()));
            ComPtr<ID2D1GeometrySink> sink;
            winrt::check_hresult(path->Open(sink.GetAddressOf()));
            sink->BeginFigure({ points[0].x, baseline }, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLines(points, static_cast<UINT32>(count));
            sink->AddLine({ points[count - 1].x, baseline });
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            winrt::check_hresult(sink->Close());

            const D2D1_GRADIENT_STOP stops[] = {
                { 0.0f, gui::Colors::ToD2DColor(Alpha(tint, 95)) },
                { 1.0f, gui::Colors::ToD2DColor(Alpha(tint, 5)) }
            };
            ComPtr<ID2D1GradientStopCollection> colors;
            winrt::check_hresult(dc.CreateGradientStopCollection(stops, 2, colors.GetAddressOf()));
            ComPtr<ID2D1LinearGradientBrush> fill;
            winrt::check_hresult(dc.CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({ 0, top }, { 0, baseline }), colors.Get(), fill.GetAddressOf()));
            dc.FillGeometry(path.Get(), fill.Get());
        }

        float Signal(float seconds)
        {
            const float envelope = 0.46f + 0.31f * std::sin(seconds * 1.37f)
                + 0.13f * std::cos(seconds * 2.73f);
            return std::sin(seconds * 14.0f) * envelope * 0.67f
                + std::sin(seconds * 31.1f) * 0.17f + std::cos(seconds * 5.4f) * 0.15f;
        }
    }

    Echo Contact(int index)
    {
        auto echo = contacts[static_cast<size_t>(std::max(0, index)) % contacts.size()];
        if (index >= static_cast<int>(contacts.size()))
        {
            echo.id = 40 + index;
            echo.bearing = (echo.bearing + index * 17) % 360;
            echo.meters = 510 + (echo.meters + index * 157) % 2450;
            echo.intensity = 36 + (echo.intensity + index * 13) % 57;
        }
        return echo;
    }

    std::wstring Code(int index)
    {
        return std::format(L"C-{:02}", Contact(index).id);
    }

    void Canvas::RenderOverride()
    {
        const gui::Size size = ContentSize();
        gui::D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, size.Width, size.Height, DpiScale());
        if (draw)
        {
            ++m_drawCount;
            Paint(*draw.Context(), size);
        }
    }

    void Mark::Paint(ID2D1DeviceContext& dc, gui::Size size)
    {
        auto brush = Brush(dc, Cyan);
        const D2D1_POINT_2F center{ size.Width * 0.5f, size.Height * 0.5f };
        const float radius = std::min(size.Width, size.Height) * 0.31f;
        dc.DrawEllipse(D2D1::Ellipse(center, radius, radius), brush.Get(), 1.1f);
        Color(*brush.Get(), Alpha(Cyan, 110));
        dc.DrawEllipse(D2D1::Ellipse(center, radius * 0.56f, radius * 0.56f), brush.Get(), 1.0f);
        Color(*brush.Get(), Cyan);
        dc.DrawLine(center, Polar(center, Pi * 0.25f, radius * 1.43f), brush.Get(), 1.65f);
        dc.FillEllipse(D2D1::Ellipse(center, 2.1f, 2.1f), brush.Get());
    }

    void Sparkline::Paint(ID2D1DeviceContext& dc, gui::Size size)
    {
        std::array<D2D1_POINT_2F, 40> points{};
        auto brush = Brush(dc, m_color);
        const float bottom = size.Height - 3.0f;
        for (size_t i = 0; i < points.size(); ++i)
        {
            const float u = static_cast<float>(i) / static_cast<float>(points.size() - 1);
            const float v = std::sin(u * (7 + m_series) + 2.0f * m_series) * 0.13f
                + std::cos(u * 22.0f + m_series) * 0.075f + 0.30f * u + 0.25f;
            points[i] = { 3.0f + u * (size.Width - 7.0f), bottom - v * (size.Height - 5.0f) };
        }
        FillTrace(dc, points.data(), points.size(), bottom, m_color, 8.0f);
        for (size_t i = 1; i < points.size(); ++i)
        {
            dc.DrawLine(points[i - 1], points[i], brush.Get(), 1.2f);
        }
        dc.FillEllipse(D2D1::Ellipse(points.back(), 2.2f, 2.2f), brush.Get());
    }

    void Atlas::Range(int kilometers)
    {
        if (kilometers != m_range)
        {
            m_range = kilometers;
            InvalidateRender();
        }
    }

    void Atlas::Paint(ID2D1DeviceContext& dc, gui::Size size)
    {
        const Scope scope(size);
        auto brush = Brush(dc, Ink(0x0B171D));
        dc.FillRectangle({ 0, 0, size.Width, size.Height }, brush.Get());
        Color(*brush.Get(), Ink(0x10242B));
        for (float x = std::fmod(scope.center.x, 26.0f); x < size.Width; x += 26.0f)
        {
            dc.DrawLine({ x, 0 }, { x, size.Height }, brush.Get(), 0.7f);
        }
        for (float y = std::fmod(scope.center.y, 26.0f); y < size.Height; y += 26.0f)
        {
            dc.DrawLine({ 0, y }, { size.Width, y }, brush.Get(), 0.7f);
        }

        // Bathymetric contours, sampled from a smooth synthetic ridge field.
        for (int row = 0; row != 23; ++row)
        {
            const float phase = static_cast<float>(row);
            Color(*brush.Get(), Ink(0x73C8BE, row % 5 == 0 ? 29 : 17));
            D2D1_POINT_2F previous{};
            for (int step = 0; step <= 105; ++step)
            {
                const float u = step / 105.0f;
                const float x = u * size.Width;
                const float warp = 0.12f * std::sin(u * 7.9f + phase * 0.18f)
                    + 0.062f * std::sin(u * 17.8f + phase * 0.31f)
                    + 0.032f * std::cos(u * 37.0f - phase * 0.27f);
                const D2D1_POINT_2F point{ x, size.Height * (0.055f * phase - 0.18f + warp + 0.12f * u) };
                if (step > 0)
                {
                    dc.DrawLine(previous, point, brush.Get(), row % 5 == 0 ? 0.9f : 0.6f);
                }
                previous = point;
            }
        }

        Color(*brush.Get(), Ink(0x102628, 215));
        dc.FillEllipse(D2D1::Ellipse(scope.center, scope.radius, scope.radius), brush.Get());
        Color(*brush.Get(), Ink(0x315952));
        for (int ring = 1; ring <= 4; ++ring)
        {
            const float radius = scope.radius * ring / 4.0f;
            dc.DrawEllipse(D2D1::Ellipse(scope.center, radius, radius), brush.Get(), ring == 4 ? 1.25f : 0.7f);
        }
        Color(*brush.Get(), Ink(0x274940));
        for (int segment = 0; segment < 8; ++segment)
        {
            dc.DrawLine(scope.center, Polar(scope.center, segment * Tau / 8.0f, scope.radius), brush.Get(), 0.8f);
        }
        for (int tick = 0; tick < 120; ++tick)
        {
            const float angle = tick * Tau / 120.0f;
            const float length = tick % 10 == 0 ? 6.5f : 2.5f;
            Color(*brush.Get(), tick % 10 == 0 ? Ink(0x67AA98) : Ink(0x38655D));
            dc.DrawLine(Polar(scope.center, angle, scope.radius + 3.5f),
                Polar(scope.center, angle, scope.radius + 3.5f + length), brush.Get(), 0.85f);
        }

        Color(*brush.Get(), Ink(0x8BAFA9));
        static const std::array<std::wstring, 4> compass{ L"N", L"E", L"S", L"W" };
        for (int i = 0; i != 4; ++i)
        {
            const auto at = Polar(scope.center, i * Pi * 0.5f, scope.radius + 18.0f);
            Caption(dc, *brush.Get(), compass[i], { at.x - 12.0f, at.y - 7.0f },
                10.0f, DWRITE_TEXT_ALIGNMENT_CENTER, 24.0f);
        }

        Color(*brush.Get(), Cyan);
        Caption(dc, *brush.Get(), L"11° 22.4′ N", { 15.0f, 15.0f });
        Caption(dc, *brush.Get(), L"142° 35.5′ E", { 15.0f, 30.0f });
        const float scaleEnd = 16.0f + scope.radius * 0.25f;
        dc.DrawLine({ 16.0f, size.Height - 22.0f }, { scaleEnd, size.Height - 22.0f }, brush.Get());
        dc.DrawLine({ 16.0f, size.Height - 25.0f }, { 16.0f, size.Height - 19.0f }, brush.Get());
        dc.DrawLine({ scaleEnd, size.Height - 25.0f }, { scaleEnd, size.Height - 19.0f }, brush.Get());
        Color(*brush.Get(), Ink(0x8BAFA9));
        Caption(dc, *brush.Get(), std::format(L"{} m", m_range * 250), { scaleEnd + 10.0f, size.Height - 28.0f });
        Caption(dc, *brush.Get(), L"POLAR VIEW / 360°", { size.Width - 145.0f, size.Height - 29.0f },
            10.0f, DWRITE_TEXT_ALIGNMENT_TRAILING, 129.0f);
    }

    void Sweep::Update(float time, float pingAge, int selected, int range)
    {
        m_time = time;
        m_pingAge = pingAge;
        m_selected = selected;
        m_range = range;
        InvalidateRender();
    }

    int Sweep::ContactAt(gui::Point local) const
    {
        const Scope scope(ContentSize());
        const int liveCount = static_cast<int>(contacts.size());
        for (int i = 0; i <= liveCount; ++i)
        {
            const int index = i == liveCount ? m_selected : i;
            if (i == liveCount && index < liveCount)
            {
                break;
            }
            const auto echo = Contact(index);
            if (echo.meters <= m_range * 1000)
            {
                const auto point = scope.Position(echo, m_range);
                if (std::hypot(point.x - local.X, point.y - local.Y) <= 11.0f)
                {
                    return index;
                }
            }
        }
        return -1;
    }

    HCURSOR Sweep::CursorOverride(gui::Point pointInRoot) const
    {
        return ContactAt(PointFromRoot(pointInRoot)) >= 0 ? ::LoadCursorW(nullptr, IDC_HAND) : nullptr;
    }

    void Sweep::OnPointerMoved(gui::PointerArgs& args)
    {
        Control::OnPointerMoved(args);
        const int next = ContactAt(args.Position);
        if (next != m_hover)
        {
            m_hover = next;
            InvalidateRender();
        }
    }

    void Sweep::OnPointerReleased(gui::PointerArgs& args)
    {
        const int index = ContactAt(args.Position);
        if (index >= 0)
        {
            m_select(index);
            args.Handled = true;
        }
    }

    void Sweep::Paint(ID2D1DeviceContext& dc, gui::Size size)
    {
        const Scope scope(size);
        auto brush = Brush(dc, Cyan);
        const float angle = m_time * 0.65f;
        for (int i = 0; i < 75; ++i)
        {
            const float u = i / 75.0f;
            const float ray = angle - u * 1.05f;
            Color(*brush.Get(), Ink(0x58E6AD, static_cast<unsigned>(61.0f * std::pow(1.0f - u, 2.2f))));
            dc.DrawLine(Polar(scope.center, ray, scope.radius * 0.19f),
                Polar(scope.center, ray, scope.radius - 1.0f), brush.Get(), scope.radius * 0.016f);
        }
        for (int i = 0; i != 146; ++i)
        {
            const float ray = i * 2.39996f;
            const float r = scope.radius * std::sqrt(std::fmod(i * 0.618034f + 0.13f, 1.0f)) * 0.96f;
            const float age = std::fmod(angle - ray + Tau * 100.0f, Tau);
            const float d = 0.65f + 0.55f * std::fmod(i * 0.87f, 1.0f);
            Color(*brush.Get(), Ink(0x8CF9CE, static_cast<unsigned>(20.0f + 108.0f * std::exp(-age * 1.7f))));
            dc.FillEllipse(D2D1::Ellipse(Polar(scope.center, ray, r), d, d), brush.Get());
        }

        Color(*brush.Get(), Alpha(Cyan, 48));
        dc.DrawLine(scope.center, Polar(scope.center, angle, scope.radius), brush.Get(), 4.0f);
        Color(*brush.Get(), Cyan);
        dc.DrawLine(scope.center, Polar(scope.center, angle, scope.radius), brush.Get(), 1.2f);
        dc.FillEllipse(D2D1::Ellipse(scope.center, 2.2f, 2.2f), brush.Get());

        if (m_pingAge < 1.35f)
        {
            const float t = std::clamp(m_pingAge / 1.35f, 0.0f, 1.0f);
            Color(*brush.Get(), Alpha(Cyan, static_cast<unsigned>((1.0f - t) * 190.0f)));
            dc.DrawEllipse(D2D1::Ellipse(scope.center, t * scope.radius, t * scope.radius), brush.Get(), 1.5f);
        }

        const int liveCount = static_cast<int>(contacts.size());
        for (int i = 0; i <= liveCount; ++i)
        {
            const int index = i == liveCount ? m_selected : i;
            if (i == liveCount && index < liveCount)
            {
                break;
            }
            const auto echo = Contact(index);
            if (echo.meters > m_range * 1000)
            {
                continue;
            }
            const auto point = scope.Position(echo, m_range);
            const bool selected = index == m_selected;
            const bool emphasized = selected || index == m_hover;
            const float halo = emphasized ? 10.0f : 6.0f;
            Color(*brush.Get(), Alpha(echo.color, emphasized ? 45 : 25));
            dc.FillEllipse(D2D1::Ellipse(point, halo, halo), brush.Get());
            Color(*brush.Get(), echo.color);
            dc.FillEllipse(D2D1::Ellipse(point, emphasized ? 3.2f : 2.3f, emphasized ? 3.2f : 2.3f), brush.Get());
            if (emphasized)
            {
                dc.DrawEllipse(D2D1::Ellipse(point, halo, halo), brush.Get(), selected ? 1.1f : 0.7f);
                const float direction = point.x < scope.center.x ? -1.0f : 1.0f;
                const D2D1_POINT_2F elbow{ point.x + direction * 23.0f, point.y - 14.0f };
                const D2D1_POINT_2F end{ elbow.x + direction * 18.0f, elbow.y };
                dc.DrawLine({ point.x + direction * 8.0f, point.y - 6.0f }, elbow, brush.Get(), 0.9f);
                dc.DrawLine(elbow, end, brush.Get(), 0.9f);
                const float x = direction > 0 ? end.x + 6.0f : end.x - 44.0f;
                Caption(dc, *brush.Get(), Code(index), { x, end.y - 8.0f }, 11.0f,
                    direction > 0 ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_TRAILING, 40.0f);
            }
        }
    }

    void Waveform::Update(float time, float pingAge)
    {
        m_time = time;
        m_pingAge = pingAge;
        InvalidateRender();
    }

    void Waveform::OnPointerMoved(gui::PointerArgs& args)
    {
        Control::OnPointerMoved(args);
        const auto size = ContentSize();
        const float x = args.Position.X;
        const float next = x >= 48.0f && x <= size.Width - 20.0f && args.Position.Y >= 0.0f
            && args.Position.Y < size.Height ? x : -1.0f;
        if (std::abs(next - m_cursor) > 0.5f)
        {
            m_cursor = next;
            InvalidateRender();
        }
    }

    void Waveform::Paint(ID2D1DeviceContext& dc, gui::Size size)
    {
        const float left = 48.0f;
        const float right = size.Width - 20.0f;
        const float top = 6.0f;
        const float bottom = size.Height - 22.0f;
        if (right <= left || bottom <= top)
        {
            return;
        }
        const float center = (top + bottom) * 0.5f;
        const float width = right - left;
        auto brush = Brush(dc, LineColor);
        for (int i = 0; i < 5; ++i)
        {
            const float x = left + width * i / 4.0f;
            Color(*brush.Get(), LineColor);
            dc.DrawLine({ x, top }, { x, bottom }, brush.Get(), 0.7f);
            Color(*brush.Get(), Muted);
            Caption(dc, *brush.Get(), i < 4 ? std::format(L"−{}s", 12 - 3 * i) : L"NOW",
                { x - 15.0f, bottom + 5.0f }, 9.0f, DWRITE_TEXT_ALIGNMENT_CENTER, 30.0f);
        }
        for (float y : { top, center, bottom })
        {
            Color(*brush.Get(), y == center ? Ink(0x3A545E) : LineColor);
            dc.DrawLine({ left, y }, { right, y }, brush.Get(), 0.7f);
        }
        Color(*brush.Get(), Muted);
        Caption(dc, *brush.Get(), L"+1.0", { 13.0f, top - 4.0f }, 9.0f);
        Caption(dc, *brush.Get(), L" 0.0", { 13.0f, center - 6.0f }, 9.0f);
        Caption(dc, *brush.Get(), L"−1.0", { 13.0f, bottom - 7.0f }, 9.0f);

        std::array<D2D1_POINT_2F, 256> points{};
        for (size_t i = 0; i < points.size(); ++i)
        {
            const float u = static_cast<float>(i) / static_cast<float>(points.size() - 1);
            const float relativeTime = 12.0f * (u - 1.0f);
            const float echoTime = relativeTime + m_pingAge;
            const float pulse = m_pingAge < 2.0f && echoTime >= 0.0f
                ? 0.74f * std::exp(-echoTime * 7.0f) * std::cos(echoTime * 65.0f) : 0.0f;
            const float amplitude = std::clamp(Signal(m_time + relativeTime) + pulse, -1.0f, 1.0f);
            points[i] = { left + u * width, center - amplitude * (bottom - top) * 0.47f };
        }
        FillTrace(dc, points.data(), points.size(), bottom, Cyan, top);
        Color(*brush.Get(), Alpha(Cyan, 40));
        for (size_t i = 1; i < points.size(); ++i)
        {
            dc.DrawLine(points[i - 1], points[i], brush.Get(), 3.6f);
        }
        Color(*brush.Get(), Cyan);
        for (size_t i = 1; i < points.size(); ++i)
        {
            dc.DrawLine(points[i - 1], points[i], brush.Get(), 1.25f);
        }
        if (m_cursor >= left && m_cursor <= right)
        {
            const auto index = static_cast<size_t>((m_cursor - left) / width * (points.size() - 1));
            const auto point = points[index];
            Color(*brush.Get(), Ink(0x93C4B9, 160));
            dc.DrawLine({ point.x, top }, { point.x, bottom }, brush.Get(), 0.8f);
            Color(*brush.Get(), Ink(0xCFFDE9));
            dc.FillEllipse(D2D1::Ellipse(point, 3.0f, 3.0f), brush.Get());
        }
    }
}
