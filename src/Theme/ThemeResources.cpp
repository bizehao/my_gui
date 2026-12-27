#include "gui/Theme/ThemeResources.h"

#include "gui/Util/Util.h"

// 控件资源与主题文件共用 XML 和资源项解析
#include "../Markup/ResourceParser.h"

#include <windows.h>

#include <algorithm>
#include <utility>

namespace gui
{
    namespace
    {
        /// 热重载检查的最小间隔：文件变化后最多延迟这么久生效
        constexpr auto kPollInterval = std::chrono::milliseconds(300);

        void Warn(const std::wstring &message)
        {
            const std::wstring line = L"[theme] " + message + L"\n";
            ::OutputDebugStringW(line.c_str());
        }

        std::wstring Trim(const std::wstring &text)
        {
            const auto isSpace = [](wchar_t c)
            {
                return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
            };
            auto begin = text.begin();
            auto end = text.end();
            while (begin != end && isSpace(*begin)) ++begin;
            while (begin != end && isSpace(*(end - 1))) --end;
            return std::wstring(begin, end);
        }

        /// 读属性；没有该属性返回 nullptr
        const std::wstring *Attr(const markup::XmlNode &node, const wchar_t *name)
        {
            for (const auto &[key, value] : node.attrs)
            {
                if (key == name)
                {
                    return &value;
                }
            }
            return nullptr;
        }

        /// 颜色令牌名 → 变量地址。启动时建一次，之后只做哈希查找
        const std::unordered_map<std::wstring, Color *> &ColorRegistry()
        {
            static const std::unordered_map<std::wstring, Color *> registry = []
            {
                std::unordered_map<std::wstring, Color *> map;
                for (const auto &entry : fluent::FluentColorTable())
                {
                    map.emplace(std::wstring{ entry.name }, entry.value);
                }
                return map;
            }();
            return registry;
        }

        struct MetricSlot
        {
            fluent::FluentMetricKind kind;
            void *value;
            float lengthDefault = 0.0f;     ///< 首次登记时的编译期初值
            Thickness thicknessDefault{};   ///< 首次登记时的编译期初值
        };

        /// 尺寸令牌名 → 槽位。启动时建一次，同时记下编译期初值供重置
        const std::unordered_map<std::wstring, MetricSlot> &MetricRegistry()
        {
            static const std::unordered_map<std::wstring, MetricSlot> registry = []
            {
                std::unordered_map<std::wstring, MetricSlot> map;
                for (const auto &entry : fluent::FluentMetricTable())
                {
                    MetricSlot slot{ entry.kind, entry.value, 0.0f, Thickness{} };
                    if (entry.kind == fluent::FluentMetricKind::Length)
                    {
                        slot.lengthDefault = *static_cast<float *>(entry.value);
                    }
                    else
                    {
                        slot.thicknessDefault = *static_cast<Thickness *>(entry.value);
                    }
                    map.emplace(std::wstring{ entry.name }, slot);
                }
                return map;
            }();
            return registry;
        }

        /// 派生度量跟随主令牌：它们不是独立令牌，改主值后保持一致
        void SyncDerivedMetrics();

        /// 全部尺寸令牌回到编译期初值（与颜色的「先重置再叠加」保持一致）
        void ResetMetrics()
        {
            for (const auto &[name, slot] : MetricRegistry())
            {
                (void)name;
                if (slot.kind == fluent::FluentMetricKind::Length)
                {
                    *static_cast<float *>(slot.value) = slot.lengthDefault;
                }
                else
                {
                    *static_cast<Thickness *>(slot.value) = slot.thicknessDefault;
                }
            }
            SyncDerivedMetrics();
        }

        /// 共用解析器读出完整 App 资源；已登记令牌额外校验 fluent:: 写回类型。
        /// 标签与 C++ 类型一一对应：float 变量用 <Float> / <Double>，四值用 <Thickness>。
        bool ParseFluentResources(const markup::XmlNode &parent, ResourceMap &out,
            const std::wstring &source, const ResourceMap *staticResources = nullptr)
        {
            ResourceMap parsed;
            std::wstring error;
            if (!markup::ParseResourceValues(parent, parsed, source, error, staticResources))
            {
                Warn(error);
                return false;
            }

            for (auto &[key, value] : parsed)
            {
                bool valid = true;
                if (ColorRegistry().find(key) != ColorRegistry().end())
                {
                    valid = std::holds_alternative<Color>(value);
                }
                else if (const auto metric = MetricRegistry().find(key); metric != MetricRegistry().end())
                {
                    valid = metric->second.kind == fluent::FluentMetricKind::Length
                        ? std::holds_alternative<float>(value)
                        : std::holds_alternative<Thickness>(value);
                }
                if (!valid)
                {
                    Warn(L"已登记 Fluent 令牌类型不匹配：" + key);
                    return false;
                }
                // 未登记键也是合法 App 资源，只是不写 fluent:: 变量。
                out[key] = std::move(value);
            }
            return true;
        }

        /// 派生度量跟随主令牌：它们不是独立令牌，改主值后保持一致
        void SyncDerivedMetrics()
        {
            fluent::ToolTipBorderThickness = fluent::FlyoutBorderThickness;
            fluent::CardBorderThickness = fluent::ControlBorderThickness;
            fluent::PickerFlyoutCornerRadius = fluent::FlyoutCornerRadius;
            fluent::PickerFlyoutBorderThickness = fluent::FlyoutBorderThickness;
            fluent::ContextMenuCornerRadius = fluent::FlyoutCornerRadius;
            fluent::ContextMenuBorderThickness = fluent::FlyoutBorderThickness;
            fluent::ColorPickerCornerRadius = fluent::FlyoutCornerRadius;
            fluent::ColorPickerSpectrumCornerRadius = fluent::ControlCornerRadius;
            fluent::ColorPickerBarThumbBorderThickness = fluent::ControlBorderThickness;
            fluent::ClockDialStrokeThickness = fluent::ControlBorderThickness;
            fluent::CalendarDayCornerRadius = fluent::ControlCornerRadius;
            fluent::CalendarFlyoutCornerRadius = fluent::FlyoutCornerRadius;
            fluent::TimeColumnItemCornerRadius = fluent::ControlCornerRadius;
            fluent::TreeViewRowCornerRadius = fluent::ControlCornerRadius;
            fluent::VirtualListRowCornerRadius = fluent::ControlCornerRadius;
            fluent::VirtualListRowSeparatorThickness = fluent::ControlBorderThickness;
        }
    } // namespace

    ThemeResources &ThemeResources::Instance()
    {
        // 函数内静态：首次在 UI 线程调用时构造，避免全局初始化顺序问题
        static ThemeResources instance;
        return instance;
    }

    void ThemeResources::ApplyResources(const ResourceMap &values)
    {
        for (const auto &[key, value] : values)
        {
            if (const auto *color = std::get_if<Color>(&value))
            {
                if (const auto it = ColorRegistry().find(key); it != ColorRegistry().end())
                {
                    *it->second = *color;
                }
                continue;
            }

            const auto metric = MetricRegistry().find(key);
            if (metric == MetricRegistry().end()) continue;
            if (metric->second.kind == fluent::FluentMetricKind::Length)
            {
                if (const auto *number = std::get_if<float>(&value))
                {
                    *static_cast<float *>(metric->second.value) = *number;
                }
            }
            else if (const auto *thickness = std::get_if<Thickness>(&value))
            {
                *static_cast<Thickness *>(metric->second.value) = *thickness;
            }
        }
        SyncDerivedMetrics();
    }

    ResourceMap ThemeResources::CurrentThemeResources() const
    {
        ResourceMap values;
        const auto overlay = [&](const std::wstring &theme)
        {
            const auto it = m_themes.find(theme);
            if (it == m_themes.end()) return;
            for (const auto &[key, value] : it->second) values[key] = value;
        };
        overlay(L"Default");
        overlay(m_currentThemeKey);
        return values;
    }

    std::optional<ResourceValue> ThemeResources::FindThemeResource(const std::wstring &key) const
    {
        const auto find = [&](const std::wstring &theme) -> std::optional<ResourceValue>
        {
            const auto dict = m_themes.find(theme);
            if (dict == m_themes.end()) return std::nullopt;
            const auto value = dict->second.find(key);
            return value == dict->second.end()
                ? std::nullopt : std::optional<ResourceValue>{ value->second };
        };
        if (auto value = find(m_currentThemeKey)) return value;
        return find(L"Default");
    }

    void ThemeResources::Apply(ThemeMode mode)
    {
        Apply(mode == ThemeMode::Dark ? L"Dark" : L"Light");
    }

    void ThemeResources::Apply(std::wstring themeName)
    {
        if (themeName.empty())
        {
            Warn(L"主题名不能为空");
            return;
        }
        m_currentThemeKey = std::move(themeName);
        m_current = m_currentThemeKey == L"Dark" ? ThemeMode::Dark : ThemeMode::Light;

        // 1. 回到编译期初值（Fluent 浅色）：XML 缺键时自然保留这份默认值
    #define GUI_FLUENT_COLOR_RESET_DEFAULT(name, a, r, g, b) \
        fluent::name = Colors::FromArgb(a, r, g, b);
        GUI_FLUENT_COLOR_LIST(GUI_FLUENT_COLOR_RESET_DEFAULT)
    #undef GUI_FLUENT_COLOR_RESET_DEFAULT

        // 2. 尺寸令牌回到编译期初值，再按共用基线 → Default → 当前主题叠加所有资源
        ResetMetrics();
        ApplyResources(m_common);
        if (const auto it = m_themes.find(L"Default"); it != m_themes.end())
        {
            ApplyResources(it->second);
        }
        if (const auto it = m_themes.find(m_currentThemeKey); it != m_themes.end())
        {
            ApplyResources(it->second);
        }

        // 3. 广播：控件用 CurrentThemeKey() 查找自己的命名资源字典
        m_themeChanged(m_current);
    }

    bool ThemeResources::LoadFromFile(const std::filesystem::path &path)
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec) || ec)
        {
            Warn(L"主题文件不存在：" + path.wstring());
            return false;
        }

        const std::wstring source = Util::readFileText(path);
        if (source.empty())
        {
            Warn(L"主题文件读取失败或内容为空：" + path.wstring());
            return false;
        }

        markup::XmlNode root;
        try
        {
            root = markup::ParseXml(source);
        }
        catch (const markup::ParseError &error)
        {
            Warn(L"主题 XML 解析失败：" + path.wstring() + L"（" + error.Message() + L"）");
            return false;
        }
        catch (const std::exception &error)
        {
            Warn(L"主题文件读取异常：" + path.wstring() + L"（" +
                Util::convertToWStr(error.what()) + L"）");
            return false;
        }

        if (root.name != L"Theme")
        {
            Warn(L"根元素必须是 <Theme>，实际是 <" + root.name + L">");
            return false;
        }

        // 先解析到临时字典：任一环节失败都整体放弃，保留旧值
        ResourceMap common;
        std::unordered_map<std::wstring, ResourceMap> themes;
        // 第一遍先建立完整静态作用域，第二遍再解析主题字典里的 StaticResource。
        for (const auto &child : root.children)
        {
            if (child.name == L"Resources"
                && !ParseFluentResources(child, common, path.wstring()))
            {
                return false;
            }
        }
        for (const auto &child : root.children)
        {
            if (child.name != L"ThemeDictionaries") continue;
            for (const auto &dict : child.children)
            {
                if (dict.name != L"Dictionary") continue;
                const std::wstring *themeName = Attr(dict, L"Theme");
                if (!themeName || Trim(*themeName).empty())
                {
                    Warn(L"<Dictionary> 缺少非空 Theme 属性，主题文件按无效处理");
                    return false;
                }
                const std::wstring key = Trim(*themeName);
                if (!ParseFluentResources(dict, themes[key], path.wstring(), &common))
                {
                    return false;
                }
            }
        }

        m_common = std::move(common);
        m_themes = std::move(themes);

        // 解析成功后立刻以当前命名主题生效
        Apply(m_currentThemeKey);
        return true;
    }

    std::filesystem::file_time_type ThemeResources::ReadTimestamp() const
    {
        std::error_code ec;
        const auto stamp = std::filesystem::last_write_time(m_hotReloadPath, ec);
        return ec ? std::filesystem::file_time_type::min() : stamp;
    }

    void ThemeResources::EnableHotReload(const std::filesystem::path &path)
    {
        m_hotReloadPath = path;
        m_lastWrite = ReadTimestamp();
        m_lastPoll = std::chrono::steady_clock::now();

        // 启动时先应用一次；文件不存在时保持编译期默认值（浅色）且不报错退出
        LoadFromFile(path);
    }

    void ThemeResources::Poll()
    {
        if (m_hotReloadPath.empty())
        {
            return;
        }

        // 节流：避免每帧都去查文件系统
        const auto now = std::chrono::steady_clock::now();
        if (now - m_lastPoll < kPollInterval)
        {
            return;
        }
        m_lastPoll = now;

        const auto stamp = ReadTimestamp();
        if (stamp == std::filesystem::file_time_type::min() || stamp == m_lastWrite)
        {
            return;
        }
        m_lastWrite = stamp;

        // 文件变化：重新加载并以当前主题应用；解析失败时 LoadFromFile 保留旧值
        LoadFromFile(m_hotReloadPath);
    }

    winrt::event_token ThemeResources::ThemeChanged(winrt::delegate<ThemeMode> handler)
    {
        return m_themeChanged.add(std::move(handler));
    }

    void ThemeResources::ThemeChanged(winrt::event_token token)
    {
        m_themeChanged.remove(token);
    }

    namespace theme
    {
        void SetDark(bool dark)
        {
            ThemeResources::Instance().Apply(dark ? ThemeMode::Dark : ThemeMode::Light);
        }

        bool IsDark()
        {
            return ThemeResources::Instance().Current() == ThemeMode::Dark;
        }
    } // namespace theme
} // namespace gui
