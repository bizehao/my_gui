#pragma once

#include "gui/Core/Types.h"

namespace gui
{
    /// Internal bridge implemented by the dedicated glass controls.
    class GlassEffectParticipant
    {
    public:
        virtual ~GlassEffectParticipant() = default;
        virtual void SyncVisualEffect() = 0;
        virtual void DetachVisualEffect() = 0;
        virtual void UpdateVisualEffectPointer(Point positionInRoot) = 0;
        virtual void SetVisualEffectActive(bool active) = 0;
        virtual void RefreshVisualEffect() = 0;
    };
}
