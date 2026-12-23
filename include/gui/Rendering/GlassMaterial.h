#pragma once

#include <algorithm>
#include <cmath>

namespace gui
{
    /// Kit 玻璃材质。模糊与融合半径使用 DIP，其余参数为无量纲强度。
    class GlassMaterial
    {
    public:
        GlassMaterial& Blur(float value) noexcept { m_blur = Clamp(value, 40); return *this; }
        GlassMaterial& Refraction(float value) noexcept { m_refraction = Clamp(value, 2); return *this; }
        GlassMaterial& Dispersion(float value) noexcept { m_dispersion = Clamp(value, 1); return *this; }
        GlassMaterial& Highlight(float value) noexcept { m_highlight = Clamp(value, 2); return *this; }
        GlassMaterial& Fusion(float dip) noexcept { m_fusion = Clamp(dip, 48); return *this; }

        float Blur() const noexcept { return m_blur; }
        float Refraction() const noexcept { return m_refraction; }
        float Dispersion() const noexcept { return m_dispersion; }
        float Highlight() const noexcept { return m_highlight; }
        float Fusion() const noexcept { return m_fusion; }
        bool operator==(const GlassMaterial&) const = default;

    private:
        static float Clamp(float value, float limit) noexcept
        {
            return std::isfinite(value) ? std::clamp(value, 0.0f, limit) : 0.0f;
        }

        float m_blur = 5.0f;
        float m_refraction = 0.85f;
        float m_dispersion = 0.18f;
        float m_highlight = 1.0f;
        float m_fusion = 0.0f;
    };
}
