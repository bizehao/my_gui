#pragma once

#include "gui/Core/Control.h"
#include "gui/Util/DateTime.h"

#include <optional>

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 月历：顶部「上个月 / 年月标题 / 下个月」，下方星期表头 + 6×7 日期格。
    ///
    ///   * SelectedDate（可空）、MinDate / MaxDate（可空）、FirstDayOfWeek
    ///   * 点击日期格选中，点击左右箭头翻月；跨月时显示的月份跟着选中日期走
    ///   * 今天带强调色描边圆圈，选中日为强调色实心圆
    ///   * 日期格与左右箭头都有悬停 / 按下反馈，全部 D2D 自绘，背景 / 描边沿用样式层
    ///
    /// 暂不支持键盘操作、多选、周视图，也不显示相邻月份的日期格。
    /// 必须在 UI 线程使用。
    class CalendarView : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& SelectedDateProperty();

        CalendarView();
        ~CalendarView() override;

        CalendarView(const CalendarView&) = delete;
        CalendarView& operator=(const CalendarView&) = delete;

        //==================== 选中日期 ====================

        void SelectedDate(std::optional<Date> value);
        std::optional<Date> SelectedDate() const;

        /// 可选日期下限（含）；空表示不限制
        void MinDate(std::optional<Date> value) noexcept;
        std::optional<Date> MinDate() const noexcept { return m_minDate; }

        /// 可选日期上限（含）；空表示不限制
        void MaxDate(std::optional<Date> value) noexcept;
        std::optional<Date> MaxDate() const noexcept { return m_maxDate; }

        /// 每周第一天：0 = 周日（默认），1 = 周一 ... 6 = 周六；超出范围会被钳制
        void FirstDayOfWeek(int value) noexcept;
        int FirstDayOfWeek() const noexcept { return m_firstDayOfWeek; }

        //==================== 显示月份 ====================

        /// 跳到指定年月（只取年月，日被忽略）
        void DisplayedDate(Date value) noexcept;
        /// 当前显示的年月（日固定返回 1 号）
        Date DisplayedDate() const noexcept { return Date{ m_year, m_month, 1 }; }

        //==================== 事件 ====================

        /// 选中日期变化（点击日期格 / 代码赋值都会触发；值未变化时不触发）
        winrt::event_token SelectedDateChanged(winrt::delegate<std::optional<Date>> e);
        void SelectedDateChanged(winrt::event_token token);

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;

    private:
        /// 内容区里的可交互区域
        enum class Part
        {
            None,      ///< 空白区域
            PrevMonth, ///< 上个月箭头
            NextMonth, ///< 下个月箭头
            Day,       ///< 日期格
        };

        /// 内容区坐标系下的各区域位置
        struct CalendarLayout
        {
            Rect previous{}; ///< 上个月按钮
            Rect next{};     ///< 下个月按钮
            Rect title{};    ///< 年月标题
            float gridX = 0.0f;
            float gridY = 0.0f;
            float cellWidth = 0.0f;
            float cellHeight = 0.0f;
            bool valid = false;
        };

        /// 按当前内容区尺寸计算区域位置（整体居中）
        CalendarLayout ComputeLayout(Size content) const;
        /// 本月 1 号之前要空出的格子数（随 FirstDayOfWeek 变化）
        int LeadingBlanks() const noexcept;
        /// 该日是否落在 [MinDate, MaxDate] 内
        bool IsDaySelectable(int day) const noexcept;
        /// 该日对应的日期
        Date DayDate(int day) const noexcept { return Date{ m_year, m_month, day }; }
        /// 按本地坐标判定落在哪个区域；落在日期格上时回填 day
        Part PartAt(Point pointLocal, int& day) const noexcept;
        /// 翻月；超出 MinDate / MaxDate 所在月份时不动作
        void ShiftMonth(int delta);
        /// 选中该日并触发事件
        void SelectDay(int day);

        int m_year = 1970;  ///< 当前显示的年
        int m_month = 1;    ///< 当前显示的月
        int m_firstDayOfWeek = 0;
        std::optional<Date> m_minDate{};
        std::optional<Date> m_maxDate{};

        Part m_hoverPart = Part::None;
        int m_hoverDay = 0; ///< 0 表示没有悬停在任何日期格上
        Part m_pressedPart = Part::None;
        int m_pressedDay = 0;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<std::optional<Date>>> m_selectedDateChanged;
    };
} // namespace gui
