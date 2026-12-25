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
    /// 背景、边框、圆角和状态切换全部由 ControlStyle 驱动。
    class Button : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& TextProperty();
        static const DependencyProperty& FontSizeProperty();
        static const DependencyProperty& FontWeightProperty();
        static const DependencyProperty& FontFamilyProperty();
        static const DependencyProperty& ForegroundProperty();
        static const DependencyProperty& AccentProperty();
        Button();
        ~Button() override;

        Button(const Button &) = delete;
        Button &operator=(const Button &) = delete;

        //==================== 文案 ====================

        void Text(std::wstring value);
        std::wstring Text() const { return GetValue<std::wstring>(TextProperty()); }

        //==================== 文案样式 ====================

        void FontSize(float value);
        float FontSize() const noexcept { return GetValue<float>(FontSizeProperty()); }

        /// 字重，默认 Normal
        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept { return GetValue<gui::FontWeight>(FontWeightProperty()); }

        void FontFamily(std::wstring value);
        std::wstring FontFamily() const { return GetValue<std::wstring>(FontFamilyProperty()); }

        /// 文案颜色
        void Foreground(Color value);
        Color Foreground() const noexcept { return GetValue<Color>(ForegroundProperty()); }

        //==================== 强调样式 ====================

        /// 强调样式：切换到系统强调色的四态样式（对应 WinUI 的 AccentButtonStyle）。
        void Accent(bool value);
        bool IsAccent() const noexcept { return GetValue<bool>(AccentProperty()); }

        //==================== Click 事件 ====================

        /// 点击事件：鼠标按下并在按钮内抬起时触发
        winrt::event_token Click(winrt::delegate<> e);
        void Click(winrt::event_token token);

    protected:
        void MakeTextLayout();
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        /// 悬停时显示手型光标（与 WinUI 的 Button 一致）
        HCURSOR CursorOverride(Point pointInRoot) const override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        /// 主题切换：重新套用 fluent 四态样式（前景色属于自绘内容，另行保留）
        void ApplyThemeDefaults() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;

    private:
        /// 本地坐标 point 是否在按钮 bounds 内
        bool IsInBounds(Point pointLocal) const;
        /// 重新套用当前 Accent 对应的 Fluent 四态样式
        void ApplyFluentStyle();
        /// 把当前 Accent / 伪类对应的状态前景色写入默认值层；本地值仍优先
        void UpdateForegroundDefault();
        /// 当前有效文案颜色（禁用态固定使用 Fluent 禁用色）
        Color CurrentForeground() const;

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
        /// Foreground 的有效值缓存，由 DP 回调维护（本地值 > 状态默认值）
        Color m_foreground{ 0xE4, 0x00, 0x00, 0x00 };
        Color m_lastDrawnForeground{}; ///< 上次绘制文案用的颜色，用于判断状态变化是否需要重画
        bool m_hasDrawnForeground = false;
    };
} // namespace gui
