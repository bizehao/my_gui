#pragma once

#include <gui/Core/Control.h>
#include "MusicAudio.h"

namespace music
{
    class Spectrum final : public gui::Control
    {
    public:
        void StyleIndex(int index);
        void Preview();
        void Update(const Bands& bands);

    private:
        void RenderOverride() override;
        void OnDetached() override { m_surface = nullptr; }

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Bands m_levels{};
        bool m_preview = true;
        int m_style = 0;
    };
}
