//====================================================================
//  MusicPlayerXamlExample —— 与 MusicPlayerExample 完全相同的界面与行为，
//  静态界面树改由 MusicPlayer.xml（gui::markup 标记语言）描述。
//
//  分工：
//    * 控件层级 / 尺寸 / 间距 / 圆角 / 颜色 / 文案 / 字体 —— MusicPlayer.xml；
//    * 标记语言不认识的自绘控件（Spectrum、D3DView、TrackBar、
//      VirtualListView、SplitContainer、Popup 样式菜单）—— 代码创建后
//      AddChild 到 XAML 里同名的 *Host 占位容器，占位容器承担原控件的
//      flex 位置，因此布局结果与原例子逐项一致；
//    * 业务逻辑（音频 / 扫描 / 频谱 / 事件 / 动画 / verify）—— 与原例子逐行一致。
//====================================================================

#include "MusicSpectrum.h"
#include "Spectrum3D.h"

#include <gui/Controls/Button.h>
#include <gui/Controls/D3DView.h>
#include <gui/Controls/Popup.h>
#include <gui/Controls/Slider.h>
#include <gui/Controls/SplitContainer.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/TextBox.h>
#include <gui/Controls/ToolTip.h>
#include <gui/Controls/VirtualListView.h>
#include <gui/Core/App.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>
#include <gui/Markup/Markup.h>
#include <gui/Rendering/D2D.h>

#include <dwmapi.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <dbghelp.h>

#include <crtdbg.h>
#include <cstdio>
#include <cstdlib>
#include <exception>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <numbers>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace music
{
    namespace fs = std::filesystem;
    using namespace winrt::Windows::Foundation;
    using gui::Panel;
    using gui::Button;
    using gui::TextBlock;
    using gui::TextBox;
    using gui::FontWeight;
    using gui::ToolTip;
    using Dim = gui::DimensionValue;
    using Library = std::vector<fs::path>;

    bool Supported(const fs::path& path)
    {
        constexpr const wchar_t* extensions[]{ L".mp3", L".flac", L".wav", L".m4a", L".aac", L".wma" };
        const auto ext = path.extension();
        return std::ranges::any_of(extensions, [&](auto value) { return !_wcsicmp(ext.c_str(), value); });
    }

    IAsyncAction Scan(fs::path folder, std::shared_ptr<Library> tracks)
    {
        co_await winrt::resume_background();
        auto cancel = co_await winrt::get_cancellation_token();
        std::error_code ec;
        for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied), end;
            it != end && !cancel(); it.increment(ec))
        {
            if (it->is_directory(ec))
            {
                if (::GetFileAttributesW(it->path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
                    it.disable_recursion_pending();
            }
            else if (Supported(it->path()) && it->is_regular_file(ec))
                tracks->push_back(it->path());
        }
        std::ranges::sort(*tracks, [](const fs::path& a, const fs::path& b)
        {
            return ::StrCmpLogicalW(a.c_str(), b.c_str()) < 0;
        });
    }

    fs::path PickFolder(HWND owner)
    {
        auto dialog = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
        FILEOPENDIALOGOPTIONS options{};
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST));
        dialog->SetTitle(L"选择音乐文件夹");
        const auto hr = dialog->Show(owner);
        if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
        winrt::check_hresult(hr);
        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(dialog->GetResult(item.put()));
        PWSTR path{};
        winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> memory(path, CoTaskMemFree);
        return path;
    }

    constexpr gui::Color Ink(unsigned rgb, uint8_t alpha = 255)
    {
        return { alpha, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) };
    }
    constexpr auto White = Ink(0xF5F3FF);
    constexpr auto Muted = Ink(0xABA9C1);
    constexpr auto Lilac = Ink(0xC0ACFF);
    constexpr auto Clear = Ink(0, 0);
    constexpr auto Icons = L"Segoe MDL2 Assets";
    constexpr UINT_PTR TickTimer = 73;
    struct SpectrumStyle
    {
        const wchar_t* name;
        bool depth;
        int effect;
        wchar_t key;
        bool shift = false;
    };

    // Keep the original shortcuts. The last four digit keys pair each 2D and 3D effect.
    constexpr SpectrumStyle Styles[]{
        { L"流光", false, 0, '1' }, { L"音柱", false, 1, '2' }, { L"星环", false, 2, '3' },
        { L"晶柱矩阵", true, 0, '4' }, { L"环形音场", true, 1, '5' }, { L"频谱山脊", true, 2, '6' },
        { L"镜像点阵", false, 3, '1', true }, { L"花瓣回声", false, 4, '2', true }, { L"熔金瀑布", false, 5, '3', true },
        { L"霓虹隧道", true, 3, '4', true }, { L"星轨球体", true, 4, '5', true }, { L"双螺旋", true, 5, '6', true },
        { L"低音震环", false, 6, '7' }, { L"电弧脉冲", false, 7, '8' },
        { L"节拍打击垫", false, 8, '9' }, { L"彗星喷泉", false, 9, '0' },
        { L"极速音轨", true, 6, '7', true }, { L"重低音箱", true, 7, '8', true },
        { L"音频星云", true, 8, '9', true }, { L"光谱立方", true, 9, '0', true },
    };
    constexpr int StyleCount = std::size(Styles);

    gui::LengthThickness Padding(float x, float y)
    {
        return { gui::LengthValue::Point(x), gui::LengthValue::Point(y),
            gui::LengthValue::Point(x), gui::LengthValue::Point(y) };
    }

    void Fill(gui::Control& control, gui::Color color, float radius = 0)
    {
        gui::ControlStyle style;
        style.normal.Background(color);
        control.Style(std::move(style));
        control.CornerRadius(radius);
    }

    void Grow(gui::Control& control)
    {
        control.FlexGrow(1);
        control.FlexBasis(Dim::Point(0));
    }

    auto Column(float gap = 0)
    {
        auto p = std::make_shared<Panel>();
        p->RowGap(gap);
        return p;
    }

    auto Row(float gap = 0)
    {
        auto p = Column();
        p->FlexDirection(gui::FlexDirection::Row);
        p->AlignItems(gui::FlexAlign::Center);
        p->ColumnGap(gap);
        return p;
    }

    auto Label(const std::wstring& text, float size, gui::Color color = White,
        FontWeight weight = FontWeight::Normal, const wchar_t* font = L"Microsoft YaHei UI")
    {
        auto label = std::make_shared<TextBlock>();
        label->FontFamily(font);
        label->FontWeight(weight);
        label->FontSize(size);
        label->Foreground(color);
        label->Text(text);
        label->IsHitTestVisible(false);
        label->FlexShrink(1);
        return label;
    }

    void PaintButton(Button& button, gui::Color bg, gui::Color fg, gui::Color hover = Ink(0x373445))
    {
        gui::ControlStyle style;
        style.normal.Background(bg);
        style.pointerOver.Background(hover);
        style.pressed.Background(Ink(0x8173AA));
        button.Style(std::move(style));
        button.Foreground(fg);
    }

    // 标记语言只能描述 normal 态背景，悬停 / 按下在代码里补齐；
    // 取值与原例子 PaintButton 的默认值一致，保证四态观感相同。
    void States(gui::Control& control, gui::Color hover = Ink(0x373445),
        gui::Color pressed = Ink(0x8173AA))
    {
        auto style = control.Style();
        style.pointerOver.Background(hover);
        style.pressed.Background(pressed);
        control.Style(std::move(style));
    }

    auto Action(const wchar_t* text, float width, float height, float size, const wchar_t* tip = nullptr)
    {
        auto button = std::make_shared<Button>();
        button->Padding(Padding(0, 0));
        button->BorderThickness(0);
        button->MinWidth(Dim::Point(0));
        button->MinHeight(Dim::Point(0));
        if (width) button->Width(Dim::Point(width));
        button->Height(Dim::Point(height));
        button->CornerRadius(height * .5f);
        button->FontFamily(tip ? Icons : L"Microsoft YaHei UI");
        button->FontSize(size);
        button->Text(text);
        PaintButton(*button, Clear, White);
        if (tip) ToolTip::Set(*button, tip);
        return button;
    }

    // Keep gui::Slider's input and value handling, with a higher contrast track on dark surfaces.
    class TrackBar final : public gui::Slider
    {
        void RenderOverride() override
        {
            const auto [w, h] = ContentSize();
            gui::D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, w, h, DpiScale());
            if (!draw) return;
            constexpr float inset = gui::fluent::SliderThumbRadiusActive + 1;
            const float y = h / 2;
            const float x = inset + float(NormalizedValue()) * (w - inset * 2);
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
            winrt::check_hresult(draw->CreateSolidColorBrush(D2D1::ColorF(0x413E54), &brush));
            draw->FillRoundedRectangle({ { inset, y - 2, w - inset, y + 2 }, 2, 2 }, brush.Get());
            brush->SetColor(D2D1::ColorF(0xC0ACFF));
            draw->FillRoundedRectangle({ { inset, y - 2, x, y + 2 }, 2, 2 }, brush.Get());
            const float r = HasPseudoClass(gui::PseudoClass::PointerOver) ? 7.f : 5.f;
            draw->FillEllipse({ { x, y }, r, r }, brush.Get());
        }

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
    };

    std::wstring Time(double seconds)
    {
        const int t = static_cast<int>(seconds);
        return std::format(L"{:02}:{:02}", t / 60, t % 60);
    }

    // MusicPlayer.xml 在构建时被拷到 exe 同级（ctest 的工作目录不是 exe 目录），
    // 与 test/TestMarkup.cpp 一样用 exe 目录拼路径。
    std::wstring ExeDir()
    {
        wchar_t buffer[MAX_PATH]{};
        ::GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        std::wstring path = buffer;
        const size_t slash = path.find_last_of(L"\\/");
        return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
    }

    //====================================================================
    // 崩溃落盘：断言 / 未捕获异常 / 访问违例都写 exe 旁的 crash.log
    // （示例是开发用的，出问题时能直接拿到带符号的调用栈）
    //====================================================================
    void WriteCrashLog(const char* tag, DWORD skipFrames)
    {
        const std::wstring path = ExeDir() + L"\\crash.log";
        FILE* file = nullptr;
        if (_wfopen_s(&file, path.c_str(), L"a") != 0 || !file) return;
        std::fprintf(file, "==== %s ====\n", tag);
        ::SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
        if (::SymInitialize(::GetCurrentProcess(), nullptr, TRUE))
        {
            void* frames[32]{};
            const USHORT count = ::CaptureStackBackTrace(skipFrames, 32, frames, nullptr);
            char buffer[sizeof(SYMBOL_INFO) + 256]{};
            for (USHORT i = 0; i < count; ++i)
            {
                auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
                symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
                symbol->MaxNameLen = 255;
                DWORD64 offset = 0;
                const bool ok = ::SymFromAddr(::GetCurrentProcess(),
                    reinterpret_cast<DWORD64>(frames[i]), &offset, symbol) != FALSE;
                std::fprintf(file, "  #%02u %p %s+0x%llX\n", i, frames[i],
                    ok ? symbol->Name : "?", offset);
            }
        }
        std::fclose(file);
    }

    void InstallCrashLogging()
    {
        ::SetUnhandledExceptionFilter([](PEXCEPTION_POINTERS info) -> LONG
        {
            WriteCrashLog("unhandled exception", 1);
            const std::wstring path = ExeDir() + L"\\crash.log";
            FILE* file = nullptr;
            if (_wfopen_s(&file, path.c_str(), L"a") == 0 && file)
            {
                std::fprintf(file, "  code=0x%08X addr=%p\n",
                    info->ExceptionRecord->ExceptionCode,
                    info->ExceptionRecord->ExceptionAddress);
                std::fclose(file);
            }
            return EXCEPTION_CONTINUE_SEARCH;
        });
        std::set_terminate([] { WriteCrashLog("std::terminate", 1); std::_Exit(3); });
        // CRT 断言：先落盘再走原来的（对话框 / stderr）行为
        _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL, [](int reportType, char* message, int*) -> int
        {
            if (reportType == _CRT_ASSERT)
            {
                const std::wstring path = ExeDir() + L"\\crash.log";
                FILE* file = nullptr;
                if (_wfopen_s(&file, path.c_str(), L"a") == 0 && file)
                {
                    std::fprintf(file, "==== assert ====\n%s\n", message ? message : "");
                    void* frames[32]{};
                    const USHORT count = ::CaptureStackBackTrace(1, 32, frames, nullptr);
                    for (USHORT i = 0; i < count; ++i)
                    {
                        std::fprintf(file, "  #%02u %p\n", i, frames[i]);
                    }
                    std::fclose(file);
                }
            }
            return FALSE;  // 让 CRT 继续原来的处理
        });
    }

    class Player
    {
    public:
        explicit Player(gui::Window& window) : m_window(window)
        {
            BuildUi();
            Style(0);
            Preview();
            m_progress->IsEnabled(false);

            window.KeyDown([this](UINT key)
            {
                if (key == 'F' && (::GetKeyState(VK_CONTROL) & 0x8000))
                {
                    m_search->Focus();
                    m_search->SelectAll();
                    return;
                }
                if (m_search->IsFocused())
                {
                    if (key == VK_RETURN)
                    {
                        m_search->Blur();
                        if (!m_visible.empty()) PlayRow(0);
                    }
                    return;
                }
                switch (key)
                {
                case VK_SPACE: Toggle(); break;
                case VK_LEFT: if (!m_systemMode) Step(-1); break;
                case VK_RIGHT: if (!m_systemMode) Step(1); break;
                case 'S': SystemMode(!m_systemMode); break;
                case 'O': Choose(); break;
                case 'E': if (!m_systemMode) ToggleEqualizer(); break;
                case 'L': if (!m_systemMode) Favorite(); break;
                // Alt+F12：开关调试检视窗口（工具条上有「热重载」，改完 MusicPlayer.xml 直接点）。
                // 不用单独 F12：在 VS 里 F12 会被「转到定义 / 调试中断」抢走。
                // Alt 是否按下用 GetAsyncKeyState：Alt 组合键走 WM_SYSKEYDOWN，
                // 而 KeyDown 回调只给 vk，拿不到 LPARAM 里的 context 位。
                case VK_F12:
                    if (::GetAsyncKeyState(VK_MENU) & 0x8000)
                    {
                        gui::App::Get().SetDebugHighlightEnabled(!gui::App::Get().DebugHighlightEnabled());
                    }
                    break;
                default:
                    const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    for (int i = 0; i < StyleCount; ++i)
                        if (Styles[i].key == key && Styles[i].shift == shift) return Style(i);
                    break;
                }
            });
            window.Timer([this](UINT id) { if (id == TickTimer) Tick(); });
            ::SetTimer(window.Handle(), TickTimer, 33, nullptr);

            // 调试检视窗口工具条的「热重载」按钮：本示例需要整树重建（分栏容器
            // 要重新接管 Stage / Queue，自绘控件要重新挂进占位容器），所以注册
            // 自己的回调覆盖 gui::markup 的默认实现。普通 XML 界面不用注册，
            // 库会按属性对账就地刷新（见 gui::markup::ReloadAll）。
            gui::App::Get().SetMarkupReloadHandler([this] { Reload(); });
        }

        int Verify();

    private:
        //----------------------------------------------------------------
        // 界面搭建：构造与热重载共用
        //----------------------------------------------------------------

        // 静态界面树由 MusicPlayer.xml 描述，这里只做三件事：
        //   1) 按 Name 取控件（成员从 shared_ptr 换成裸指针，生命周期归界面树）；
        //   2) 把标记语言不认识的自绘控件挂进同名 *Host 占位容器；
        //   3) 接回事件与数据（键盘 / 定时器不在这里注册，只在构造里一次）。
        void BuildUi()
        {
            Attach(gui::markup::LoadFile(XmlPath()));
        }

        // 把一份（已解析好的）界面文档挂到窗口上：按名取控件 → 分栏接管 → 挂根节点
        void Attach(const gui::markup::Document& doc)
        {
            m_doc = doc;
            Bind(m_doc);
            AttachSplit(m_doc);
            // 窗口根面板只负责挂载；尺寸 / 底色全部由 Root 节点决定
            m_window.RootPanel()->AddChild(m_doc.root);
        }

        // 分栏容器是自定义控件：先从 XAML 取出两栏面板，再让分栏接管它们的父级。
        // Yoga 要求插入的节点没有 owner，所以必须先从 SplitHost 摘掉；
        // 摘之前先取 shared_ptr，摘掉后对象仍由我们持有。此时整棵树还没挂到
        // 窗口上（未 Attach），重挂父级不会破坏视觉树。
        void AttachSplit(const gui::markup::Document& doc)
        {
            auto& splitHost = doc.Find<Panel>(L"SplitHost");
            auto& stagePanel = doc.Find<Panel>(L"Stage");
            auto& queuePanel = doc.Find<Panel>(L"Queue");
            auto stage = stagePanel.shared_from_this();
            auto queue = queuePanel.shared_from_this();
            splitHost.RemoveChild(&stagePanel);
            splitHost.RemoveChild(&queuePanel);
            Grow(*m_split);
            m_split->MinPane1Length(520);
            m_split->MinPane2Length(300);
            RECT client{};
            ::GetClientRect(m_window.Handle(), &client);
            m_split->SplitOffset(static_cast<float>(client.right / m_window.GetScale()) - 344);
            m_split->Pane1(stage);
            m_split->Pane2(queue);
            // SplitHost 只占住 m_split 原来的 flex 位置，分栏自己长满它
            splitHost.AddChild(m_split);
        }

        //----------------------------------------------------------------
        // 热重载：重新读取界面描述文件、重建界面树，并保持运行状态
        //----------------------------------------------------------------

        void Reload()
        {
            // 重建后丢失的输入状态（其余状态本来就存在成员里）
            const std::wstring query = m_search->Text();

            // 先解析新文件，再拆旧界面：描述文件写错时旧界面原样保留，
            // 不会出现「界面已经清空、新树又没建起来」的白屏。
            gui::markup::Document next;
            try
            {
                next = gui::markup::LoadFile(XmlPath());
            }
            catch (const gui::markup::MarkupError& error)
            {
                const std::wstring message = L"热重载失败：" + error.Message();
                std::fprintf(stderr, "[reload] %s\n", winrt::to_string(message).c_str());
                ::OutputDebugStringW(message.c_str());
                return;
            }

            // 先把自己创建的自绘控件从旧树上摘下来：旧父节点析构后，
            // 子控件残留的 m_parent 会悬垂（再挂回去就会触发类型断言）。
            DetachFromParent(*m_spectrum);
            DetachFromParent(*m_depth);
            DetachFromParent(*m_progress);
            DetachFromParent(*m_volume);
            for (auto& slider : m_eqSliders) DetachFromParent(*slider);
            DetachFromParent(*m_list);
            // 两栏面板属于旧文档：先放手，旧文档析构时它们随之消失
            m_split->Pane1(nullptr);
            m_split->Pane2(nullptr);
            DetachFromParent(*m_split);

            // 清空窗口根面板：先拷一份子节点列表，避免边遍历边删
            Panel& rootPanel = *m_window.RootPanel();
            const auto current = rootPanel.Children();
            const std::vector<gui::Control*> children(current.begin(), current.end());
            for (auto* child : children) rootPanel.RemoveChild(child);

            Attach(next);
            ReapplyState(query);
        }

        // 界面描述文件路径。
        // 开发时优先读源码目录那一份：改完 XML 直接点「热重载」就能看到，
        // 不用等构建把文件再拷一遍；源码目录不存在（部署后的 exe）时，
        // 回退到 exe 同龄那份（CMake 拷贝的）。
        static std::wstring XmlPath()
        {
            static const std::wstring source = GUI_MUSIC_XML_SOURCE;
            if (::GetFileAttributesW(source.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                return source;
            }
            return ExeDir() + L"\\MusicPlayer.xml";
        }

        // 从当前父容器摘下控件（父容器一定是 XAML 里的 *Host 占位面板）
        void DetachFromParent(gui::Control& control)
        {
            if (auto* parent = dynamic_cast<Panel*>(control.Parent())) parent->RemoveChild(&control);
        }

        // 把重建后丢失的动态状态贴回新控件：样式 → 均衡器 → 搜索过滤 → 其余文本。
        void ReapplyState(const std::wstring& query)
        {
            // 频谱样式：复用已编译好的 3D 着色器（m_depthReady 保持，不会重复 Compile）
            Style(m_style);
            // 均衡器：滑块值与每档增益文本
            for (size_t i = 0; i < m_eqSliders.size(); ++i)
            {
                m_eqSliders[i]->Value(m_gains[i]);
                m_gainLabels[i]->Text(std::format(L"{} dB", m_gains[i]));
            }
            m_mute->Text(m_volume->Value() > 0 ? L"\uE767" : L"\uE74F");
            // 搜索框：有查询词就写回文本（会触发一次过滤），否则重新应用当前筛选
            if (!query.empty()) m_search->Text(query);
            else SetFilter(m_filter);
            // 播放 / 暂停图标、时间与曲目计数
            m_play->Text(m_playing ? L"\uE769" : L"\uE768");
            m_total->Text(Time(m_progress->Maximum()));
            m_elapsed->Text(Time(m_progress->Value()));
            if (!m_scanning) m_count->Text(std::format(L"{} / {} 首", m_visible.size(), Count()));
            // 曲名 / 说明（与原 SetLibrary / SetPlaying 的写法一致）
            if (m_current >= 0 && m_current < Count())
            {
                const auto& file = m_tracks[m_current];
                m_title->Text(file.stem().wstring());
                m_detail->Text(std::format(L"{}   ·   {}   ·   {}", m_playing ? L"正在播放" : L"已暂停",
                    file.extension().wstring().substr(1), file.parent_path().filename().wstring()));
            }
            else m_title->Text(m_folder.has_filename() ? m_folder.filename().wstring() : m_folder.wstring());
            UpdateHeart();
            // 系统声音模式：SystemMode 对「模式未变」直接返回，先复位标志再套用一次，
            // 让新建的控件回到当前模式应有的可见性与文案
            if (m_systemMode)
            {
                m_systemMode = false;
                SystemMode(true);
            }
        }

        //----------------------------------------------------------------
        // XAML 绑定：与原例子的各个 *() 构造函数一一对应
        //----------------------------------------------------------------

        void Bind(const gui::markup::Document& doc)
        {
            // 曲名 / 说明（原 CTOR 里的 caption 容器）
            m_title = &doc.Find<TextBlock>(L"Title");
            m_detail = &doc.Find<TextBlock>(L"Detail");

            BindHeader(doc);
            BindEqualizer(doc);
            BindTimeline(doc);
            BindTransport(doc);
            BindMonitor(doc);
            BindQueue(doc);
            BindSpectrum(doc);
        }

        void BindHeader(const gui::markup::Document& doc)
        {
            m_localButton = &doc.Find<Button>(L"LocalButton");
            m_systemButton = &doc.Find<Button>(L"SystemButton");
            m_eqButton = &doc.Find<Button>(L"EqualizerButton");
            m_styleButton = &doc.Find<Button>(L"StyleButton");
            States(*m_localButton, Ink(0x635384));
            States(*m_systemButton);
            States(*m_eqButton);
            States(*m_styleButton, Ink(0x51436F));
            m_localButton->Click([this] { SystemMode(false); });
            m_systemButton->Click([this] { SystemMode(true); });
            ToolTip::Set(*m_localButton, L"使用本地歌曲的频谱  S");
            ToolTip::Set(*m_systemButton, L"暂停本地歌曲，监听默认输出设备上的所有声音  S");
            ToolTip::Set(*m_eqButton, L"展开或收起均衡器  E");
            m_eqButton->Click([this] { ToggleEqualizer(); });
            m_styleButton->Click([this] { m_styleMenu->Toggle(*m_styleButton); });

            // 样式下拉菜单是 Popup（浮层，不在静态布局里），内容仍在代码里构建
            auto menu = Row(10);
            menu->Padding(Padding(10, 10));
            Fill(*menu, Ink(0x272437), 13);
            for (bool depth : { false, true })
            {
                auto group = Column(3);
                group->Width(Dim::Point(178));
                auto title = Row();
                title->Padding(Padding(10, 5));
                title->AddChild(Label(depth ? L"3D  频谱" : L"2D  频谱", 12, Lilac, FontWeight::SemiBold));
                group->AddChild(title);
                for (int i = 0; i < StyleCount; ++i)
                {
                    if (Styles[i].depth != depth) continue;
                    auto item = m_styles[i] = Action(L"", 0, 32, 13);
                    item->CornerRadius(7);
                    item->Click([this, i] { Style(i); });
                    group->AddChild(item);
                }
                menu->AddChild(group);
            }
            m_styleMenu->Content(menu);
            m_styleMenu->Offset(0, 8);
        }

        void BindSpectrum(const gui::markup::Document& doc)
        {
            m_spectrumHost = &doc.Find<Panel>(L"SpectrumHost");
            Grow(*m_spectrum);
            m_spectrum->IsHitTestVisible(false);
            m_spectrumHost->AddChild(m_spectrum);

            m_depthHost = &doc.Find<Panel>(L"DepthHost");
            Grow(*m_depth);
            m_depth->IsHitTestVisible(false);
            m_depth->Visibility(gui::Visibility::Collapsed);
            m_depthHost->AddChild(m_depth);
        }

        void BindEqualizer(const gui::markup::Document& doc)
        {
            m_eqPanel = &doc.Find<Panel>(L"EqualizerPanel");
            auto add = [&](const wchar_t* target, Equalizer gains)
            {
                auto& button = doc.Find<Button>(target);
                States(button, Ink(0x51436F));
                button.Click([this, gains] { Preset(gains); });
            };
            add(L"PresetBass", { 5, 2, -2, 0 });
            add(L"PresetVocal", { -3, 1, 4, 1 });
            add(L"PresetBright", { -2, 0, 2, 5 });
            add(L"PresetReset", {});

            constexpr const wchar_t* gainNames[]{ L"Gain0", L"Gain1", L"Gain2", L"Gain3" };
            constexpr const wchar_t* hostNames[]{ L"EqSlider0", L"EqSlider1", L"EqSlider2", L"EqSlider3" };
            for (size_t i = 0; i < m_eqSliders.size(); ++i)
            {
                // 增益文本随热重载变，所以不捕获裸指针，一律走 m_gainLabels[i]
                m_gainLabels[i] = &doc.Find<TextBlock>(gainNames[i]);
                auto slider = m_eqSliders[i] = std::make_shared<TrackBar>();
                // MinWidth 60 挂在 XAML 的占位容器上（它是这一列的最小宽度约束）
                slider->Minimum(-8);
                slider->Maximum(8);
                slider->StepFrequency(1);
                slider->ValueChanged([this, i](double value)
                {
                    m_gains[i] = static_cast<int>(value);
                    m_gainLabels[i]->Text(std::format(L"{} dB", m_gains[i]));
                    m_eqChanged = true;
                });
                doc.Find<Panel>(hostNames[i]).AddChild(slider);
            }
        }

        void BindTimeline(const gui::markup::Document& doc)
        {
            m_localControls = &doc.Find<Panel>(L"LocalControls");
            m_elapsed = &doc.Find<TextBlock>(L"Elapsed");
            m_total = &doc.Find<TextBlock>(L"Total");
            doc.Find<Panel>(L"ProgressHost").AddChild(m_progress);
            m_progress->ValueChanged([this](double value)
            {
                if (m_syncing || !m_audio || m_loading) return;
                m_elapsed->Text(Time(value));
                m_seekPending = true;
            });
        }

        void BindTransport(const gui::markup::Document& doc)
        {
            auto& repeat = doc.Find<Button>(L"RepeatButton");
            States(repeat);
            repeat.Click([this, button = &repeat]
            {
                m_repeatOne = !m_repeatOne;
                button->Text(m_repeatOne ? L"单曲循环" : L"列表循环");
            });
            m_heart = &doc.Find<Button>(L"HeartButton");
            States(*m_heart);
            m_heart->Click([this] { Favorite(); });
            ToolTip::Set(*m_heart, L"收藏或取消收藏当前歌曲  L");

            auto action = [&](const wchar_t* name, const wchar_t* tip)
            {
                auto& button = doc.Find<Button>(name);
                States(button);
                ToolTip::Set(button, tip);
                return &button;
            };
            action(L"PreviousButton", L"上一首  ←")->Click([this] { Step(-1); });
            m_play = &doc.Find<Button>(L"PlayButton");
            States(*m_play, Ink(0xD6C9FF));
            ToolTip::Set(*m_play, L"播放 / 暂停  空格");
            m_play->Click([this] { Toggle(); });
            action(L"NextButton", L"下一首  →")->Click([this] { Step(1); });

            m_mute = action(L"MuteButton", L"静音 / 恢复音量");
            m_mute->Click([this]
            {
                if (m_volume->Value() > 0)
                {
                    m_previousVolume = m_volume->Value();
                    m_volume->Value(0);
                }
                else m_volume->Value(m_previousVolume);
            });
            // 音量条的 MinWidth / Width / FlexShrink 挂在 XAML 的 VolumeHost 上
            doc.Find<Panel>(L"VolumeHost").AddChild(m_volume);
            m_volume->Value(70);
            m_volume->ValueChanged([this](double value)
            {
                m_mute->Text(value ? L"\uE767" : L"\uE74F");
                m_volumeChanged = true;
            });
        }

        void BindMonitor(const gui::markup::Document& doc)
        {
            m_monitorPanel = &doc.Find<Panel>(L"MonitorPanel");
            m_signal = &doc.Find<TextBlock>(L"Signal");
            m_device = &doc.Find<TextBlock>(L"Device");
            m_listen = &doc.Find<Button>(L"ListenButton");
            States(*m_listen, Ink(0x635384));
            ToolTip::Set(*m_listen, L"暂停或继续频谱监听，不控制其他应用的播放  空格");
            m_listen->Click([this] { Toggle(); });
        }

        void BindQueue(const gui::markup::Document& doc)
        {
            m_count = &doc.Find<TextBlock>(L"Count");

            auto& folder = doc.Find<Button>(L"FolderButton");
            States(folder, Ink(0x4C416A));
            folder.Click([this] { Choose(); });
            ToolTip::Set(folder, L"选择音乐文件夹（含子文件夹）  O");

            m_search = &doc.Find<TextBox>(L"SearchBox");
            // 搜索框嵌在深色圆角条里：XAML 已清掉 normal 态，这里补悬停 / 按下，
            // 只保留聚焦时的一条主题紫下划线
            auto searchStyle = m_search->Style();
            searchStyle.pointerOver.Background(Clear).BorderColor(Clear);
            searchStyle.pressed.Background(Clear).BorderColor(Clear);
            m_search->Style(std::move(searchStyle));
            m_search->TextChanged([this] { Filter(); });

            auto& clear = doc.Find<Button>(L"ClearSearchButton");
            States(clear);
            clear.Click([this] { m_search->Text(L""); });
            ToolTip::Set(clear, L"清空搜索");

            constexpr const wchar_t* filterNames[]{ L"FilterAll", L"FilterFavorites", L"FilterRecent" };
            for (int i = 0; i < 3; ++i)
            {
                m_filters[i] = &doc.Find<Button>(filterNames[i]);
                States(*m_filters[i]);
                m_filters[i]->Click([this, i] { SetFilter(i); });
            }

            auto& locate = doc.Find<Button>(L"LocateButton");
            States(locate);
            locate.Click([this]
            {
                m_search->Text(L"");
                SetFilter(0);
                if (m_list->SelectedIndex() >= 0) m_list->ScrollToIndex(m_list->SelectedIndex());
            });
            ToolTip::Set(locate, L"定位当前歌曲");

            auto& reverse = doc.Find<Button>(L"ReverseButton");
            States(reverse);
            reverse.Click([this]
            {
                m_reverse = !m_reverse;
                Filter();
            });
            ToolTip::Set(reverse, L"反转列表顺序");

            m_empty = &doc.Find<Panel>(L"EmptyState");
            m_hint = &doc.Find<TextBlock>(L"EmptyHint");

            m_listHost = &doc.Find<Panel>(L"ListHost");
            Grow(*m_list);
            m_list->Visibility(gui::Visibility::Collapsed);
            m_list->RowHeight(58);
            m_list->ItemCount([this] { return static_cast<int>(m_visible.size()); });
            auto bind = [this](gui::Control& control, int index, bool)
            {
                auto& row = static_cast<Panel&>(control);
                const auto& file = m_tracks[m_visible[index]];
                auto& info = static_cast<Panel&>(*row.GetChild(1));
                static_cast<TextBlock&>(*row.GetChild(0)).Text(std::format(L"{:02}", index + 1));
                static_cast<TextBlock&>(*info.GetChild(0)).Text(file.stem().wstring());
                auto ext = file.extension().wstring().substr(1);
                ::CharUpperBuffW(ext.data(), static_cast<DWORD>(ext.size()));
                static_cast<TextBlock&>(*info.GetChild(1)).Text(ext + L"   ·   " + file.parent_path().filename().wstring());
                static_cast<TextBlock&>(*row.GetChild(2)).Text(m_favorites.contains(file) ? L"\uEB52" : L"");
                ToolTip::Set(row, file.wstring());
            };
            m_list->RenderItem([](int, bool)
            {
                auto row = Row(9);
                row->Padding(Padding(12, 0));
                gui::ControlStyle style;
                style.normal.Background(Clear);
                style.pointerOver.Background(Ink(0x302D42));
                row->Style(std::move(style));
                row->CornerRadius(8);
                row->AddChild(Label(L"", 12, Muted));
                auto info = Column(3);
                Grow(*info);
                info->IsHitTestVisible(false);
                info->AddChild(Label(L"", 14));
                info->AddChild(Label(L"", 11, Muted));
                row->AddChild(info);
                row->AddChild(Label(L"", 14, Ink(0xFF91B2), FontWeight::Normal, Icons));
                return row;
            }, bind);
            // 列表控件跨重载复用：先退掉上一次的回调，避免重载后一次选中被触发两遍
            if (m_selectionToken) m_list->SelectionChanged(m_selectionToken);
            m_selectionToken = m_list->SelectionChanged([this](int row)
            {
                if (!m_rebinding && row >= 0) PlayRow(row);
            });
            m_listHost->AddChild(m_list);
            SetFilter(0);
        }

        //----------------------------------------------------------------
        // 以下业务逻辑与原例子逐行一致
        //----------------------------------------------------------------

        void Listen(bool enable)
        {
            if (enable)
            {
                m_monitor = std::make_unique<SystemAudio>();
                m_started = GetTickCount64();
                m_lastSound = 0;
                m_signal->Text(L"正在连接系统声音…");
                m_device->Text(L"默认输出设备");
                m_spectrum->ClearHistory();
                m_spectrumTime = 0;
                SyncDepth();
            }
            else
            {
                m_monitor.reset();
                m_signal->Text(L"已暂停监听");
            }
            m_listen->Text(enable ? L"暂停监听" : L"继续监听");
        }

        void SystemMode(bool system)
        {
            if (m_systemMode == system) return;
            m_styleMenu->Close();
            if (system)
            {
                if (m_loading)
                {
                    Reset();
                    m_detail->Text(L"按空格播放所选歌曲");
                }
                else if (m_playing)
                {
                    try { SetPlaying(false); }
                    catch (const winrt::hresult_error&) { Fail(L"请检查音频输出设备"); }
                }
            }
            m_systemMode = system;
            Listen(system);
            const auto localVisibility = system ? gui::Visibility::Collapsed : gui::Visibility::Visible;
            m_eqButton->Visibility(localVisibility);
            m_localControls->Visibility(localVisibility);
            m_monitorPanel->Visibility(system ? gui::Visibility::Visible : gui::Visibility::Collapsed);
            PaintButton(*m_localButton, system ? Clear : Ink(0x51436F), system ? Muted : White);
            PaintButton(*m_systemButton, system ? Ink(0x51436F) : Clear, system ? White : Muted);
            if (!system)
            {
                m_spectrum->ClearHistory();
                if (m_audio)
                    UpdateSpectrum(m_audio->Spectrum(), m_progress->Value());
                else Preview();
            }
        }

        void MonitorTick()
        {
            if (!m_monitor || ::IsIconic(m_window.Handle())) return;
            const auto frame = m_monitor->Read();
            const auto now = GetTickCount64();
            if (std::ranges::max(frame.bands) > .01f) m_lastSound = now;
            const auto silent = now - m_lastSound;
            if (FAILED(frame.status))
            {
                m_signal->Text(L"输出设备不可用，正在重试…");
                m_device->Text(std::format(L"请检查 Windows 声音设置  ·  0x{:08X}", unsigned(frame.status)));
            }
            else if (frame.status == S_OK)
            {
                m_signal->Text(m_lastSound && silent < 350 ? L"正在监听系统声音" : L"等待声音，请在其他应用播放音乐");
                m_device->Text(frame.device);
            }
            if (!m_lastSound) return;
            if (silent < 1200)
                UpdateSpectrum(frame.bands, (now - m_started) / 1000.);
            else
            {
                m_lastSound = 0;
                m_spectrum->ClearHistory();
                SyncDepth();
            }
        }

        void Style(int selected)
        {
            m_styleMenu->Close();
            const auto& style = Styles[selected];
            const bool depth = style.depth;
            if (depth && !m_depthReady)
            {
                m_depthReady = m_depth->Compile(SpectrumShader);
                if (!m_depthReady)
                {
                    m_detail->Text(L"3D 频谱编译失败，已保留原样式");
                    ToolTip::Set(*m_styleButton, winrt::to_hstring(m_depth->Diagnostics()).c_str());
                    return;
                }
            }
            m_style = selected;
            m_styleButton->Text(std::format(L"{}D   ·   {}    ▾", depth ? 3 : 2, style.name));
            ToolTip::Set(*m_styleButton, L"数字键切换频谱，按住 Shift 选择另一组");
            for (int i = 0; i < StyleCount; ++i)
            {
                m_styles[i]->Text(std::format(L"{}   {}{}   {}", Styles[i].name, Styles[i].shift ? L"Shift+" : L"",
                    Styles[i].key, i == selected ? L"✓" : L"　"));
                PaintButton(*m_styles[i], i == selected ? Ink(0x51436F) : Clear, White, Ink(0x473F61));
            }
            // 占位容器与控件同进退：Visibility 决定它在 stage 里是否占空间
            const auto spectrumVisibility = depth ? gui::Visibility::Collapsed : gui::Visibility::Visible;
            const auto depthVisibility = depth ? gui::Visibility::Visible : gui::Visibility::Collapsed;
            m_spectrum->Visibility(spectrumVisibility);
            m_spectrumHost->Visibility(spectrumVisibility);
            m_depth->Visibility(depthVisibility);
            m_depthHost->Visibility(depthVisibility);
            if (depth) SyncDepth();
            else m_spectrum->StyleIndex(style.effect);
        }

        void SyncDepth()
        {
            if (!Styles[m_style].depth) return;
            const auto pulse = m_spectrum->Pulse();
            m_depth->Parameters({ float(Styles[m_style].effect), pulse.bass, pulse.mid, pulse.high });
            m_depth->Time(m_spectrumTime);
            m_depth->PixelConstants(m_spectrum->History());
        }

        void UpdateSpectrum(const Bands& bands, double seconds)
        {
            m_spectrum->Update(bands, seconds);
            m_spectrumTime = static_cast<float>(seconds);
            SyncDepth();
        }

        void ToggleEqualizer()
        {
            const bool show = m_eqPanel->Visibility() == gui::Visibility::Collapsed;
            m_eqPanel->Visibility(show ? gui::Visibility::Visible : gui::Visibility::Collapsed);
            PaintButton(*m_eqButton, Ink(show ? 0x51436F : 0x252333), show ? White : Lilac);
        }

        void Preset(Equalizer gains)
        {
            for (size_t i = 0; i < gains.size(); ++i) m_eqSliders[i]->Value(gains[i]);
        }

        int Count() const { return static_cast<int>(m_tracks.size()); }

        void SetFilter(int filter)
        {
            m_filter = filter;
            for (int i = 0; i < 3; ++i)
                PaintButton(*m_filters[i], i == filter ? Ink(0x51436F) : Clear, i == filter ? White : Muted);
            Filter();
        }

        // List rows are transient. Playback and history always refer to the unfiltered library.
        void Filter(bool resetScroll = true)
        {
            m_visible.clear();
            const auto& query = m_search->Text();
            auto append = [&](int id)
            {
                const auto& file = m_tracks[id];
                if (m_filter == 1 && !m_favorites.contains(file)) return;
                if (query.empty() || ::StrStrIW(file.c_str(), query.c_str())) m_visible.push_back(id);
            };
            if (m_filter == 2)
            {
                for (int id : m_history) append(id);
            }
            else
            {
                for (int i = 0; i < Count(); ++i) append(i);
            }
            if (m_reverse) std::ranges::reverse(m_visible);
            m_rebinding = true;
            m_list->SelectedIndex(-1);
            m_list->Refresh();
            if (resetScroll) m_list->ScrollOffset(0);
            Highlight();
            m_rebinding = false;
            const bool empty = m_visible.empty();
            // 列表与占位容器同进退：容器的 Visibility 决定列里是否留出这块空间
            const auto listVisibility = empty ? gui::Visibility::Collapsed : gui::Visibility::Visible;
            m_list->Visibility(listVisibility);
            m_listHost->Visibility(listVisibility);
            m_empty->Visibility(empty ? gui::Visibility::Visible : gui::Visibility::Collapsed);
            m_hint->Text(m_folder.empty() ? L"选择文件夹后，歌曲会显示在这里" :
                !Count() ? L"没有找到支持的歌曲" : !query.empty() ? L"没有匹配的歌曲" :
                m_filter == 1 ? L"点击播放区的爱心收藏歌曲" : L"还没有播放记录");
            if (!m_scanning) m_count->Text(std::format(L"{} / {} 首", m_visible.size(), Count()));
        }

        void Highlight()
        {
            auto it = std::ranges::find(m_visible, m_current);
            m_list->SelectedIndex(it == m_visible.end() ? -1 : static_cast<int>(it - m_visible.begin()));
        }

        void UpdateHeart()
        {
            const bool liked = m_current >= 0 && m_favorites.contains(m_tracks[m_current]);
            m_heart->Text(liked ? L"\uEB52" : L"\uEB51");
            PaintButton(*m_heart, Clear, liked ? Ink(0xFF91B2) : Muted);
            m_heart->IsHitTestVisible(m_current >= 0);
        }

        void Favorite()
        {
            if (m_current < 0) return;
            const auto& file = m_tracks[m_current];
            if (!m_favorites.erase(file)) m_favorites.insert(file);
            UpdateHeart();
            Filter(false);
        }

        void Choose()
        {
            try
            {
                auto path = PickFolder(m_window.Handle());
                if (path.empty()) return;
                if (m_scanning) m_scanning.Cancel();
                m_folder = path;
                m_pending = std::make_shared<Library>();
                m_scanning = Scan(path, m_pending);
                m_count->Text(L"扫描中…");
            }
            catch (const winrt::hresult_error&) { m_detail->Text(L"无法打开文件夹，请重试"); }
        }

        void SetLibrary(Library tracks)
        {
            Reset();
            m_current = -1;
            m_order.clear();
            m_history.clear();
            m_tracks = std::move(tracks);
            m_reverse = false;
            m_search->Text(L"");
            SetFilter(0);
            UpdateHeart();
            m_title->Text(m_folder.has_filename() ? m_folder.filename().wstring() : m_folder.wstring());
            m_detail->Text(Count() ? L"点击列表中的歌曲，或按空格开始播放" : L"请选择其他音乐文件夹");
        }

        void Reset()
        {
            if (m_loading) m_loading.Cancel();
            m_loading = nullptr;
            m_audio.reset();
            m_playing = false;
            m_play->Text(L"\uE768");
            m_elapsed->Text(L"00:00");
            m_total->Text(L"00:00");
            m_progress->Value(0);
            m_progress->IsEnabled(false);
            m_seekPending = false;
            if (!m_systemMode) Preview();
        }

        void Preview()
        {
            m_spectrum->Preview();
            m_spectrumTime = 0;
            SyncDepth();
        }

        void PlayRow(int row)
        {
            // Freeze the queue so edits to search/history cannot interrupt or reorder playback.
            m_order = m_visible;
            m_orderIndex = row;
            Open(m_order[row]);
        }

        void Open(int index)
        {
            SystemMode(false);
            Reset();
            m_current = index;
            UpdateHeart();
            m_rebinding = true;
            Highlight();
            m_rebinding = false;
            const auto& file = m_tracks[index];
            m_title->Text(file.stem().wstring());
            m_detail->Text(L"正在打开歌曲…");
            m_audio = std::make_shared<Audio>();
            m_loading = Audio::Open(m_audio, file.wstring());
        }

        void Step(int delta)
        {
            if (m_order.empty())
            {
                if (m_visible.empty()) return;
                PlayRow(delta < 0 ? static_cast<int>(m_visible.size()) - 1 : 0);
            }
            else
            {
                const int size = static_cast<int>(m_order.size());
                m_orderIndex = (m_orderIndex + delta + size) % size;
                Open(m_order[m_orderIndex]);
            }
            if (m_list->SelectedIndex() >= 0) m_list->ScrollToIndex(m_list->SelectedIndex());
        }

        void SetPlaying(bool playing)
        {
            m_audio->Play(playing);
            m_playing = playing;
            m_play->Text(playing ? L"\uE769" : L"\uE768");
            auto& file = m_tracks[m_current];
            m_detail->Text(std::format(L"{}   ·   {}   ·   {}", playing ? L"正在播放" : L"已暂停",
                file.extension().wstring().substr(1), file.parent_path().filename().wstring()));
        }

        void Toggle()
        {
            if (m_systemMode) return Listen(!m_monitor);
            if (m_loading) return;
            if (!Count())
            {
                if (!m_scanning) Choose();
                return;
            }
            if (!m_audio)
            {
                if (m_current < 0) Step(1);
                else Open(m_current);
                return;
            }
            try { SetPlaying(!m_playing); }
            catch (const winrt::hresult_error&) { Fail(L"请检查音频输出设备"); }
        }

        void Fail(const std::wstring& message)
        {
            Reset();
            m_detail->Text(message);
        }

        void Tick()
        {
            if (Styles[m_style].depth && FAILED(m_depth->RenderResult()))
            {
                Style(0);
                m_detail->Text(L"3D 渲染失败，已切回 2D 频谱");
            }
            if (m_scanning && m_scanning.Status() != AsyncStatus::Started)
            {
                auto scan = std::exchange(m_scanning, nullptr);
                if (scan.Status() == AsyncStatus::Completed) SetLibrary(std::move(*m_pending));
                else
                {
                    m_count->Text(std::format(L"{} 首", Count()));
                    m_detail->Text(L"无法读取目录，请重新选择");
                }
                m_pending.reset();
            }
            if (m_systemMode) return MonitorTick();
            if (!m_audio) return;
            try
            {
                if (m_loading)
                {
                    if (m_loading.Status() == AsyncStatus::Started) return;
                    auto load = std::exchange(m_loading, nullptr);
                    load.GetResults();
                    m_progress->Maximum(m_audio->Duration());
                    m_total->Text(Time(m_progress->Maximum()));
                    m_progress->IsEnabled(true);
                    m_audio->Volume(m_volume->NormalizedValue());
                    m_audio->SetEqualizer(m_gains);
                    m_eqChanged = false;
                    SetPlaying(true);
                    std::erase(m_history, m_current);
                    m_history.insert(m_history.begin(), m_current);
                    if (m_history.size() > 100) m_history.pop_back();
                    if (m_filter == 2) Filter(false);
                }
                if (m_audio->Failed()) return Fail(L"音频设备异常，请检查后重新播放");
                if (m_eqChanged)
                {
                    m_audio->SetEqualizer(m_gains);
                    m_eqChanged = false;
                }
                if (m_volumeChanged)
                {
                    m_audio->Volume(m_volume->NormalizedValue());
                    m_volumeChanged = false;
                }
                // Seek only once when the thumb is released. Keep painting live audio while dragging.
                const bool dragging = m_progress->HasPseudoClass(gui::PseudoClass::Pressed);
                if (m_seekPending && !dragging)
                {
                    m_seekPending = false;
                    m_audio->Seek(std::min(m_progress->Value(), std::max(0., m_progress->Maximum() - .01)));
                    m_spectrum->ClearHistory();
                    m_spectrumTime = static_cast<float>(m_audio->Position());
                    SyncDepth();
                }
                if (!m_playing) return;
                if (!dragging && m_audio->Finished())
                {
                    Step(m_repeatOne ? 0 : 1);
                    return;
                }
                if (::IsIconic(m_window.Handle())) return;
                const double position = m_audio->Position();
                UpdateSpectrum(m_audio->Spectrum(), position);
                if (dragging) return;
                m_syncing = true;
                m_progress->Value(position);
                m_syncing = false;
                m_elapsed->Text(Time(position));
            }
            catch (const winrt::hresult_error& error)
            {
                Fail(error.code() == E_FAIL ? error.message().c_str() : L"无法播放，请检查文件或音频设备");
            }
        }

        gui::Window& m_window;
        // 当前界面描述文档：热重载时整体替换，旧界面树随之析构
        gui::markup::Document m_doc;
        fs::path m_folder;
        Library m_tracks;
        std::vector<int> m_visible, m_order, m_history;
        std::set<fs::path> m_favorites;
        int m_current = -1, m_orderIndex = 0, m_filter = 0;
        bool m_reverse = false, m_rebinding = false;
        // XAML 之外的控件：自绘 / 自定义，代码持有
        std::shared_ptr<gui::SplitContainer> m_split = std::make_shared<gui::SplitContainer>();
        std::shared_ptr<gui::Popup> m_styleMenu = std::make_shared<gui::Popup>();
        std::array<std::shared_ptr<Button>, StyleCount> m_styles;
        std::shared_ptr<TrackBar> m_progress = std::make_shared<TrackBar>();
        std::shared_ptr<TrackBar> m_volume = std::make_shared<TrackBar>();
        std::array<std::shared_ptr<TrackBar>, 4> m_eqSliders;
        std::shared_ptr<Spectrum> m_spectrum = std::make_shared<Spectrum>();
        std::shared_ptr<gui::D3DView> m_depth = std::make_shared<gui::D3DView>();
        std::shared_ptr<gui::VirtualListView> m_list = std::make_shared<gui::VirtualListView>();
        // 列表选中回调的 token：控件跨重载复用，重绑前先退掉旧回调
        winrt::event_token m_selectionToken{};
        // XAML 描述的控件：生命周期归界面树，这里只留裸指针
        gui::TextBox* m_search = nullptr;
        std::array<gui::Button*, 3> m_filters{};
        gui::Button* m_heart = nullptr, * m_eqButton = nullptr;
        gui::Button* m_localButton = nullptr, * m_systemButton = nullptr, * m_listen = nullptr;
        gui::Button* m_styleButton = nullptr;
        gui::Button* m_play = nullptr, * m_mute = nullptr;
        gui::Panel* m_localControls = nullptr;
        gui::Panel* m_monitorPanel = nullptr;
        gui::Panel* m_eqPanel = nullptr;
        gui::Panel* m_empty = nullptr;
        gui::Panel* m_spectrumHost = nullptr, * m_depthHost = nullptr, * m_listHost = nullptr;
        gui::TextBlock* m_signal = nullptr;
        gui::TextBlock* m_device = nullptr;
        gui::TextBlock* m_title = nullptr;
        gui::TextBlock* m_detail = nullptr;
        gui::TextBlock* m_elapsed = nullptr;
        gui::TextBlock* m_total = nullptr;
        gui::TextBlock* m_count = nullptr;
        gui::TextBlock* m_hint = nullptr;
        // 均衡器四档增益文本（随热重载变，回调与回填都按成员取值）
        std::array<gui::TextBlock*, 4> m_gainLabels{};
        // 状态
        std::unique_ptr<SystemAudio> m_monitor;
        bool m_systemMode = false;
        ULONGLONG m_started = 0, m_lastSound = 0;
        Equalizer m_gains{};
        bool m_eqChanged = false;
        std::shared_ptr<Library> m_pending;
        IAsyncAction m_scanning{ nullptr }, m_loading{ nullptr };
        std::shared_ptr<Audio> m_audio;
        bool m_playing = false, m_repeatOne = false, m_syncing = false;
        bool m_seekPending = false, m_volumeChanged = false;
        double m_previousVolume = 70;
        int m_style = 0;
        float m_spectrumTime = 0;
        bool m_depthReady = false;
    };

    int Player::Verify()
    {
        auto paint = [&]
        {
            for (int i = 0; i < 2; ++i) ::SendMessageW(m_window.Handle(), WM_PAINT, 0, 0);
        };
        auto pointer = [&](gui::Control& control, UINT message, float x, float y)
        {
            const auto pt = control.PointToRoot({ x, y });
            const auto scale = m_window.GetScale();
            ::SendMessageW(m_window.Handle(), message, message == WM_LBUTTONUP ? 0 : MK_LBUTTON,
                MAKELPARAM(std::lround(pt.X * scale), std::lround(pt.Y * scale)));
        };
        auto click = [&](gui::Control& control)
        {
            for (UINT message : { WM_LBUTTONDOWN, WM_LBUTTONUP })
                pointer(control, message, float(control.ActualWidth() / 2), float(control.ActualHeight() / 2));
            paint();
        };
        paint();
        std::fprintf(stderr, "[v] paint1\n");
        if (m_spectrum->ActualWidth() < 450 || m_spectrum->ActualHeight() < 150 ||
            m_progress->ActualWidth() < 250 || m_play->ActualWidth() < 58) return 1;
        std::fprintf(stderr, "[v] layout ok %gx%g spec %gx%g prog %g play %g\n",
            m_spectrum->ActualWidth(), m_spectrum->ActualHeight(),
            m_spectrum->ActualWidth(), m_spectrum->ActualHeight(),
            m_progress->ActualWidth(), m_play->ActualWidth());
        if (!Supported(L"测试.Mp3") || Supported(L"image.png")) return 2;
        std::fprintf(stderr, "[v] supported ok\n");

        Samples samples{};
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = std::sin(i * 2 * std::numbers::pi_v<float> * 1000 / 48000);
        std::fprintf(stderr, "[v] samples ok\n");
        const auto bands = Analyze(samples, 48000);
        std::fprintf(stderr, "[v] analyze ok\n");
        const auto peak = std::ranges::max_element(bands);
        std::fprintf(stderr, "[v] peak %g at %d front %g\n", *peak, int(peak - bands.begin()), bands.front());
        if (*peak < .9f || peak - bands.begin() != 35 || bands.front() > .1f) return 3;
        std::fprintf(stderr, "[v] check3 ok\n");
        // A sustained note must decay, a second attack must fire, and seeking clears the response.
        Bands kick{};
        kick[7] = .8f;
        std::fprintf(stderr, "[v] before update\n");
        UpdateSpectrum(kick, .033);
        std::fprintf(stderr, "[v] after update bass %g high %g\n", m_spectrum->Pulse().bass, m_spectrum->Pulse().high);
        if (m_spectrum->Pulse().bass < .9f || m_spectrum->Pulse().high != 0) return 26;
        for (int i = 2; i < 20; ++i) UpdateSpectrum(kick, .033*i);
        std::fprintf(stderr, "[v] decay %g\n", m_spectrum->Pulse().bass);
        if (m_spectrum->Pulse().bass > .03f) return 27;
        UpdateSpectrum({}, .66);
        std::fprintf(stderr, "[v] silence %g\n", m_spectrum->Pulse().bass);
        UpdateSpectrum(kick, .693);
        std::fprintf(stderr, "[v] attack %g\n", m_spectrum->Pulse().bass);
        if (m_spectrum->Pulse().bass < .9f) return 28;
        m_spectrum->ClearHistory();
        std::fprintf(stderr, "[v] cleared\n");
        Bands cymbal{};
        cymbal[55] = .75f;
        UpdateSpectrum(cymbal, .72);
        std::fprintf(stderr, "[v] cymbal %g %g\n", m_spectrum->Pulse().bass, m_spectrum->Pulse().high);
        if (m_spectrum->Pulse().bass != 0 || m_spectrum->Pulse().high < .9f) return 29;
        for (int i = 0; i < StyleCount; ++i)
        {
            std::fprintf(stderr, "[v] style %d opening\n", i);
            click(*m_styleButton);
            std::fprintf(stderr, "[v] style %d opened=%d h=%g\n", i, m_styleMenu->IsOpen(),
                m_styles[i]->ActualHeight());
            if (!m_styleMenu->IsOpen() || m_styles[i]->ActualHeight() < 30) return 18;
            click(*m_styles[i]);
            std::fprintf(stderr, "[v] style %d picked=%d open=%d\n", i, m_style, m_styleMenu->IsOpen());
            if (m_styleMenu->IsOpen() || m_style != i)
            {
                std::fprintf(stderr, "Style %d: %s\n", i, m_depth->Diagnostics().c_str());
                return 19;
            }
            auto frames = m_depth->FrameCount();
            UpdateSpectrum(bands, 1. + .033*i);
            paint();
            if (Styles[i].depth && (m_depth->RenderResult() != S_OK || m_depth->FrameCount() <= frames ||
                m_depth->ActualHeight() < 150 || m_spectrum->Visibility() != gui::Visibility::Collapsed)) return 20;
            if (!Styles[i].depth && m_depth->FrameCount() != frames) return 21;
        }
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, '1', 0);
        paint();
        if (m_style != 0 || m_spectrum->ActualWidth() < 450) return 22;
        std::fprintf(stderr, "[v] key1 ok style=%d\n", m_style);

        m_folder = L"Music";
        Library tracks;
        for (int i = 0; i < 2000; ++i) tracks.emplace_back(std::format(L"音乐库/测试歌曲 {:04}.mp3", i));
        SetLibrary(std::move(tracks));
        paint();
        std::fprintf(stderr, "[v] library ok\n");
        const auto initialWidth = m_spectrum->ActualWidth();
        const float divider = m_split->SplitOffset();
        pointer(*m_split, WM_LBUTTONDOWN, divider, 122);
        pointer(*m_split, WM_MOUSEMOVE, divider - 85, 122);
        pointer(*m_split, WM_LBUTTONUP, divider - 85, 122);
        paint();
        std::fprintf(stderr, "[v] drag ok %g -> %g\n", initialWidth, m_spectrum->ActualWidth());
        if (m_spectrum->ActualWidth() > initialWidth - 80) return 6;
        m_window.SetSize(850, 540);
        paint();
        std::fprintf(stderr, "[v] resize ok pane2=%g search=%g\n", m_split->Pane2()->ActualWidth(),
            m_search->ActualWidth());
        if (m_split->Pane2()->ActualWidth() < 299 || m_search->ActualWidth() < 150) return 7;
        const auto height = m_spectrum->ActualHeight();
        click(*m_eqButton);
        std::fprintf(stderr, "[v] eq ok panel=%g spec=%g\n", m_eqPanel->ActualHeight(),
            m_spectrum->ActualHeight());
        if (m_eqPanel->ActualHeight() < 80 || m_spectrum->ActualHeight() >= height ||
            m_spectrum->ActualHeight() < 75) return 8;
        click(*m_styleButton);
        std::fprintf(stderr, "[v] reopen=%d\n", m_styleMenu->IsOpen());
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, VK_ESCAPE, 0);
        std::fprintf(stderr, "[v] esc open=%d style=%d\n", m_styleMenu->IsOpen(), m_style);
        if (m_styleMenu->IsOpen() || m_style != 0) return 23;
        click(*m_styleButton);
        std::fprintf(stderr, "[v] reopen2=%d\n", m_styleMenu->IsOpen());
        click(*m_styles.back());
        std::fprintf(stderr, "[v] last style=%d depthH=%g result=0x%08X\n", m_style,
            m_depth->ActualHeight(), unsigned(m_depth->RenderResult()));
        if (m_style != StyleCount - 1 || m_depth->ActualHeight() < 75 || m_depth->RenderResult() != S_OK) return 24;
        // Exercise both source buttons without starting the system capture timer.
        const auto localHeight = m_depth->ActualHeight();
        click(*m_systemButton);
        std::fprintf(stderr, "[v] system mode=%d monitor=%d depthH=%g local=%d listenW=%g\n",
            int(m_systemMode), bool(m_monitor), m_depth->ActualHeight(),
            int(m_localControls->Visibility() == gui::Visibility::Collapsed), m_listen->ActualWidth());
        if (!m_systemMode || !m_monitor || m_depth->ActualHeight() <= localHeight ||
            m_localControls->Visibility() != gui::Visibility::Collapsed || m_listen->ActualWidth() < 90) return 30;
        click(*m_listen);
        std::fprintf(stderr, "[v] listen toggled monitor=%d\n", bool(m_monitor));
        if (m_monitor || !m_systemMode) return 31;
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, VK_SPACE, 0);
        std::fprintf(stderr, "[v] space monitor=%d\n", bool(m_monitor));
        if (!m_monitor || m_loading) return 32;
        click(*m_localButton);
        std::fprintf(stderr, "[v] back local system=%d style=%d depthH=%g local=%g\n", int(m_systemMode),
            m_style, m_depth->ActualHeight(), localHeight);
        if (m_monitor || m_systemMode || m_style != StyleCount - 1 ||
            std::abs(m_depth->ActualHeight() - localHeight) > 1) return 33;
        Style(0);
        paint();
        Preset({ 5, 2, -2, 0 });
        if (m_gains != Equalizer{ 5, 2, -2, 0 }) return 9;
        click(*m_eqSliders[0]);
        if (m_gains[0] != 0) return 10;
        click(*m_eqButton);
        if (std::abs(m_spectrum->ActualHeight() - height) > 1) return 11;
        m_list->ScrollToIndex(80);
        paint();
        if (m_list->Children().empty() || m_list->Children().size() > 20 || m_list->ScrollOffset() < 1 ||
            m_spectrum->ActualHeight() < 130 || m_volume->ActualWidth() < 66) return 4;

        // Model a playing song without needing a sound card or real files.
        m_current = 80;
        m_history = { 80, 120 };
        UpdateHeart();
        click(*m_heart);
        click(*m_filters[1]);
        if (m_visible != std::vector<int>{ 80 } || m_list->SelectedIndex() != 0 || m_loading) return 12;
        click(*m_filters[2]);
        if (m_visible != m_history) return 13;
        click(*m_filters[0]);
        click(*m_search);
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, VK_SPACE, 0);
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, 'S', 0);
        if (m_systemMode) return 34;
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, '5', 0);
        if (m_style != 0) return 25;
        for (wchar_t ch : std::wstring_view(L"歌曲 0120"))
            ::SendMessageW(m_window.Handle(), WM_CHAR, ch, 0);
        paint();
        if (m_visible != std::vector<int>{ 120 } || m_list->SelectedIndex() != -1 || m_loading)
        {
            std::fprintf(stderr, "search '%s', focused %d, rows %zu, selected %d, loading %d\n",
                winrt::to_string(m_search->Text()).c_str(), m_search->IsFocused(), m_visible.size(),
                m_list->SelectedIndex(), bool(m_loading));
            return 14;
        }
        click(*m_filters[1]);
        if (m_search->IsFocused() || !m_visible.empty() || !m_list->Children().empty()) return 15;
        m_search->Text(L"");
        click(*m_heart);
        if (!m_visible.empty() || m_current != 80 || m_loading) return 16;
        SetFilter(0);
        for (int i = 0; i < 10; ++i)
        {
            m_search->Text(i % 2 == 0 ? L"不存在" : L"MP3");
            paint();
            m_list->ScrollToIndex(1999);
            paint();
            if (m_list->Children().size() > 20 || (i % 2 == 0) != m_visible.empty()) return 17;
        }
        SetLibrary({});
        paint();
        if (!m_list->Children().empty() || m_progress->IsEnabled()) return 5;

        // 热重载：重新读取 MusicPlayer.xml 重建界面树，检查控件重新绑定且状态保留。
        // 重载前后各打一行「根的子节点数 + 频谱的父控件名」，用于确认结构仍是同一套。
        auto hierarchy = [&](const char* tag)
        {
            auto* root = dynamic_cast<gui::Panel*>(m_doc.root.get());
            auto* parent = m_spectrum->Parent();
            std::fprintf(stderr, "[v] tree %s rootChildren=%zu spectrumParent=%s\n", tag,
                root ? root->ChildCount() : 0, parent ? winrt::to_string(parent->Name()).c_str() : "<null>");
        };
        hierarchy("before");
        const gui::Control* oldRoot = m_doc.root.get();
        const int style = m_style;
        const double gain = m_eqSliders[1]->Value();
        Reload();
        paint();
        hierarchy("after");
        std::fprintf(stderr, "[v] reload ok root=%p style=%d\n", m_doc.root.get(), m_style);
        // 根控件换了（确实重建过），且新根仍是 Panel
        if (m_doc.root.get() == oldRoot || !dynamic_cast<gui::Panel*>(m_doc.root.get())) return 40;
        // XAML 描述的控件重新绑定成功，自绘控件重新挂进了新树
        if (!m_search || !m_title || !m_spectrum || !m_list || !m_progress || !m_spectrum->Parent()) return 41;
        // 频谱样式保留（按钮文本仍写着对应样式名，说明 Style 回填过）
        if (m_style != style || m_styleButton->Text().find(Styles[style].name) == std::wstring::npos) return 42;
        // 均衡器滑块值仍是重载前的增益
        if (m_eqSliders[1]->Value() != gain || std::abs(m_eqSliders[1]->Value() - m_gains[1]) > 1e-9) return 43;
        // 3D 样式下重建后仍能正常出图
        if (Styles[m_style].depth && FAILED(m_depth->RenderResult())) return 44;
        return 0;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int show)
{
    const bool verify = std::wstring_view(commandLine) == L"--verify";
    music::InstallCrashLogging();
    // 冒烟测试在控制台里跑：断言走 stderr 而不是模态对话框，避免 ctest 卡住
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    gui::App::Init();
    gui::Window window(L"Echo  ·  音乐与频谱");
    if (!window.IsValid()) return 1;
    const BOOL dark = TRUE;
    const COLORREF caption = RGB(17, 16, 28);
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    window.SetMinSize(850, 540);
    MONITORINFO screen{ sizeof(screen) };
    float width = 1120, height = 700;
    if (!verify && ::GetMonitorInfoW(::MonitorFromWindow(window.Handle(), MONITOR_DEFAULTTONEAREST), &screen))
    {
        const float scale = static_cast<float>(window.GetScale());
        width = std::min(width, (screen.rcWork.right - screen.rcWork.left) / scale - 26);
        height = std::min(height, (screen.rcWork.bottom - screen.rcWork.top) / scale - 64);
    }
    window.SetSize(width, height);
    std::unique_ptr<music::Player> player;
    try
    {
        player = std::make_unique<music::Player>(window);
    }
    catch (const gui::markup::MarkupError& error)
    {
        // XAML 写错时给出 source:line，便于定位到具体节点
        std::fprintf(stderr, "[MarkupError] %s\n", winrt::to_string(error.Message()).c_str());
        window.Destroy();
        return 2;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "[ctor exception] %s\n", error.what());
        window.Destroy();
        return 4;
    }
    if (verify)
    {
        int result = 9;
        try
        {
            result = player->Verify();
        }
        catch (const std::exception& error)
        {
            std::fprintf(stderr, "[verify exception] %s\n", error.what());
        }
        catch (...)
        {
            std::fprintf(stderr, "[verify unknown exception]\n");
        }
        if (result) std::fprintf(stderr, "Music player verification failed at check %d\n", result);
        window.Destroy();
        return result;
    }
    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
