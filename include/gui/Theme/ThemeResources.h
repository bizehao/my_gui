#pragma once

//====================================================================
// 主题资源：把 res/Theme/Fluent.xml 里的颜色覆盖值应用到 gui::fluent:: 的颜色变量。
//
// 设计要点（与 docs/ThemeXml-Plan.md 的阶段 0 + 颜色部分对应）：
//   * Fluent.h 的颜色令牌已改成可变变量，本模块直接改写它们，
//     因此全库 fluent::Xxx 的调用点不需要任何改动就能跟随主题；
//   * XML 只存值，不存逻辑：SwitchTrackFill / ButtonStyle 这类「按状态取色」
//     的派生规则仍留在 C++ 里，读到的自然是当前主题值；
//   * 尺寸 / 内边距走 <Length> / <Thickness>，与 <Color> 一样既能写在
//     <Resources>（跨主题共用），也能写在任意命名主题字典里按主题覆盖；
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
    /// 窗口配色模式。资源字典使用任意主题名，不受这两个窗口模式限制。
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

        /// 应用 Light / Dark 主题到 fluent:: 变量，最后广播 ThemeChanged。
        void Apply(ThemeMode mode);

        /// 应用任意命名主题：先重置编译期初值，再依次叠加 <Resources>、
        /// Default 字典与指定主题字典。窗口配色仅按是否为 Dark 区分明暗。
        void Apply(std::wstring themeName);

        /// 当前窗口配色模式，默认 Light
        ThemeMode Current() const noexcept { return m_current; }

        /// 当前资源主题名；Light / Dark 之外也可以是任意自定义名称。
        const std::wstring &CurrentThemeKey() const noexcept { return m_currentThemeKey; }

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

        ColorMap m_common;  ///< 所有主题共用的基线值
        std::unordered_map<std::wstring, ColorMap> m_themes; ///< 主题名 → 颜色覆盖
        ThemeMetricMap m_metrics; ///< <Resources> 里的尺寸 / 内边距令牌（跨主题共用）
        std::unordered_map<std::wstring, ThemeMetricMap> m_themeMetrics; ///< 主题名 → 尺寸覆盖

        ThemeMode m_current = ThemeMode::Light;
        std::wstring m_currentThemeKey = L"Light";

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
