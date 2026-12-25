#include "gui/Theme/ThemeResources.h"

#include "gui/Util/Util.h"

// 复用标记语言那套零依赖 XML 子集解析器（仅不对外暴露的实现细节）
#include "../Markup/XmlParser.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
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

        /// 颜色文本 → Color。支持 #RGB / #ARGB / #RRGGBB / #AARRGGBB（'#' 可省略）。
        /// 位数与字符都做严格校验：无法解析时返回 false，由调用方判定整个文件失败。
        bool ParseColor(const std::wstring &text, Color &out)
        {
            std::wstring value = Trim(text);
            if (!value.empty() && value.front() == L'#')
            {
                value.erase(0, 1);
            }
            for (wchar_t c : value)
            {
                if (!std::iswxdigit(static_cast<wint_t>(c)))
                {
                    return false;
                }
            }

            // 归一成 8 位 AARRGGBB：短写法按「每位重复一次」展开
            std::wstring normalized;
            switch (value.size())
            {
            case 3: // RGB
                normalized = L"FF";
                for (wchar_t c : value) { normalized += c; normalized += c; }
                break;
            case 4: // ARGB
                for (wchar_t c : value) { normalized += c; normalized += c; }
                break;
            case 6: // RRGGBB
                normalized = L"FF" + value;
                break;
            case 8: // AARRGGBB
                normalized = value;
                break;
            default:
                return false;
            }

            uint32_t argb = 0;
            for (wchar_t c : normalized)
            {
                argb <<= 4;
                if (c >= L'0' && c <= L'9')
                {
                    argb |= static_cast<uint32_t>(c - L'0');
                }
                else if (c >= L'a' && c <= L'f')
                {
                    argb |= static_cast<uint32_t>(c - L'a' + 10);
                }
                else
                {
                    argb |= static_cast<uint32_t>(c - L'A' + 10);
                }
            }
            out = Colors::FromArgb(argb);
            return true;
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

        /// <Resources> / <Dictionary> 共用：解析其中的 <Resource Key="X">#AARRGGBB</Resource>。
        /// 未知键忽略并告警；颜色值非法则整个文件按失败处理。
        bool ParseResourceList(const markup::XmlNode &parent,
            std::unordered_map<std::wstring, Color> &out)
        {
            const auto &registry = ColorRegistry();
            for (const auto &child : parent.children)
            {
                if (child.name != L"Resource")
                {
                    continue;
                }
                const std::wstring *key = Attr(child, L"Key");
                if (!key || key->empty())
                {
                    Warn(L"<Resource> 缺少 Key，主题文件按无效处理");
                    return false;
                }
                if (registry.find(*key) == registry.end())
                {
                    Warn(L"未知颜色令牌已忽略：" + *key);
                    continue;
                }
                Color color{};
                if (!ParseColor(child.text, color))
                {
                    Warn(L"颜色值无法解析：" + *key + L" = \"" + Trim(child.text) + L"\"");
                    return false;
                }
                out[*key] = color;
            }
            return true;
        }
    } // namespace

    ThemeResources &ThemeResources::Instance()
    {
        // 函数内静态：首次在 UI 线程调用时构造，避免全局初始化顺序问题
        static ThemeResources instance;
        return instance;
    }

    void ThemeResources::ApplyMap(const ColorMap &values)
    {
        const auto &registry = ColorRegistry();
        for (const auto &[key, color] : values)
        {
            const auto it = registry.find(key);
            if (it == registry.end())
            {
                // 解析阶段已告警过；这里兜底，避免运行期崩溃
                continue;
            }
            *it->second = color;
        }
    }

    void ThemeResources::Apply(ThemeMode mode)
    {
        m_current = mode;

        // 1. 回到编译期初值（Fluent 浅色）：XML 缺键时自然保留这份默认值
    #define GUI_FLUENT_COLOR_RESET_DEFAULT(name, a, r, g, b) \
        fluent::name = Colors::FromArgb(a, r, g, b);
        GUI_FLUENT_COLOR_LIST(GUI_FLUENT_COLOR_RESET_DEFAULT)
    #undef GUI_FLUENT_COLOR_RESET_DEFAULT

        // 2. 两主题共用的基线，3. 对应主题字典的覆盖
        ApplyMap(m_common);
        ApplyMap(mode == ThemeMode::Dark ? m_dark : m_light);

        // 4. 广播：控件树据此重新解析样式并重绘
        m_themeChanged(mode);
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
        ColorMap common;
        ColorMap light;
        ColorMap dark;
        for (const auto &child : root.children)
        {
            if (child.name == L"Resources")
            {
                if (!ParseResourceList(child, common))
                {
                    return false;
                }
            }
            else if (child.name == L"ThemeDictionaries")
            {
                for (const auto &dict : child.children)
                {
                    if (dict.name != L"Dictionary")
                    {
                        continue;
                    }
                    const std::wstring *themeName = Attr(dict, L"Theme");
                    if (!themeName)
                    {
                        Warn(L"<Dictionary> 缺少 Theme 属性，主题文件按无效处理");
                        return false;
                    }
                    ColorMap *target = nullptr;
                    if (*themeName == L"Light")
                    {
                        target = &light;
                    }
                    else if (*themeName == L"Dark")
                    {
                        target = &dark;
                    }
                    else
                    {
                        Warn(L"未知主题字典已忽略：" + *themeName);
                        continue;
                    }
                    if (!ParseResourceList(dict, *target))
                    {
                        return false;
                    }
                }
            }
        }

        m_common = std::move(common);
        m_light = std::move(light);
        m_dark = std::move(dark);

        // 解析成功后立刻以当前主题生效
        Apply(m_current);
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
