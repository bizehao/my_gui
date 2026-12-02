#pragma once

#include "gui/Core/Control.h"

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
    ///   * 内部维护 pressed / hovered 状态机，驱动视觉反馈（背景色明暗切换 + 文案渲染）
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
    /// 默认外观对齐 WinUI 3（Fluent 2 浅色）：半透明白底 + 1px 中性描边 + 4px 圆角 +
    /// 11,5,11,6 内边距 + 14px 深色文案；悬停略深、按下更深、禁用褪色。
    /// 状态色从 Background() getter 读得的常态背景派生，只改合成画刷、不写属性，
    /// 因此用户设定的原色不会丢失。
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

        void FontFamily(const std::wstring &value);
        const std::wstring &FontFamily() const noexcept { return m_fontFamily; }

        /// 文案颜色
        void Foreground(Color value);
        Color Foreground() const noexcept { return m_foreground; }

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

    private:
        /// 本地坐标 point 是否在按钮 bounds 内
        bool IsInBounds(Point pointLocal) const;
        /// 根据 pressed / hovered / IsEnabled 状态，从 Background() 派生当前背景色并应用到画刷
        void UpdateVisualState();

        // 事件源
        winrt::event<winrt::delegate<>> m_clickEvent;

        // 状态机
        bool m_pressed = false;   ///< 鼠标按下中（是否在按钮内不影响此标志）
        bool m_hovered = false;   ///< 鼠标在按钮内移动中

        // 文案 / D2D 渲染
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        std::wstring m_text;
        std::wstring m_fontFamily;
        float m_fontSize = 14.0f;
        Color m_foreground{ 0xE4, 0x00, 0x00, 0x00 }; ///< TextFillColorPrimary（浅色）；禁用时在渲染期派生灰色，不覆盖此值
    };
} // namespace gui
