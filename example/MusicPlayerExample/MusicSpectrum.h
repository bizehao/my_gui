#pragma once

#include <gui/Core/Control.h>
#include "MusicAudio.h"
#include <algorithm>
#include <span>

namespace music
{
    using SpectrumHistory = std::array<Bands, 24>;

    struct Rhythm
    {
        float bass{}, mid{}, high{};
        float Impact() const { return std::max(bass, .75f * mid); }
    };

    class Spectrum final : public gui::Control
    {
    public:
        void StyleIndex(int index);
        void Preview();
        void Update(const Bands& bands, double seconds);
        Rhythm Pulse() const { return m_pulses.front(); }
        void ClearHistory();
        std::span<const std::byte> History() const { return std::as_bytes(std::span(m_history)); }

    private:
        void RenderOverride() override;
        void OnDetached() override { m_surface = nullptr; }

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        // 每行 64 个频段，最新一帧排在最前。HLSL 的 b1 使用相同的紧密布局。
        SpectrumHistory m_history{};
        std::array<Rhythm, std::tuple_size_v<SpectrumHistory>> m_pulses{};
        Bands m_previous{};
        std::array<float, 3> m_flux{}, m_cooldown{};
        double m_seconds = 0;
        bool m_preview = true;
        int m_style = 0;
    };
}
