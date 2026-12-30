#pragma once

#include "gui/Core/Control.h"
#include <winrt/Windows.UI.Composition.h>
#include <string>

namespace gui
{
    /// Labeled toggle switch with pointer, keyboard and checked state behavior.
    class Switch : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& TextProperty();
        static const DependencyProperty& ForegroundProperty();
        static const DependencyProperty& IsCheckedProperty();
        Switch();
        void Text(std::wstring value);
        std::wstring Text() const { return GetValue<std::wstring>(TextProperty()); }
        void Foreground(Color value) { SetValue(ForegroundProperty(), value); }
        Color Foreground() const noexcept { return GetValue<Color>(ForegroundProperty()); }
        void IsChecked(bool value) { SetValue(IsCheckedProperty(), value); }
        bool IsChecked() const noexcept { return GetValue<bool>(IsCheckedProperty()); }
        winrt::event_token CheckedChanged(winrt::delegate<bool> callback);
        void CheckedChanged(winrt::event_token token);
    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;
        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;
        void OnKeyDown(UINT vk) override;
        void ApplyThemeDefaults() override;
    private:
        bool IsInBounds(Point local) const;
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{nullptr};
        std::wstring m_text;
        Color m_foreground{0xE4,0,0,0};
        bool m_checked = false;
        winrt::event<winrt::delegate<bool>> m_checkedChanged;
    };
}
