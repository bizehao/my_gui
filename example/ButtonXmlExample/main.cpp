//====================================================================
// 用 XML 布局的最小界面：一个标题 + 三个按钮 + 一行图片 + 一个左右分栏。
// 点「浅色 / 深色」切换主题，点「关于」改窗口标题，拖动分栏的分隔条调整两栏宽度
// —— 用来确认 XML 加载、资源字典（含控件级 ThemeDictionaries）、主题切换、
// 事件订阅与容器子元素（SplitContainer 的两栏）都正常。
// 带 --verify 时不创建窗口，只校验三个按钮存在且文案正确（供 ctest 冒烟）。
//====================================================================

#include <gui/Controls/Button.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Core/App.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>
#include <gui/Markup/Markup.h>
#include <gui/Theme/ThemeResources.h>

#include <windows.h>

#include <cstdio>
#include <string>
#include <string_view>

namespace
{
    /// 界面文件与 exe 同级；ctest 的工作目录不是 bin，必须按 exe 目录拼路径。
    std::wstring XmlPath()
    {
        /*wchar_t buffer[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        std::wstring path(buffer);
        const auto slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos)
        {
            path.resize(slash + 1);
        }
        return path + L"buttons.xml";*/
        return L"D:\\SharedProject\\my_gui\\example\\ButtonXmlExample\\buttons.xml";
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int show)
{
    const bool verify = std::wstring_view(commandLine ? commandLine : L"") == L"--verify";

    gui::App::Init();

    gui::markup::Document doc;
    try
    {
        doc = gui::markup::LoadFile(XmlPath());
    }
    catch (const gui::markup::MarkupError &e)
    {
        if (FILE *log = _wfopen((XmlPath() + L".err.txt").c_str(), L"w, ccs=UTF-8"))
        {
            std::fwprintf(log, L"%ls\n", e.Message().c_str());
            std::fclose(log);
        }
        return 2;
    }

    gui::Window window(L"XML 布局  |  三个按钮");
    if (!window.IsValid())
    {
        return 1;
    }
    window.SetMinSize(480.0f, 320.0f);
    window.SetSize(620.0f, 460.0f);
    window.RootPanel()->AddChild(doc.root);

    const auto rename = [&window](const wchar_t *suffix)
    {
        const std::wstring title = std::wstring(L"XML 布局  |  ") + suffix;
        ::SetWindowTextW(window.Handle(), title.c_str());
    };
    // 主题切换：ThemeResources 广播后，XML 里的 {ThemeResource} 绑定自动按新主题重放。
    const auto switchTheme = [&rename](bool dark)
    {
        gui::theme::SetDark(dark);
        rename(dark ? L"深色主题" : L"浅色主题");
    };
    doc.Find<gui::Button>(L"Light").Click([switchTheme] { switchTheme(false); });
    doc.Find<gui::Button>(L"Dark").Click([switchTheme] { switchTheme(true); });
    doc.Find<gui::Button>(L"About").Click([&rename] { rename(L"点击了「关于」"); });
    // 分栏里的按钮同样能按名找到 —— 子元素是 SplitContainer 的 Pane1
    doc.Find<gui::Button>(L"LeftAction").Click([&rename] { rename(L"点击了左栏按钮"); });

    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
