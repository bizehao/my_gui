#pragma once

#include "gui/Core/Control.h"

#include <dwrite_3.h>
#include <wrl.h>

#include <string>

namespace gui
{
    /// 步进器：[-] 数值 [+] 三段的水平控件，外观与交互对齐 WinUI 的 NumberBox 内联步进按钮。
    ///
    ///   * Minimum / Maximum / Value / Step
    ///   * 点击左右按钮按 Step 增减，超出范围自动钳制
    ///   * 两个按钮各自有悬停 / 按下反馈，悬停与按下状态按按钮分别判定
    ///   * 数值文本与加减号用 D2D 自绘，背景 / 描边沿用样式层
    ///
    /// Step 同时决定数值显示的小数位数（例如 0.5 → 一位小数，1 → 整数）。
    /// 暂不支持键盘操作、直接输入数值和长按连续步进。
    class Stepper : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        Stepper();
        ~Stepper() override;

        Stepper(const Stepper &) = delete;
        Stepper &operator=(const Stepper &) = delete;

        //==================== 数值 ====================

        void Minimum(double value);
        double Minimum() const noexcept { return m_minimum; }

        void Maximum(double value);
        double Maximum() const noexcept { return m_maximum; }

        void Value(double value);
        double Value() const noexcept { return m_value; }

        /// 每次点击按钮的增减量；非正值按 1 处理
        void Step(double value);
        double Step() const noexcept { return m_step; }

        //==================== 事件 ====================

        /// 值变化（点击按钮 / 代码赋值都会触发）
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

        void ApplyThemeDefaults() override;

    private:
        /// 内容区里的三个区域
        enum class Part
        {
            None,     ///< 数值文本区或控件外
            Decrease, ///< 左侧减号
            Increase, ///< 右侧加号
        };

        /// 设置值并触发事件；值始终钳制在 [Minimum, Maximum]
        void ApplyValue(double value, bool notify);
        /// 按方向步进一次（direction 为 +1 / -1）
        void StepBy(int direction);
        /// 按本地坐标判定落在哪个按钮上
        Part PartAt(Point pointLocal) const;
        /// 左右按钮的宽度：与内容区高度相仿，且不超过内容宽的三分之一
        float ButtonWidth() const noexcept;
        /// 数值文本按当前 Value 与 Step 重新格式化
        void FormatValue();
        /// 数值显示的小数位数：Step 决定基础位数，Value 自身的小数部分再补足
        int DisplayPlaces() const;
        /// 数值文本布局（惰性创建，值 / Step 变化后重建）
        void EnsureValueLayout();

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };

        double m_minimum = 0.0;
        double m_maximum = 100.0;
        double m_value = 0.0;
        double m_step = 1.0;

        Part m_hoverPart = Part::None;
        Part m_pressedPart = Part::None;

        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_valueLayout;
        std::wstring m_valueText;

        winrt::event<winrt::delegate<double>> m_valueChanged;
    };
} // namespace gui
