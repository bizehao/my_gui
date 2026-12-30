#pragma once

#include "gui/Core/Control.h"
#include "gui/Util/DispatcherTimer.h"

#include <cstdint>

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 模拟指针时钟：圆表盘 + 刻度 + 时/分/秒针。
    ///
    /// 挂到窗口后自建定时器（默认 200ms）按本地时间刷新，无需外部驱动；
    /// 表盘用 D2D 画在 CompositionDrawingSurface 上，背景透明，外圈/底色由本控件自绘。
    /// 必须在 UI 线程使用。
    class Clock : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty &DialColorProperty();
        static const DependencyProperty &TickColorProperty();
        static const DependencyProperty &HandColorProperty();
        static const DependencyProperty &SecondHandColorProperty();
        static const DependencyProperty &ShowSecondHandProperty();
        static const DependencyProperty &RefreshIntervalProperty();
        Clock();
        ~Clock() override;

        Clock(const Clock &) = delete;
        Clock &operator=(const Clock &) = delete;

        //==================== 外观 ====================

        void DialColor(Color value);
        Color DialColor() const noexcept { return m_dialColor; }

        void TickColor(Color value);
        Color TickColor() const noexcept { return m_tickColor; }

        void HandColor(Color value);
        Color HandColor() const noexcept { return m_handColor; }

        void SecondHandColor(Color value);
        Color SecondHandColor() const noexcept { return m_secondHandColor; }

        /// 是否显示秒针，默认 true
        void ShowSecondHand(bool value);
        bool ShowSecondHand() const noexcept { return m_showSecondHand; }

        //==================== 刷新 ====================

        /// 刷新间隔（毫秒），默认 200；越小秒针越平滑（DispatcherQueueTimer 定时精度约 15ms）
        void RefreshInterval(uint32_t ms);
        uint32_t RefreshInterval() const noexcept { return m_intervalMs; }

    protected:
        void OnAttached() override;
        void OnDetached() override;
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;
        void ApplyThemeDefaults() override;

    private:
        void StartTimer();
        void StopTimer();

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        /// 默认配色取自 Fluent（Card / TextFillColorPrimary / Accent），构造时写入；
        /// 主题切换时若用户没改过颜色（DP 无本地值）会按当前主题刷新
        Color m_dialColor{};
        Color m_dialStrokeColor{};
        Color m_tickColor{};
        Color m_handColor{};
        Color m_secondHandColor{};
        bool m_showSecondHand{ true };
        uint32_t m_intervalMs{ 200 };
        DispatcherTimer m_timer;
    };
} // namespace gui
