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
    class CalendarView;

    /// 日期选择器：只读输入框外观，点击弹出月历浮层。
    ///
    ///   * Date：可空，空时显示 PlaceholderText
    ///   * 浮层里是完整的 CalendarView（复用同一控件），选中日期后浮层自动收起
    ///   * MinDate / MaxDate 透传给浮层里的月历，范围外的日期不可选
    ///   * 输入框的填充 / 描边沿用样式层，悬停 / 按下有状态反馈；右侧是日历图标
    ///
    /// 暂不支持键盘输入、Code-behind 手输日期。
    /// 必须在 UI 线程使用。
    class DatePicker : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& DateProperty();

        DatePicker();
        ~DatePicker() override;

        DatePicker(const DatePicker&) = delete;
        DatePicker& operator=(const DatePicker&) = delete;

        //==================== 日期 ====================

        void Date(std::optional<gui::Date> value);
        std::optional<gui::Date> Date() const;

        /// Date 为空时的占位文本
        void PlaceholderText(const std::wstring &text);
        const std::wstring& PlaceholderText() const noexcept { return m_placeholderText; }

        /// 可选日期下限（含）；空表示不限制
        void MinDate(std::optional<gui::Date> value) noexcept;
        std::optional<gui::Date> MinDate() const noexcept { return m_minDate; }

        /// 可选日期上限（含）；空表示不限制
        void MaxDate(std::optional<gui::Date> value) noexcept;
        std::optional<gui::Date> MaxDate() const noexcept { return m_maxDate; }

        //==================== 浮层 ====================

        /// 在输入框下方打开月历浮层
        void Open();
        void Close();
        bool IsOpen() const;

        //==================== 事件 ====================

        /// 日期变化（月历选中 / 代码赋值都会触发；值未变化时不触发）
        winrt::event_token DateChanged(winrt::delegate<std::optional<gui::Date>> e);
        void DateChanged(winrt::event_token token);

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;

        void ApplyThemeDefaults() override;

    private:
        /// 首次打开时创建浮层与其中的月历，并接好双向同步
        void EnsurePopup();
        /// 按当前 Date / PlaceholderText 刷新显示文本与文本布局
        void UpdateText();

        std::shared_ptr<Popup> m_popup;
        std::shared_ptr<CalendarView> m_calendar;
        winrt::event_token m_calendarToken{};
        /// 正在把 DatePicker 的值同步给月历，此时忽略月历回来的变化通知
        bool m_syncingCalendar = false;

        std::wstring m_placeholderText;
        std::wstring m_text;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_layout;
        std::optional<gui::Date> m_minDate{};
        std::optional<gui::Date> m_maxDate{};

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<std::optional<gui::Date>>> m_dateChanged;
    };
} // namespace gui
