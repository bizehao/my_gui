#pragma once

#include "gui/Core/Control.h"

#include <d2d1_1.h>
#include <dwrite_3.h>
#include <wrl.h>
#include <winrt/base.h>
#include <string>

namespace gui
{
    /// CheckBox / RadioButton 的共同基类。
    ///
    /// 结构：左侧 20x20 选择标记 + 右侧文案，整块区域可点击。
    ///   * 按下进入 Pressed 态，在控件内抬起触发一次 Activate()
    ///   * Activate 由子类实现：复选框切换，单选框置为选中
    ///   * 点击即登记为键盘目标，Space 等同一次 Activate()
    ///   * 选中状态变化通过 CheckedChanged(bool) 通知
    ///
    /// 子类只需实现 DrawGlyph 画自己的标记（方框 / 圆圈）。
    class SelectableControl : public Control
    {
    public:
        ~SelectableControl() override;

        SelectableControl(const SelectableControl &) = delete;
        SelectableControl &operator=(const SelectableControl &) = delete;

        //==================== 文案 ====================

        void Text(const std::wstring &value);
        const std::wstring &Text() const noexcept { return m_text; }

        void FontSize(float value);
        float FontSize() const noexcept { return m_fontSize; }

        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept { return m_fontWeight; }

        void FontFamily(const std::wstring &value);
        const std::wstring &FontFamily() const noexcept { return m_fontFamily; }

        void Foreground(Color value);
        Color Foreground() const noexcept { return m_foreground; }

        //==================== 选中状态 ====================

        /// 设置选中状态；变化时触发 CheckedChanged
        virtual void IsChecked(bool value);
        bool IsChecked() const noexcept { return m_checked; }

        winrt::event_token CheckedChanged(winrt::delegate<bool> e);
        void CheckedChanged(winrt::event_token token);

    protected:
        SelectableControl();

        /// 画选择标记：origin 为标记左上角，size 为边长（fluent::CheckGlyphSize）
        virtual void DrawGlyph(ID2D1DeviceContext *dc, D2D1_POINT_2F origin, float size) = 0;

        /// 指针在控件内抬起 / 按下空格时调用
        virtual void Activate() = 0;

        /// 写入选中状态并按需触发事件
        void CommitChecked(bool value, bool notify);

        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnAttached() override;
        void OnDetached() override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;

        void OnKeyDown(UINT vk) override;
        void OnHostBlur() override;

        bool m_checked = false;

    private:
        void MakeTextLayout();
        void EnsureKeyboardFocus();
        bool IsInBounds(Point pointLocal) const;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        std::wstring m_text;
        std::wstring m_fontFamily;
        float m_fontSize = 14.0f;
        gui::FontWeight m_fontWeight = gui::FontWeight::Normal;

        Color m_foreground{ 0xE4, 0x00, 0x00, 0x00 }; ///< TextFillColorPrimary（浅色）
        bool m_foregroundOverridden = false;
        bool m_focused = false;

        winrt::event<winrt::delegate<bool>> m_checkedChanged;
    };
} // namespace gui
