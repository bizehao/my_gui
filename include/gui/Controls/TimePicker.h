#pragma once

#include "gui/Core/Control.h"
#include "gui/Util/DateTime.h"

#include <memory>
#include <optional>
#include <string>

#include <dwrite_3.h>
#include <wrl.h>
#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    class Popup;

    /// 时间选择器：只读输入框外观，点击弹出「时 / 分（12 小时制还有上午下午）」三列选择浮层。
    ///
    ///   * Time：可空，空时显示 PlaceholderText
    ///   * 浮层每列固定显示 5 项，当前值在正中间，上下循环；滚轮滚动所在列，点击任意行直接选中
    ///   * 选中值实时写回 Time 并触发 TimeChanged，浮层在点击外部 / Esc 时收起
    ///   * Use24Hour(false) 时显示 12 小时制与上午 / 下午列
    ///
    /// 暂不支持键盘输入、秒与毫秒。
    /// 必须在 UI 线程使用。
    class TimePicker : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& TimeProperty();

        TimePicker();
        ~TimePicker() override;

        TimePicker(const TimePicker&) = delete;
        TimePicker& operator=(const TimePicker&) = delete;

        //==================== 时间 ====================

        void Time(std::optional<TimeOfDay> value);
        std::optional<TimeOfDay> Time() const;

        /// Time 为空时的占位文本
        void PlaceholderText(const std::wstring &text);
        const std::wstring& PlaceholderText() const noexcept { return m_placeholderText; }

        /// 24 小时制（默认）或 12 小时制（附带上午 / 下午列）
        void Use24Hour(bool value);
        bool Use24Hour() const noexcept { return m_use24Hour; }

        //==================== 浮层 ====================

        /// 在输入框下方打开列选择浮层
        void Open();
        void Close();
        bool IsOpen() const;

        //==================== 事件 ====================

        /// 时间变化（浮层选中 / 代码赋值都会触发；值未变化时不触发）
        winrt::event_token TimeChanged(winrt::delegate<std::optional<TimeOfDay>> e);
        void TimeChanged(winrt::event_token token);

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;

        void ApplyThemeDefaults() override;

    private:
        /// 首次打开时创建浮层与其中的列选择器
        void EnsurePopup();
        /// 按当前 Time / Use24Hour / PlaceholderText 刷新显示文本与文本布局
        void UpdateText();
        /// 浮层里用户选中的时间：写回依赖属性
        void ApplyTimeFromFlyout(TimeOfDay value);

        std::shared_ptr<Popup> m_popup;
        /// 浮层内容：时 / 分 / 上午下午列选择器（TimeColumns，定义在 TimePicker.cpp）
        std::shared_ptr<Control> m_columns;

        std::wstring m_placeholderText;
        std::wstring m_text;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_layout;
        bool m_use24Hour = true;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<std::optional<TimeOfDay>>> m_timeChanged;
    };
} // namespace gui
