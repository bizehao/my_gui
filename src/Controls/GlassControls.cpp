#include "gui/Controls/GlassControls.h"
#include "gui/Theme/Fluent.h"
#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"

#include <algorithm>

namespace gui
{
    RegisterControl(GlassButton)
    RegisterControl(GlassCard)
    RegisterControl(GlassSlider)
    RegisterControl(GlassSwitch)
    RegisterControl(GlassCheckBox)
    RegisterControl(GlassRadioButton)
    RegisterControl(GlassTextBox)
    RegisterControl(GlassStepper)
    namespace
    {
        bool Inside(const Control& control, Point point)
        {
            return point.X >= 0 && point.Y >= 0 &&
                point.X < control.ActualWidth() && point.Y < control.ActualHeight();
        }
    }

#define GLASS_EFFECT_IMPL(Type, Base) \
    void Type::OnAttached() { Base::OnAttached(); SetVisualEffectActive(Glass::Get(*this).has_value()); } \
    void Type::OnDetached() { Glass::Detach(*this); Base::OnDetached(); } \
    void Type::SyncVisualEffectsOverride() { Base::SyncVisualEffectsOverride(); SyncVisualEffect(); } \
    void Type::SyncVisualEffect() { if (IsAttached()) Glass::Sync(*this,DpiScale(),m_backgroundBrush.Color()); } \
    void Type::DetachVisualEffect() { Glass::Detach(*this); } \
    void Type::UpdateVisualEffectPointer(Point p) { Glass::SetPointer(*this,p); } \
    void Type::SetVisualEffectActive(bool active) { if (!IsAttached()) return; if (active) m_chromeShape.FillBrush(nullptr); else m_chromeShape.FillBrush(m_backgroundBrush); SyncVisualEffectsOverride(); InvalidateRender(); } \
    void Type::RefreshVisualEffect() { if (IsAttached()) { InvalidateRender(); SyncVisualEffect(); } }

    GLASS_EFFECT_IMPL(GlassButton, Button)
    GLASS_EFFECT_IMPL(GlassCard, Card)
    GLASS_EFFECT_IMPL(GlassSlider, Slider)
    GLASS_EFFECT_IMPL(GlassSwitch, Switch)
    GLASS_EFFECT_IMPL(GlassCheckBox, CheckBox)
    GLASS_EFFECT_IMPL(GlassRadioButton, RadioButton)
    GLASS_EFFECT_IMPL(GlassTextBox, TextBox)
    GLASS_EFFECT_IMPL(GlassStepper, Stepper)
#undef GLASS_EFFECT_IMPL

    GlassButton::GlassButton(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassButton::RenderOverride() { Button::RenderOverride(); }
    void GlassButton::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        Button::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassButton::OnPointerPressed(PointerArgs& args)
    {
        Button::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassButton::OnPointerMoved(PointerArgs& args)
    {
        Button::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassButton::OnPointerReleased(PointerArgs& args)
    {
        Button::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }

    GlassCard::GlassCard(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassCard::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        Card::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassCard::OnPointerPressed(PointerArgs& args)
    {
        Card::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassCard::OnPointerMoved(PointerArgs& args)
    {
        Card::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassCard::OnPointerReleased(PointerArgs& args)
    {
        Card::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }

    GlassSlider::GlassSlider(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassSlider::RenderOverride()
    {
        const auto [width,height] = ContentSize();
        if (width <= 0 || height <= 0) return;
        D2D::SurfaceDrawScope draw(m_trackSurface,m_contentVisual,width,height,DpiScale());
        if (!draw) return;
        const float inset = fluent::SliderThumbRadiusActive + 1.f;
        const float left = inset;
        const float right = std::max(left + 1.f,width - inset);
        const float midY = height * .5f;
        const float radius = fluent::SliderTrackThickness * .5f;
        const float thumbX = left + (right-left) * float(NormalizedValue());
        auto fillTrack = [&](Color color,float from,float to) {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(color),brush.GetAddressOf());
            draw->FillRoundedRectangle({{from,midY-radius,std::max(from,to),midY+radius},radius,radius},brush.Get());
        };
        const bool enabled = IsEnabled();
        fillTrack(enabled ? fluent::SliderTrackFill : fluent::SliderTrackFillDisabled,left,right);
        fillTrack(enabled ? fluent::AccentFillColorDefault : fluent::SliderTrackFillDisabled,left,thumbX);
    }
    void GlassSlider::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        Slider::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassSlider::OnPointerPressed(PointerArgs& args)
    {
        Slider::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassSlider::OnPointerMoved(PointerArgs& args)
    {
        Slider::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassSlider::OnPointerReleased(PointerArgs& args)
    {
        Slider::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    std::optional<Rect> GlassSlider::GlassThumb() const
    {
        const auto [width,height] = ContentSize();
        const float inset = fluent::SliderThumbRadiusActive + 1.f;
        const float x = inset + std::max(1.f,width - 2*inset) * float(NormalizedValue());
        const bool active = HasPseudoClass(PseudoClass::Pressed) || HasPseudoClass(PseudoClass::PointerOver);
        const float radius = std::min(height*.5f,active ? inset : inset-1.f);
        const float half = HasPseudoClass(PseudoClass::Pressed) ? radius*1.25f : radius;
        return Rect{m_contentBounds.X+x-half,m_contentBounds.Y+height*.5f-radius,2*half,2*radius};
    }

    GlassSwitch::GlassSwitch(GlassMaterial material)
    {
        RegisterPropertyChangedCallback(IsCheckedProperty, [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            static_cast<GlassSwitch&>(d).SyncVisualEffect();
        });
        Glass::Set(*this,material);
    }
    void GlassSwitch::RenderOverride()
    {
        const auto [width,height] = ContentSize();
        if (width <= 0 || height <= 0) return;
        D2D::SurfaceDrawScope draw(m_surface,m_contentVisual,width,height,DpiScale());
        if (!draw) return;
        const float trackWidth = 40.f, trackHeight = 20.f;
        const float y = (height-trackHeight)*.5f;
        const Color fill = !IsEnabled() ? fluent::SliderTrackFillDisabled :
            (Switch::IsChecked() ? fluent::AccentFillColorDefault : fluent::ControlStrongStrokeColorDefault);
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fill),brush.GetAddressOf());
        draw->FillRoundedRectangle({{0,y,trackWidth,y+trackHeight},trackHeight*.5f,trackHeight*.5f},brush.Get());
        if (Text().empty()) return;
        auto layout = D2D::MakeTextLayout(Text(),D2D::Get().GetTextFormat(L""));
        if (!layout) return;
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(IsEnabled() ? Foreground() : fluent::TextFillColorDisabled),textBrush.GetAddressOf());
        draw->DrawTextLayout({trackWidth+10.f,(height-metrics.height)*.5f},layout.Get(),textBrush.Get());
    }
    void GlassSwitch::OnPseudoClassChanged(PseudoClass value,bool on) { Switch::OnPseudoClassChanged(value,on); if (Glass::Get(*this)) SetVisualEffectActive(true); }
    void GlassSwitch::OnPointerPressed(PointerArgs& args)
    {
        Switch::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassSwitch::OnPointerMoved(PointerArgs& args)
    {
        Switch::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassSwitch::OnPointerReleased(PointerArgs& args)
    {
        Switch::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    std::optional<Rect> GlassSwitch::GlassThumb() const
    {
        const float radius = 7.f;
        const float trackWidth = 40.f, trackHeight = 20.f;
        const float y = (ContentSize().Height-trackHeight)*.5f;
        const float centerX = Switch::IsChecked() ? trackWidth-radius-2.f : radius+2.f;
        return Rect{m_contentBounds.X+centerX-radius,m_contentBounds.Y+y+trackHeight*.5f-radius,2*radius,2*radius};
    }

    GlassCheckBox::GlassCheckBox(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassCheckBox::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        CheckBox::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassCheckBox::OnPointerPressed(PointerArgs& args)
    {
        CheckBox::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassCheckBox::OnPointerMoved(PointerArgs& args)
    {
        CheckBox::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassCheckBox::OnPointerReleased(PointerArgs& args)
    {
        CheckBox::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }

    GlassRadioButton::GlassRadioButton(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassRadioButton::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        RadioButton::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassRadioButton::OnPointerPressed(PointerArgs& args)
    {
        RadioButton::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassRadioButton::OnPointerMoved(PointerArgs& args)
    {
        RadioButton::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassRadioButton::OnPointerReleased(PointerArgs& args)
    {
        RadioButton::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }

    GlassTextBox::GlassTextBox(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassTextBox::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        TextBox::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassTextBox::OnPointerPressed(PointerArgs& args)
    {
        TextBox::OnPointerPressed(args);
        Control::OnPointerMoved(args); // TextBox 不维护 PointerOver，玻璃高光按控件范围补齐
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassTextBox::OnPointerMoved(PointerArgs& args)
    {
        TextBox::OnPointerMoved(args);
        Control::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassTextBox::OnPointerReleased(PointerArgs& args)
    {
        TextBox::OnPointerReleased(args);
        Control::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }

    GlassStepper::GlassStepper(GlassMaterial material) { Glass::Set(*this,material); }
    void GlassStepper::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        Stepper::OnPseudoClassChanged(value,on);
        if (Glass::Get(*this)) SetVisualEffectActive(true);
    }
    void GlassStepper::OnPointerPressed(PointerArgs& args)
    {
        Stepper::OnPointerPressed(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassStepper::OnPointerMoved(PointerArgs& args)
    {
        Stepper::OnPointerMoved(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
    void GlassStepper::OnPointerReleased(PointerArgs& args)
    {
        Stepper::OnPointerReleased(args);
        UpdateVisualEffectPointer(args.PositionInRoot);
    }
}
