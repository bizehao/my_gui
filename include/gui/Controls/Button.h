#pragma once

#include "gui/Core/Control.h"
#include "gui/Theme/Fluent.h"

#include <dwrite_3.h>
#include <wrl.h>
#include <winrt/base.h>
#include <string>

namespace gui
{
    /// 按钮控件。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.Button：
    ///   * 继承 Control 的尺寸 / 对齐 / 样式属性
    ///   * 用 PseudoClass（PointerOver / Pressed / Disabled）驱动四态样式，再叠加文案渲染
    ///   * PointerPressed → PointerReleased（命中按钮内）触发 Click 事件
    ///   * 文案用 DWrite 测量、D2D 绘制，在内容区（padding 内）水平 / 垂直居中
    ///
    /// 交互契约：
    ///   * 鼠标按下（PointerPressed）→ 进入 Pressed 态（指针由宿主捕获）
    ///   * 鼠标在按钮内移动 → Hover 态；移出 → 退出 Hover（由宿主补发 leave）
    ///   * 鼠标抬起在按钮内 → 触发 Click，退出所有状态
    ///   * 鼠标抬起在按钮外 → 仅退出状态，不触发 Click
    ///   * IsEnabled = false 时不响应任何指针事件，且文案变灰
    ///
    /// 默认外观对齐 WinUI 3（Fluent 2 浅色）：四态配色来自 fluent::ButtonStyle()，
    /// 由 Control 的样式层按伪类切换；只改合成画刷、不写属性，因此用户设定的原色不会丢失。
    /// 用户显式设置 Background 后，退回明暗派生悬停 / 按下 / 禁用色。
    class Button : public Control
    {
    public:
        Button();
        ~Button() override;

        Button(const Button &) = delete;
        Button &operator=(const Button &) = delete;

        //==================== 文案 ====================

        void Text(const std::wstring &value);
        const std::wstring &Text() const noexcept { return m_text; }

        //==================== 文案样式 ====================

        void FontSize(float value);
        float FontSize() const noexcept { return m_fontSize; }

        /// 字重，默认 Normal
        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept { return m_fontWeight; }

        void FontFamily(const std::wstring &value);
        const std::wstring &FontFamily() const noexcept { return m_fontFamily; }

        /// 文案颜色
        void Foreground(Color value);
        Color Foreground() const noexcept { return m_foreground; }

        //==================== 强调样式 ====================

        /// 强调样式：常态颜色切到系统强调色（对应 WinUI 的 AccentButtonStyle）。
        /// 只改一次颜色属性，之后仍可被 Background / Foreground / BorderColor 覆盖。
        void Accent(bool value);
        bool IsAccent() const noexcept { return m_accent; }

        //==================== Click 事件 ====================

        /// 点击事件：鼠标按下并在按钮内抬起时触发
        winrt::event_token Click(winrt::delegate<> e);
        void Click(winrt::event_token token);

    protected:
        void MakeTextLayout();
        Size MeasureOverride(Size availableSize) override;
        void RenderOverride() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;

        /// 样式解析完成后同步画刷：自定义背景时用明暗派生覆盖 Fluent 状态色
        void OnStyleApplied() override;

    private:
        /// 本地坐标 point 是否在按钮 bounds 内
        bool IsInBounds(Point pointLocal) const;
        /// 重新套用当前 Accent 对应的 Fluent 四态样式
        void ApplyFluentStyle();
        /// 自定义背景时，按 PointerOver / Pressed / Disabled 派生背景色
        Color DerivedBackground() const noexcept;

        // 事件源
        winrt::event<winrt::delegate<>> m_clickEvent;

        // 文案 / D2D 渲染
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        std::wstring m_text;
        std::wstring m_fontFamily;
        float m_fontSize = 14.0f;
        gui::FontWeight m_fontWeight = gui::FontWeight::Normal;
        bool m_accent = false;
        bool m_foregroundOverridden = false; ///< 用户显式设置过前景色；为 true 时不再跟随样式状态色
        Color m_foreground{ 0xE4, 0x00, 0x00, 0x00 }; ///< TextFillColorPrimary（浅色）；禁用时在渲染期取禁用色，不覆盖此值
    };
} // namespace gui
