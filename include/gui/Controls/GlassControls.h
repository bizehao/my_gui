#pragma once

#include "gui/Controls/Button.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/Slider.h"
#include "gui/Controls/Switch.h"
#include "gui/Controls/GlassEffectParticipant.h"
#include "gui/Rendering/Glass.h"

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// Button behavior and properties come from Button. This class replaces its visual treatment.
    class GlassButton : public Button, public GlassEffectParticipant
    {
    public:
        explicit GlassButton(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void RenderOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };

    /// Card behavior, content ownership and shadow properties come from Card.
    class GlassCard : public Card, public GlassEffectParticipant
    {
    public:
        explicit GlassCard(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };

    /// Slider behavior and value properties come from Slider. Its thumb is rendered by the glass layer.
    class GlassSlider : public Slider, public GlassThumbProvider, public GlassEffectParticipant
    {
    public:
        explicit GlassSlider(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void RenderOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
        std::optional<Rect> GlassThumb() const override;
    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_trackSurface{nullptr};
    };

    /// Switch behavior and state come from Switch. The glass layer renders its thumb.
    class GlassSwitch : public Switch, public GlassThumbProvider, public GlassEffectParticipant
    {
    public:
        explicit GlassSwitch(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void RenderOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
        std::optional<Rect> GlassThumb() const override;
    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{nullptr};
    };
}
