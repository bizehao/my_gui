#pragma once

// 日期 / 时间值类型：CalendarView、DatePicker、TimePicker 共用。
//
//   * Date 只表达公历的年月日，不带时区；公历与「1970-01-01 起的天数」之间的换算
//     用 Howard Hinnant 的 days_from_civil / civil_from_days，纯整数运算。
//   * TimeOfDay 只表达一天中的时刻，24 小时制，精确到分钟。
//
// 两者都是可比较的值类型（<=> 默认实现，同时自动生成 ==），可以直接放进
// std::optional 作为依赖属性值。

#include <compare>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

namespace gui
{
    /// 公历日期
    struct Date
    {
        int Year = 1970;
        int Month = 1; ///< 1..12
        int Day = 1;   ///< 1..31

        /// 本地时区的今天
        static Date Today() noexcept;

        /// 年月日是否落在合法范围内
        bool IsValid() const noexcept;

        /// 星期：0 = 周日，1 = 周一 ... 6 = 周六
        int WeekDay() const noexcept;

        /// 当月天数（非法月份返回 0）
        int DaysInMonth() const noexcept;

        /// 加减天数（跨月 / 跨年自动进位）
        Date AddDays(int days) const noexcept;
        /// 加减月份，日期超出目标月天数时钳到月末（1/31 + 1 个月 → 2/28 或 2/29）
        Date AddMonths(int months) const noexcept;

        /// "2026-12-23"
        std::wstring ToString() const;

        auto operator<=>(const Date &) const = default;

    private:
        static bool IsLeapYear(int year) noexcept;
        /// 公历 → 1970-01-01 起的天数
        static std::int64_t DaysFromCivil(int year, int month, int day) noexcept;
        /// 天数 → 公历
        static Date FromDays(std::int64_t days) noexcept;
    };

    /// 一天中的时刻（24 小时制）
    struct TimeOfDay
    {
        int Hour = 0;   ///< 0..23
        int Minute = 0; ///< 0..59

        bool IsValid() const noexcept;

        /// "09:05"
        std::wstring ToString() const;

        auto operator<=>(const TimeOfDay &) const = default;
    };

    //====================================================================
    // Date
    //====================================================================

    inline bool Date::IsLeapYear(int year) noexcept
    {
        return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    }

    inline std::int64_t Date::DaysFromCivil(int year, int month, int day) noexcept
    {
        year -= month <= 2 ? 1 : 0;
        const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
        const unsigned yearOfEra = static_cast<unsigned>(year - era * 400);
        const unsigned dayOfYear = (153u * static_cast<unsigned>(month + (month > 2 ? -3 : 9)) + 2u) / 5u
            + static_cast<unsigned>(day) - 1u;
        const unsigned dayOfEra = yearOfEra * 365u + yearOfEra / 4u - yearOfEra / 100u + dayOfYear;
        return era * 146097 + static_cast<std::int64_t>(dayOfEra) - 719468;
    }

    inline Date Date::FromDays(std::int64_t days) noexcept
    {
        days += 719468;
        const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
        const unsigned dayOfEra = static_cast<unsigned>(days - era * 146097);
        const unsigned yearOfEra =
            (dayOfEra - dayOfEra / 1460u + dayOfEra / 36524u - dayOfEra / 146096u) / 365u;
        const int year = static_cast<int>(yearOfEra) + static_cast<int>(era) * 400;
        const unsigned dayOfYear =
            dayOfEra - (365u * yearOfEra + yearOfEra / 4u - yearOfEra / 100u);
        const unsigned monthIndex = (5u * dayOfYear + 2u) / 153u;
        const unsigned day = dayOfYear - (153u * monthIndex + 2u) / 5u + 1u;
        const unsigned month = monthIndex + (monthIndex < 10u ? 3u : static_cast<unsigned>(-9));
        return Date{ year + (month <= 2 ? 1 : 0), static_cast<int>(month), static_cast<int>(day) };
    }

    inline Date Date::Today() noexcept
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        if (localtime_s(&local, &now) != 0)
        {
            return Date{};
        }
        return Date{ local.tm_year + 1900, local.tm_mon + 1, local.tm_mday };
    }

    inline bool Date::IsValid() const noexcept
    {
        return Year >= 1 && Month >= 1 && Month <= 12 && Day >= 1 && Day <= DaysInMonth();
    }

    inline int Date::WeekDay() const noexcept
    {
        const std::int64_t days = DaysFromCivil(Year, Month, Day);
        // 1970-01-01 是周四；先 +4 再取模，负数也要落到 0..6
        int weekday = static_cast<int>((days + 4) % 7);
        if (weekday < 0)
        {
            weekday += 7;
        }
        return weekday;
    }

    inline int Date::DaysInMonth() const noexcept
    {
        static constexpr int kDays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        if (Month < 1 || Month > 12)
        {
            return 0;
        }
        if (Month == 2 && IsLeapYear(Year))
        {
            return 29;
        }
        return kDays[Month - 1];
    }

    inline Date Date::AddDays(int days) const noexcept
    {
        return FromDays(DaysFromCivil(Year, Month, Day) + days);
    }

    inline Date Date::AddMonths(int months) const noexcept
    {
        const int total = Year * 12 + (Month - 1) + months;
        int year = total / 12;
        int month = total % 12;
        if (month < 0)
        {
            month += 12;
            --year;
        }

        Date result{ year, month + 1, Day };
        const int daysInTargetMonth = result.DaysInMonth();
        if (daysInTargetMonth > 0 && result.Day > daysInTargetMonth)
        {
            result.Day = daysInTargetMonth;
        }
        return result;
    }

    inline std::wstring Date::ToString() const
    {
        wchar_t buffer[32]{};
        swprintf_s(buffer, L"%04d-%02d-%02d", Year, Month, Day);
        return buffer;
    }

    //====================================================================
    // TimeOfDay
    //====================================================================

    inline bool TimeOfDay::IsValid() const noexcept
    {
        return Hour >= 0 && Hour <= 23 && Minute >= 0 && Minute <= 59;
    }

    inline std::wstring TimeOfDay::ToString() const
    {
        wchar_t buffer[16]{};
        swprintf_s(buffer, L"%02d:%02d", Hour, Minute);
        return buffer;
    }
} // namespace gui
