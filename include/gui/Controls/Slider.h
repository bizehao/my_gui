#pragma once

#include "gui/Core/Control.h"

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 水平滑块，外观与交互对齐 WinUI 3 的 Slider。
    ///
    ///   * Minimum / Maximum / Value / StepFrequency（0 表示连续）
    ///   * 按下轨道任意位置立即跳转并开始拖动；拖动过程中连续触发 ValueChanged
    ///   * 悬停时滑块变大，按下时颜色加深
    ///   * 轨道与滑块用 D2D 绘制，背景保持透明（不占用 Control 的 chrome）
    ///
    /// 暂不支持键盘操作、垂直方向和 ToolTip。
    class Slider : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& MinimumProperty();
        static const DependencyProperty& MaximumProperty();
        static const DependencyProperty& ValueProperty();
        static const DependencyProperty& StepFrequencyProperty();
        Slider();
        ~Slider() override;

        Slider(const Slider &) = delete;
        Slider &operator=(const Slider &) = delete;

        //==================== 数值 ====================

        void Minimum(double value);
        double Minimum() const noexcept { return GetValue<double>(MinimumProperty()); }

        void Maximum(double value);
        double Maximum() const noexcept { return GetValue<double>(MaximumProperty()); }

        void Value(double value);
        double Value() const noexcept { return GetValue<double>(ValueProperty()); }

        /// 步进频率；<= 0 表示连续取值
        void StepFrequency(double value);
        double StepFrequency() const noexcept { return GetValue<double>(StepFrequencyProperty()); }

        /// 当前值在 [Minimum, Maximum] 中的比例，[0,1]
        double NormalizedValue() const noexcept;

        //==================== 事件 ====================

        /// 值变化（拖动 / 点击 / 代码赋值都会触发）
        winrt::event_token ValueChanged(winrt::delegate<double> e);
        void ValueChanged(winrt::event_token token);

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;

    private:
        double ClampValue(double value) const;
        /// 把本地坐标换算成值（含 StepFrequency 吸附）
        double ValueFromPosition(float localX) const;
        /// 设置值并触发事件；snap 表示按步进吸附
        void ApplyValue(double value, bool snap, bool notify);

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };

        double m_minimum = 0.0;
        double m_maximum = 100.0;
        double m_value = 0.0;
        double m_stepFrequency = 0.0;

        winrt::event<winrt::delegate<double>> m_valueChanged;
    };
} // namespace gui
