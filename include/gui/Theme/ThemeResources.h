#pragma once

//====================================================================
// 主题资源：把 res/Theme/Fluent.xml 里的颜色覆盖值应用到 gui::fluent:: 的颜色变量。
//
// 设计要点（与 docs/ThemeXml-Plan.md 的阶段 0 + 颜色部分对应）：
//   * Fluent.h 的颜色令牌已改成可变变量，本模块直接改写它们，
//     因此全库 fluent::Xxx 的调用点不需要任何改动就能跟随主题；
//   * XML 只存值，不存逻辑：SwitchTrackFill / ButtonStyle 这类「按状态取色」
//     的派生规则仍留在 C++ 里，读到的自然是当前主题值；
//   * 未加载 / 加载失败时保持编译期默认值（Fluent 浅色），行为与改造前一致。
//
// 全局单例，非线程安全：所有接口都必须在 UI 线程调用。
//====================================================================

#include "gui/Core/Types.h"
#include "gui/Theme/Fluent.h"

#include <winrt/base.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <variant>

namespace gui
{
    /// 主题模式。当前只区分浅色 / 深色两套值
    enum class ThemeMode
    {
        Light,
        Dark,
    };

    /// 尺寸令牌值：单值（Length）或四边内边距（Thickness）
    using ThemeMetricValue = std::variant<float, Thickness>;
    /// XML 键名 → 尺寸值
    using ThemeMetricMap = std::unordered_map<std::wstring, ThemeMetricValue>;

    /// 主题资源：解析 Theme.xml、应用到 fluent:: 颜色变量、广播变更。
    ///
    ///   ThemeResources::Instance().EnableHotReload(exe目录 / L"res/Theme/Fluent.xml");
    ///   gui::theme::SetDark(true);   // 切深色
    ///
    /// 必须在 UI 线程使用。
    class ThemeResources
    {
    public:
        /// 进程级单例（首次调用时构造）
        static ThemeResources &Instance();

        ThemeResources(const ThemeResources &) = delete;
        ThemeResources &operator=(const ThemeResources &) = delete;

        /// 加载 XML：解析成功后立即以当前主题重新应用；
        /// 文件不存在 / 读取失败 / 解析失败时保持当前值并返回 false。
        bool LoadFromFile(const std::filesystem::path &path);

        /// 应用某个主题到 fluent:: 颜色变量：
        /// 先重置为编译期初值，再叠加 <Resources>，最后叠加对应主题字典，
        /// 最后广播 ThemeChanged。
        void Apply(ThemeMode mode);

        /// 当前主题，默认 Light
        ThemeMode Current() const noexcept { return m_current; }

        /// 开启热重载：记录路径与文件时间戳，并立即加载一次。
        /// 之后由 Poll() 检测文件变化自动重新 Load + Apply。
        void EnableHotReload(const std::filesystem::path &path);

        /// 检测一次文件变化（内部按 300ms 节流，可每帧调用）。
        /// 文件变化 → 重新加载并以当前主题应用；解析失败保留旧主题并告警。
        void Poll();

        /// 主题变更通知（参数为变更后的主题）
        winrt::event_token ThemeChanged(winrt::delegate<ThemeMode> handler);
        void ThemeChanged(winrt::event_token token);

    private:
        /// XML 键名 → 颜色值
        using ColorMap = std::unordered_map<std::wstring, Color>;

        ThemeResources() = default;

        /// 把一张字典叠加到 fluent:: 颜色变量上（未知键忽略并告警）
        static void ApplyMap(const ColorMap &values);

        /// 把尺寸令牌叠加到 fluent:: 度量变量上，并同步派生度量
        static void ApplyMetrics(const ThemeMetricMap &values);

        /// 读热重载文件的时间戳；失败返回 file_time_type::min()
        std::filesystem::file_time_type ReadTimestamp() const;

        ColorMap m_common;  ///< 两种主题共用的基线值
        ColorMap m_light;   ///< <Dictionary Theme="Light"> 的覆盖值
        ColorMap m_dark;    ///< <Dictionary Theme="Dark"> 的覆盖值
        ThemeMetricMap m_metrics; ///< <Resources> 里的尺寸 / 内边距令牌（跨主题共用）

        ThemeMode m_current = ThemeMode::Light;

        /// 热重载状态
        std::filesystem::path m_hotReloadPath;
        std::filesystem::file_time_type m_lastWrite{};
        std::chrono::steady_clock::time_point m_lastPoll{};

        winrt::event<winrt::delegate<ThemeMode>> m_themeChanged;
    };

    /// 便捷入口：切换明暗（等价于 Apply(ThemeMode::Dark / Light)）
    namespace theme
    {
        void SetDark(bool dark);
        bool IsDark();
    }
} // namespace gui
