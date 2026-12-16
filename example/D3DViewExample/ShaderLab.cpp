#include "Shaders.h"

#include <gui/Controls/Button.h>
#include <gui/Controls/D3DView.h>
#include <gui/Controls/SplitContainer.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/TextBox.h>
#include <gui/Controls/ToolTip.h>
#include <gui/Core/App.h>
#include <gui/Core/Window.h>

#include <dwmapi.h>
#include <chrono>
#include <cstdio>
#include <format>

int Verify(gui::Window& window);

namespace lab
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    using Dim = gui::DimensionValue;
    using gui::Panel;

    constexpr gui::Color Ink(unsigned rgb)
    {
        return { 255, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) };
    }
    constexpr auto Accent = Ink(0x74E4C0);
    constexpr auto Background = Ink(0x101419);
    constexpr auto Text = Ink(0xEBF1F4);
    constexpr auto Muted = Ink(0xA6B1C0);

    gui::LengthThickness Pad(float x, float y)
    {
        return { gui::LengthValue::Point(x), gui::LengthValue::Point(y),
                 gui::LengthValue::Point(x), gui::LengthValue::Point(y) };
    }

    void Fill(gui::Control& control, gui::Color color)
    {
        gui::ControlStyle style;
        style.normal.Background(color);
        control.Style(std::move(style));
    }

    void Grow(gui::Control& control)
    {
        control.FlexBasis(Dim::Point(0));
        control.FlexGrow(1);
    }

    auto Row()
    {
        auto row = std::make_shared<Panel>();
        row->FlexDirection(gui::FlexDirection::Row);
        row->ColumnGap(8);
        row->AlignItems(gui::FlexAlign::Center);
        return row;
    }

    auto Label(const std::wstring& text, float size = 13, gui::Color color = Muted)
    {
        auto label = std::make_shared<gui::TextBlock>();
        label->FontFamily(L"Consolas");
        label->FontSize(size);
        label->Foreground(color);
        label->Text(text);
        return label;
    }

    auto Button(const wchar_t* text, float width, winrt::delegate<> click, bool primary = false)
    {
        auto button = std::make_shared<gui::Button>();
        button->FontSize(13);
        button->Text(text);
        button->Width(Dim::Point(width));
        button->Height(Dim::Point(34));
        button->Padding(Pad(2, 0));
        button->BorderThickness(0);
        button->CornerRadius(7);
        gui::ControlStyle style;
        style.normal.Background(primary ? Accent : Ink(0x262F39));
        style.pointerOver.Background(primary ? Ink(0xA1F9D8) : Ink(0x364554));
        style.pressed.Background(primary ? Ink(0x53B59B) : Ink(0x42546A));
        button->Foreground(primary ? Background : Text);
        button->Style(std::move(style));
        button->Click(std::move(click));
        return button;
    }

    class ShaderLab
    {
    public:
        explicit ShaderLab(gui::Window& window) : m_window(window)
        {
            auto& root = *window.RootPanel();
            Fill(root, Background);
            auto header = Row();
            header->Padding(Pad(20, 14));
            header->AddChild(Label(L"//", 24, Accent));
            auto title = Label(L"Shader Lab", 22, Text);
            title->FontWeight(gui::FontWeight::Bold);
            Grow(*title);
            header->AddChild(title);
            header->AddChild(Label(L"示例", 13));
            constexpr const wchar_t* names[]{ L"极光", L"星轨", L"金箔" };
            for (int i = 0; i < 3; ++i)
                header->AddChild(Button(names[i], 70, [this, i] { Select(i); }));
            root.AddChild(header);

            auto split = std::make_shared<gui::SplitContainer>();
            Grow(*split);
            split->MinPane1Length(330);
            split->MinPane2Length(400);
            RECT client{};
            ::GetClientRect(window.Handle(), &client);
            split->SplitOffset(float(client.right / window.GetScale()) * .55f);
            split->Pane1(Preview());
            split->Pane2(Editor());
            root.AddChild(split);
            Select(0);

            window.KeyDown([this](UINT key)
            {
                if (key == VK_F5) Compile();
                if (key == VK_F6) Pause();
            });
            window.Timer([this](UINT id) { if (id == 81) Tick(); });
            ::SetTimer(window.Handle(), 81, 16, nullptr);
        }

        int CheckEditor()
        {
            auto paint = [&] { ::SendMessageW(m_window.Handle(), WM_PAINT, 0, 0); };
            paint();
            if (m_view->FrameCount() == 0 || m_editor->ActualHeight() < 150) return 20;
            m_editor->Text(L"float4 main( {");
            Compile();
            if (m_view->Diagnostics().empty()) return 21;
            Select(1);
            Select(0);
            if (m_editor->Text() != L"float4 main( {") return 22;
            m_editor->Text(m_original[0]);
            Compile();
            paint();
            return m_view->RenderResult() == S_OK && m_view->Diagnostics().empty() ? 0 : 23;
        }

    private:
        std::shared_ptr<Panel> Preview()
        {
            auto pane = std::make_shared<Panel>();
            Fill(*pane, Ink(0x080D14));
            Grow(*m_view);
            pane->AddChild(m_view);
            auto bar = Row();
            bar->Padding(Pad(16, 13));
            bar->AddChild(Label(L"D3D11", 14, Accent));
            Grow(*m_stats);
            bar->AddChild(m_stats);
            m_pause = Button(L"暂停  F6", 88, [this] { Pause(); });
            bar->AddChild(m_pause);
            pane->AddChild(bar);
            return pane;
        }

        std::shared_ptr<Panel> Editor()
        {
            auto pane = std::make_shared<Panel>();
            pane->Padding(Pad(16, 14));
            pane->RowGap(11);
            Fill(*pane, Ink(0x171D25));
            auto toolbar = Row();
            Grow(*m_filename);
            toolbar->AddChild(m_filename);
            m_auto = Button(L"自动编译  开", 101, [this]
            {
                m_live = !m_live;
                m_auto->Text(m_live ? L"自动编译  开" : L"自动编译  关");
                if (m_live && m_dirty) Compile();
            });
            toolbar->AddChild(m_auto);
            toolbar->AddChild(Button(L"编译  F5", 88, [this] { Compile(); }, true));
            pane->AddChild(toolbar);

            Grow(*m_editor);
            m_editor->FontFamily(L"Consolas");
            m_editor->FontSize(14);
            m_editor->Foreground(Ink(0xCAE1E8));
            m_editor->CaretColor(Accent);
            m_editor->SelectionBgColor(Ink(0x34527A));
            m_editor->Padding(Pad(12, 12));
            Fill(*m_editor, Ink(0x0C1118));
            m_editor->CornerRadius(8);
            m_editor->TextChanged([this]
            {
                m_dirty = true;
                m_deadline = Clock::now() + 450ms;
                Status(L"源码已修改", Muted, L"按 F5 编译当前版本");
            });
            pane->AddChild(m_editor);
            auto status = Row();
            Grow(*m_status);
            status->AddChild(m_status);
            status->AddChild(Button(L"恢复示例", 86, [this]
            {
                m_editor->Text(m_original[m_current]);
                Compile();
            }));
            pane->AddChild(status);
            pane->AddChild(m_log);
            return pane;
        }

        void Select(int index)
        {
            if (m_current >= 0) m_drafts[m_current] = m_editor->Text();
            m_current = index;
            constexpr const wchar_t* files[]{ L"aurora.hlsl", L"orbit.hlsl", L"gold.hlsl" };
            m_filename->Text(files[index]);
            m_editor->Text(m_drafts[index]);
            Compile();
        }

        void Status(const std::wstring& title, gui::Color color, const std::wstring& message)
        {
            m_status->Text(title);
            m_status->Foreground(color);
            m_log->Text(message.substr(0, message.find_first_of(L"\r\n")));
            gui::ToolTip::Set(*m_log, message);
        }

        void Compile()
        {
            m_dirty = false;
            const bool ok = m_view->Compile(winrt::to_string(m_editor->Text()));
            const auto& text = m_view->Diagnostics();
            if (text.empty())
                Status(L"编译成功", Accent, L"b0   resolution   time   mouse   parameters");
            else
                Status(ok ? L"编译通过，有警告" : L"编译失败，保留上次画面",
                    ok ? Ink(0xFFCE8B) : Ink(0xFF9499), winrt::to_hstring(text).c_str());
        }

        void Pause()
        {
            m_paused = !m_paused;
            m_pause->Text(m_paused ? L"继续  F6" : L"暂停  F6");
        }

        void Tick()
        {
            const auto now = Clock::now();
            const auto dt = std::chrono::duration<float>(now - m_last).count();
            m_last = now;
            if (::IsIconic(m_window.Handle())) return;
            if (m_dirty && m_live && now >= m_deadline) Compile();
            if (!m_paused) m_view->Time(m_view->Time() + std::min(dt, .1f));
            if (now >= m_nextStats)
            {
                const auto size = m_view->GetVisual().Size();
                auto hr = m_view->RenderResult();
                m_stats->Text(FAILED(hr) ? std::format(L"0x{:08X}", unsigned(hr)) :
                    std::format(L"{} × {} px   {:.1f} s", int(size.x), int(size.y), m_view->Time()));
                m_nextStats = now + 250ms;
            }
        }

        gui::Window& m_window;
        std::shared_ptr<gui::D3DView> m_view = std::make_shared<gui::D3DView>();
        std::shared_ptr<gui::TextBox> m_editor = std::make_shared<gui::TextBox>();
        std::shared_ptr<gui::TextBlock> m_stats = Label(L"");
        std::shared_ptr<gui::TextBlock> m_filename = Label(L"", 15, Text);
        std::shared_ptr<gui::TextBlock> m_status = Label(L"", 14, Accent);
        std::shared_ptr<gui::TextBlock> m_log = Label(L"", 12);
        std::shared_ptr<gui::Button> m_pause, m_auto;
        const std::array<std::wstring, 3> m_original{
            winrt::to_hstring(Shaders[0]).c_str(), winrt::to_hstring(Shaders[1]).c_str(),
            winrt::to_hstring(Shaders[2]).c_str() };
        std::array<std::wstring, 3> m_drafts = m_original;
        int m_current = -1;
        Clock::time_point m_last = Clock::now(), m_deadline{}, m_nextStats{};
        bool m_live = true, m_paused = false, m_dirty = false;
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int show)
{
    gui::App::Init();
    gui::Window window(L"Shader Lab  ·  D3D11");
    if (!window.IsValid()) return 1;
    const BOOL dark = TRUE;
    const COLORREF caption = RGB(16, 20, 25);
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    const bool verify = std::wstring_view(commandLine) == L"--verify";
    window.SetMinSize(800, 490);
    MONITORINFO screen{ sizeof(screen) };
    float width = 1180, height = 720;
    if (!verify && ::GetMonitorInfoW(::MonitorFromWindow(window.Handle(), MONITOR_DEFAULTTONEAREST), &screen))
    {
        const float scale = static_cast<float>(window.GetScale());
        width = std::min(width, (screen.rcWork.right - screen.rcWork.left) / scale - 26);
        height = std::min(height, (screen.rcWork.bottom - screen.rcWork.top) / scale - 64);
    }
    window.SetSize(width, height);
    if (verify)
    {
        int result = Verify(window);
        window.RootPanel()->ClearChildren();
        lab::ShaderLab lab(window);
        if (!result) result = lab.CheckEditor();
        if (result) std::fprintf(stderr, "D3DView verification failed at check %d\n", result);
        window.Destroy();
        return result;
    }
    lab::ShaderLab lab(window);
    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
