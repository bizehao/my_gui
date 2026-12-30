#pragma once

#include "gui/Controls/Button.h"
#include "gui/Controls/Card.h"
#include "gui/Controls/CheckBox.h"
#include "gui/Controls/RadioButton.h"
#include "gui/Controls/Slider.h"
#include "gui/Controls/Stepper.h"
#include "gui/Controls/Switch.h"
#include "gui/Controls/TextBox.h"
#include "gui/Controls/GlassEffectParticipant.h"
#include "gui/Rendering/Glass.h"

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// Button behavior and properties come from Button. This class replaces its visual treatment.
    class GlassButton : public Button, public GlassEffectParticipant
    {
        RTTR_ENABLE(Button)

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
        RTTR_ENABLE(Card)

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
        RTTR_ENABLE(Slider)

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
        RTTR_ENABLE(Switch)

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

    /// CheckBox behavior, glyph and label come from CheckBox. The background is replaced by the glass layer.
    class GlassCheckBox : public CheckBox, public GlassEffectParticipant
    {
        RTTR_ENABLE(CheckBox)

    public:
        explicit GlassCheckBox(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };

    /// RadioButton behavior, glyph and label come from RadioButton. The background is replaced by the glass layer.
    class GlassRadioButton : public RadioButton, public GlassEffectParticipant
    {
        RTTR_ENABLE(RadioButton)

    public:
        explicit GlassRadioButton(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };

    /// TextBox input behavior comes from TextBox. The background is replaced by the glass layer.
    class GlassTextBox : public TextBox, public GlassEffectParticipant
    {
        RTTR_ENABLE(TextBox)

    public:
        explicit GlassTextBox(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };

    /// Stepper value behavior comes from Stepper. The background is replaced by the glass layer.
    class GlassStepper : public Stepper, public GlassEffectParticipant
    {
        RTTR_ENABLE(Stepper)

    public:
        explicit GlassStepper(GlassMaterial material = {});
        void Material(GlassMaterial value) { Glass::Set(*this, value); }
        GlassMaterial Material() const { return Glass::Get(*this).value_or(GlassMaterial{}); }
    protected:
        void OnAttached() override;
        void OnDetached() override;
        void SyncVisualEffectsOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void SyncVisualEffect() override;
        void DetachVisualEffect() override;
        void UpdateVisualEffectPointer(Point positionInRoot) override;
        void SetVisualEffectActive(bool active) override;
        void RefreshVisualEffect() override;
    };
}
