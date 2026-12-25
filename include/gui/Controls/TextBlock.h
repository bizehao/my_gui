#pragma once

#include "gui/Core/Control.h"
#include "gui/Theme/Fluent.h"
#include <dwrite_3.h>
#include <wrl.h>
#include <winrt/base.h>
#include "gui/util/Colors.h"

namespace gui
{
    class TextBlock : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& TextProperty();
        static const DependencyProperty& FontSizeProperty();
        static const DependencyProperty& FontWeightProperty();
        static const DependencyProperty& FontFamilyProperty();
        static const DependencyProperty& ForegroundProperty();
        TextBlock();
        ~TextBlock() override;

        TextBlock(const TextBlock&) = delete;
        TextBlock& operator=(const TextBlock&) = delete;

        //==================== 文案 ====================

        /// 按钮文案；当前版本只存字符串，不渲染（渲染留到有 TextBlock / D2D 管线时接入）
        void Text(const std::wstring& value);
        const std::wstring& Text() const noexcept;

        void FontSize(float val);
        float FontSize() const noexcept;

        /// 字重，默认 Normal
        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept;

        void FontFamily(const std::wstring& val);
        const std::wstring& FontFamily() const noexcept;

        void Foreground(Color color);
        Color Foreground() const noexcept;

    protected:
        void MakeTextLayout();
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;
        void ApplyThemeDefaults() override;

    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        /// 默认正文色（Fluent 的 TextFillColorPrimary）；主题切换时按当前主题刷新
        Color m_color{ fluent::TextFillColorPrimary };
        std::wstring m_text;
        std::wstring m_fontFamily;
        float m_fontSize{ fluent::TextBlockFontSize };
        gui::FontWeight m_fontWeight{ gui::FontWeight::Normal };
    };
} // namespace gui
