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
#include <gui/Rendering/D2D.h>

#include <dwmapi.h>
#include <shobjidl.h>
#include <shlwapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <numbers>
#include <set>
#include <utility>
#include <vector>

namespace music
{
    namespace fs = std::filesystem;
    using namespace winrt::Windows::Foundation;
    using gui::Panel;
    using gui::Button;
    using gui::TextBlock;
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

    class Player
    {
    public:
        explicit Player(gui::Window& window) : m_window(window)
        {
            auto& root = *window.RootPanel();
            root.FlexDirection(gui::FlexDirection::Row);
            Fill(root, Ink(0x11101C));

            auto stage = Column(10);
            stage->Padding(Padding(26, 22));
            stage->AddChild(Header());
            Grow(*m_spectrum);
            m_spectrum->IsHitTestVisible(false);
            stage->AddChild(m_spectrum);
            Grow(*m_depth);
            m_depth->IsHitTestVisible(false);
            m_depth->Visibility(gui::Visibility::Collapsed);
            stage->AddChild(m_depth);
            m_localControls->AddChild(EqualizerPanel());
            auto caption = Column(6);
            caption->AlignItems(gui::FlexAlign::Center);
            m_title->MaxWidth(Dim::Percent(100));
            m_detail->MaxWidth(Dim::Percent(100));
            caption->AddChild(m_title);
            caption->AddChild(m_detail);
            m_localControls->AddChild(caption);
            m_localControls->AddChild(Timeline());
            m_localControls->AddChild(Transport());
            stage->AddChild(m_localControls);
            stage->AddChild(MonitorPanel());
            Grow(*m_split);
            m_split->MinPane1Length(520);
            m_split->MinPane2Length(300);
            RECT client{};
            ::GetClientRect(window.Handle(), &client);
            m_split->SplitOffset(static_cast<float>(client.right / window.GetScale()) - 344);
            m_split->Pane1(stage);
            m_split->Pane2(Queue());
            root.AddChild(m_split);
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
                default:
                    const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    for (int i = 0; i < StyleCount; ++i)
                        if (Styles[i].key == key && Styles[i].shift == shift) return Style(i);
                    break;
                }
            });
            window.Timer([this](UINT id) { if (id == TickTimer) Tick(); });
            ::SetTimer(window.Handle(), TickTimer, 33, nullptr);
        }

        int Verify();

    private:
        std::shared_ptr<Panel> Header()
        {
            auto header = Row(6);
            auto logo = Row(3);
            for (float height : { 11.f, 23.f, 32.f, 18.f, 10.f })
            {
                auto bar = Column();
                bar->Width(Dim::Point(4));
                bar->Height(Dim::Point(height));
                Fill(*bar, Lilac, 2);
                logo->AddChild(bar);
            }
            header->AddChild(logo);
            auto brand = Label(L"Echo", 26, White, FontWeight::Bold, L"Segoe UI");
            Grow(*brand);
            header->AddChild(brand);
            auto sources = Row(2);
            Fill(*sources, Ink(0x252333), 18);
            sources->Padding(Padding(3, 3));
            m_localButton = Action(L"本地播放", 68, 28, 12);
            m_systemButton = Action(L"系统声音", 68, 28, 12);
            PaintButton(*m_localButton, Ink(0x51436F), White, Ink(0x635384));
            PaintButton(*m_systemButton, Clear, Muted);
            m_localButton->Click([this] { SystemMode(false); });
            m_systemButton->Click([this] { SystemMode(true); });
            ToolTip::Set(*m_localButton, L"使用本地歌曲的频谱  S");
            ToolTip::Set(*m_systemButton, L"暂停本地歌曲，监听默认输出设备上的所有声音  S");
            sources->AddChild(m_localButton);
            sources->AddChild(m_systemButton);
            header->AddChild(sources);
            m_eqButton = Action(L"均衡器", 62, 32, 13);
            PaintButton(*m_eqButton, Ink(0x252333), Lilac);
            ToolTip::Set(*m_eqButton, L"展开或收起均衡器  E");
            m_eqButton->Click([this] { ToggleEqualizer(); });
            header->AddChild(m_eqButton);
            m_styleButton = Action(L"", 144, 34, 13);
            PaintButton(*m_styleButton, Ink(0x39314F), Lilac, Ink(0x51436F));
            m_styleButton->Click([this] { m_styleMenu->Toggle(*m_styleButton); });
            header->AddChild(m_styleButton);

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
            return header;
        }

        std::shared_ptr<Panel> MonitorPanel()
        {
            Fill(*m_monitorPanel, Ink(0x211F31), 14);
            m_monitorPanel->Padding(Padding(16, 14));
            auto info = Column(5);
            Grow(*info);
            m_device->MaxWidth(Dim::Percent(100));
            info->AddChild(m_signal);
            info->AddChild(m_device);
            m_monitorPanel->AddChild(info);
            m_listen = Action(L"暂停监听", 98, 36, 13);
            PaintButton(*m_listen, Ink(0x51436F), White, Ink(0x635384));
            ToolTip::Set(*m_listen, L"暂停或继续频谱监听，不控制其他应用的播放  空格");
            m_listen->Click([this] { Toggle(); });
            m_monitorPanel->AddChild(m_listen);
            m_monitorPanel->Visibility(gui::Visibility::Collapsed);
            return m_monitorPanel;
        }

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
            m_spectrum->Visibility(depth ? gui::Visibility::Collapsed : gui::Visibility::Visible);
            m_depth->Visibility(depth ? gui::Visibility::Visible : gui::Visibility::Collapsed);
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

        std::shared_ptr<Panel> EqualizerPanel()
        {
            m_eqPanel = Column(6);
            Fill(*m_eqPanel, Ink(0x211F31), 14);
            m_eqPanel->Padding(Padding(14, 9));
            auto presets = Row(5);
            auto heading = Label(L"均衡器", 14, White, FontWeight::SemiBold);
            Grow(*heading);
            presets->AddChild(heading);
            auto add = [&](const wchar_t* name, Equalizer gains)
            {
                auto button = Action(name, 62, 26, 12);
                PaintButton(*button, Ink(0x353149), Lilac, Ink(0x51436F));
                button->Click([this, gains] { Preset(gains); });
                presets->AddChild(button);
            };
            add(L"低音", { 5, 2, -2, 0 });
            add(L"人声", { -3, 1, 4, 1 });
            add(L"明亮", { -2, 0, 2, 5 });
            add(L"重置", {});
            m_eqPanel->AddChild(presets);
            auto bands = Row(8);
            for (size_t i = 0; i < m_eqSliders.size(); ++i)
            {
                auto band = Column();
                Grow(*band);
                auto labels = Row(2);
                auto hz = Label(std::format(L"{} Hz", Frequencies[i]), 11, Muted);
                Grow(*hz);
                auto gain = Label(L"0 dB", 11, Lilac);
                labels->AddChild(hz);
                labels->AddChild(gain);
                band->AddChild(labels);
                auto slider = m_eqSliders[i] = std::make_shared<TrackBar>();
                slider->MinWidth(Dim::Point(60));
                slider->Minimum(-8);
                slider->Maximum(8);
                slider->StepFrequency(1);
                slider->ValueChanged([this, i, gain](double value)
                {
                    m_gains[i] = static_cast<int>(value);
                    gain->Text(std::format(L"{} dB", m_gains[i]));
                    m_eqChanged = true;
                });
                band->AddChild(slider);
                bands->AddChild(band);
            }
            m_eqPanel->AddChild(bands);
            m_eqPanel->Visibility(gui::Visibility::Collapsed);
            return m_eqPanel;
        }

        std::shared_ptr<Panel> Timeline()
        {
            auto timeline = Row(5);
            timeline->AddChild(m_elapsed);
            Grow(*m_progress);
            m_progress->ValueChanged([this](double value)
            {
                if (m_syncing || !m_audio || m_loading) return;
                m_elapsed->Text(Time(value));
                m_seekPending = true;
            });
            timeline->AddChild(m_progress);
            timeline->AddChild(m_total);
            return timeline;
        }

        std::shared_ptr<Panel> Transport()
        {
            auto row = Row(10);
            auto left = Row();
            Grow(*left);
            auto repeat = Action(L"列表循环", 85, 34, 13);
            PaintButton(*repeat, Ink(0x252333), Lilac);
            repeat->Click([this, button = repeat.get()]
            {
                m_repeatOne = !m_repeatOne;
                button->Text(m_repeatOne ? L"单曲循环" : L"列表循环");
            });
            left->AddChild(repeat);
            m_heart = Action(L"\uEB51", 36, 36, 18, L"收藏或取消收藏当前歌曲  L");
            m_heart->Click([this] { Favorite(); });
            left->AddChild(m_heart);
            UpdateHeart();
            row->AddChild(left);

            auto back = Action(L"\uE892", 42, 42, 20, L"上一首  ←");
            back->Click([this] { Step(-1); });
            row->AddChild(back);
            m_play = Action(L"\uE768", 60, 60, 24, L"播放 / 暂停  空格");
            PaintButton(*m_play, Lilac, Ink(0x1B1234), Ink(0xD6C9FF));
            m_play->Click([this] { Toggle(); });
            row->AddChild(m_play);
            auto next = Action(L"\uE893", 42, 42, 20, L"下一首  →");
            next->Click([this] { Step(1); });
            row->AddChild(next);

            auto right = Row();
            Grow(*right);
            right->JustifyContent(gui::FlexJustify::End);
            m_mute = Action(L"\uE767", 34, 34, 17, L"静音 / 恢复音量");
            m_mute->Click([this]
            {
                if (m_volume->Value() > 0)
                {
                    m_previousVolume = m_volume->Value();
                    m_volume->Value(0);
                }
                else m_volume->Value(m_previousVolume);
            });
            right->AddChild(m_mute);
            m_volume->MinWidth(Dim::Point(66));
            m_volume->Width(Dim::Point(112));
            m_volume->FlexShrink(1);
            m_volume->Value(70);
            m_volume->ValueChanged([this](double value)
            {
                m_mute->Text(value ? L"\uE767" : L"\uE74F");
                m_volumeChanged = true;
            });
            right->AddChild(m_volume);
            row->AddChild(right);
            return row;
        }

        std::shared_ptr<Panel> Queue()
        {
            auto queue = Column(12);
            Fill(*queue, Ink(0x1B1A28));
            queue->Padding(Padding(16, 22));
            auto heading = Row(9);
            heading->Height(Dim::Point(39));
            heading->AddChild(Label(L"\uE90B", 19, Lilac, FontWeight::Normal, Icons));
            auto title = Label(L"音乐库", 19, White, FontWeight::SemiBold);
            Grow(*title);
            heading->AddChild(title);
            heading->AddChild(m_count);
            queue->AddChild(heading);
            auto folder = Action(L"选择音乐文件夹", 0, 41, 14);
            folder->CornerRadius(10);
            PaintButton(*folder, Ink(0x39314F), Lilac, Ink(0x4C416A));
            folder->Click([this] { Choose(); });
            ToolTip::Set(*folder, L"选择音乐文件夹（含子文件夹）  O");
            queue->AddChild(folder);

            auto search = Row(6);
            Fill(*search, Ink(0x12111F), 10);
            search->Padding(Padding(10, 0));
            search->AddChild(Label(L"\uE721", 15, Muted, FontWeight::Normal, Icons));
            Grow(*m_search);
            m_search->Height(Dim::Point(38));
            m_search->FontSize(13);
            // 搜索框嵌在深色圆角条里：不画自己的底色 / 描边 / 圆角，
            // 只保留聚焦时的一条主题紫下划线（默认 Fluent 外观是浅色填充 + 蓝线）
            gui::ControlStyle searchStyle;
            searchStyle.normal.Background(Clear).BorderColor(Clear);
            searchStyle.pointerOver.Background(Clear).BorderColor(Clear);
            searchStyle.pressed.Background(Clear).BorderColor(Clear);
            m_search->Style(std::move(searchStyle));
            m_search->BorderThickness(0);
            m_search->CornerRadius(0);
            m_search->FocusUnderlineColor(Lilac);
            m_search->Padding(Padding(2, 6));
            m_search->Foreground(White);
            m_search->CaretColor(Lilac);
            m_search->PlaceholderColor(Muted);
            m_search->SelectionBgColor(Ink(0x624C94));
            m_search->Placeholder(L"搜索歌曲或文件夹  Ctrl+F");
            m_search->TextChanged([this] { Filter(); });
            search->AddChild(m_search);
            auto clear = Action(L"\uE711", 24, 24, 12, L"清空搜索");
            clear->Click([this] { m_search->Text(L""); });
            search->AddChild(clear);
            queue->AddChild(search);

            auto tools = Row(5);
            constexpr const wchar_t* names[]{ L"全部", L"收藏", L"最近" };
            for (int i = 0; i < 3; ++i)
            {
                auto tab = m_filters[i] = Action(names[i], 52, 30, 13);
                tab->Click([this, i] { SetFilter(i); });
                tools->AddChild(tab);
            }
            auto spacer = Column();
            Grow(*spacer);
            tools->AddChild(spacer);
            auto locate = Action(L"\uE81D", 32, 30, 15, L"定位当前歌曲");
            locate->Click([this]
            {
                m_search->Text(L"");
                SetFilter(0);
                if (m_list->SelectedIndex() >= 0) m_list->ScrollToIndex(m_list->SelectedIndex());
            });
            tools->AddChild(locate);
            auto reverse = Action(L"\uE8CB", 32, 30, 16, L"反转列表顺序");
            reverse->Click([this]
            {
                m_reverse = !m_reverse;
                Filter();
            });
            tools->AddChild(reverse);
            queue->AddChild(tools);

            Grow(*m_empty);
            m_empty->JustifyContent(gui::FlexJustify::Center);
            m_empty->AlignItems(gui::FlexAlign::Center);
            m_empty->AddChild(Label(L"\uE8B7", 46, Ink(0x807399), FontWeight::Normal, Icons));
            m_empty->AddChild(m_hint);
            queue->AddChild(m_empty);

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
            m_list->SelectionChanged([this](int row)
            {
                if (!m_rebinding && row >= 0) PlayRow(row);
            });
            queue->AddChild(m_list);
            SetFilter(0);
            return queue;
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
            m_list->Visibility(empty ? gui::Visibility::Collapsed : gui::Visibility::Visible);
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
        fs::path m_folder;
        Library m_tracks;
        std::vector<int> m_visible, m_order, m_history;
        std::set<fs::path> m_favorites;
        int m_current = -1, m_orderIndex = 0, m_filter = 0;
        bool m_reverse = false, m_rebinding = false;
        std::shared_ptr<gui::SplitContainer> m_split = std::make_shared<gui::SplitContainer>();
        std::shared_ptr<gui::TextBox> m_search = std::make_shared<gui::TextBox>();
        std::array<std::shared_ptr<Button>, 3> m_filters;
        std::shared_ptr<Button> m_heart, m_eqButton;
        std::shared_ptr<Button> m_localButton, m_systemButton, m_listen;
        std::shared_ptr<Panel> m_localControls = Column(10);
        std::shared_ptr<Panel> m_monitorPanel = Row(12);
        std::shared_ptr<TextBlock> m_signal = Label(L"", 15, Lilac, FontWeight::SemiBold);
        std::shared_ptr<TextBlock> m_device = Label(L"", 12, Muted);
        std::unique_ptr<SystemAudio> m_monitor;
        bool m_systemMode = false;
        ULONGLONG m_started = 0, m_lastSound = 0;
        std::shared_ptr<Panel> m_eqPanel;
        std::array<std::shared_ptr<TrackBar>, 4> m_eqSliders;
        Equalizer m_gains{};
        bool m_eqChanged = false;
        std::shared_ptr<Library> m_pending;
        IAsyncAction m_scanning{ nullptr }, m_loading{ nullptr };
        std::shared_ptr<Audio> m_audio;
        bool m_playing = false, m_repeatOne = false, m_syncing = false;
        bool m_seekPending = false, m_volumeChanged = false;
        double m_previousVolume = 70;
        std::shared_ptr<Spectrum> m_spectrum = std::make_shared<Spectrum>();
        std::shared_ptr<gui::D3DView> m_depth = std::make_shared<gui::D3DView>();
        std::shared_ptr<gui::Popup> m_styleMenu = std::make_shared<gui::Popup>();
        std::shared_ptr<Button> m_styleButton;
        std::array<std::shared_ptr<Button>, StyleCount> m_styles;
        int m_style = 0;
        float m_spectrumTime = 0;
        bool m_depthReady = false;
        std::shared_ptr<Button> m_play, m_mute;
        std::shared_ptr<TrackBar> m_progress = std::make_shared<TrackBar>();
        std::shared_ptr<TrackBar> m_volume = std::make_shared<TrackBar>();
        std::shared_ptr<TextBlock> m_title = Label(L"选择音乐，开始聆听", 26, White, FontWeight::Bold);
        std::shared_ptr<TextBlock> m_detail = Label(L"支持 MP3、FLAC、WAV、M4A、AAC 和 WMA", 13, Muted);
        std::shared_ptr<TextBlock> m_elapsed = Label(L"00:00", 12, Muted);
        std::shared_ptr<TextBlock> m_total = Label(L"00:00", 12, Muted);
        std::shared_ptr<TextBlock> m_count = Label(L"0 首", 13, Muted);
        std::shared_ptr<Panel> m_empty = Column(14);
        std::shared_ptr<TextBlock> m_hint = Label(L"选择文件夹后，歌曲会显示在这里", 13, Muted);
        std::shared_ptr<gui::VirtualListView> m_list = std::make_shared<gui::VirtualListView>();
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
        if (m_spectrum->ActualWidth() < 450 || m_spectrum->ActualHeight() < 150 ||
            m_progress->ActualWidth() < 250 || m_play->ActualWidth() < 58) return 1;
        if (!Supported(L"测试.Mp3") || Supported(L"image.png")) return 2;

        Samples samples{};
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] = std::sin(i * 2 * std::numbers::pi_v<float> * 1000 / 48000);
        const auto bands = Analyze(samples, 48000);
        const auto peak = std::ranges::max_element(bands);
        if (*peak < .9f || peak - bands.begin() != 35 || bands.front() > .1f) return 3;
        // A sustained note must decay, a second attack must fire, and seeking clears the response.
        Bands kick{};
        kick[7] = .8f;
        UpdateSpectrum(kick, .033);
        if (m_spectrum->Pulse().bass < .9f || m_spectrum->Pulse().high != 0) return 26;
        for (int i = 2; i < 20; ++i) UpdateSpectrum(kick, .033*i);
        if (m_spectrum->Pulse().bass > .03f) return 27;
        UpdateSpectrum({}, .66);
        UpdateSpectrum(kick, .693);
        if (m_spectrum->Pulse().bass < .9f) return 28;
        m_spectrum->ClearHistory();
        Bands cymbal{};
        cymbal[55] = .75f;
        UpdateSpectrum(cymbal, .72);
        if (m_spectrum->Pulse().bass != 0 || m_spectrum->Pulse().high < .9f) return 29;
        for (int i = 0; i < StyleCount; ++i)
        {
            click(*m_styleButton);
            if (!m_styleMenu->IsOpen() || m_styles[i]->ActualHeight() < 30) return 18;
            click(*m_styles[i]);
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

        m_folder = L"Music";
        Library tracks;
        for (int i = 0; i < 2000; ++i) tracks.emplace_back(std::format(L"音乐库/测试歌曲 {:04}.mp3", i));
        SetLibrary(std::move(tracks));
        paint();
        const auto initialWidth = m_spectrum->ActualWidth();
        const float divider = m_split->SplitOffset();
        pointer(*m_split, WM_LBUTTONDOWN, divider, 122);
        pointer(*m_split, WM_MOUSEMOVE, divider - 85, 122);
        pointer(*m_split, WM_LBUTTONUP, divider - 85, 122);
        paint();
        if (m_spectrum->ActualWidth() > initialWidth - 80) return 6;
        m_window.SetSize(850, 540);
        paint();
        if (m_split->Pane2()->ActualWidth() < 299 || m_search->ActualWidth() < 150) return 7;
        const auto height = m_spectrum->ActualHeight();
        click(*m_eqButton);
        if (m_eqPanel->ActualHeight() < 80 || m_spectrum->ActualHeight() >= height ||
            m_spectrum->ActualHeight() < 75) return 8;
        click(*m_styleButton);
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, VK_ESCAPE, 0);
        if (m_styleMenu->IsOpen() || m_style != 0) return 23;
        click(*m_styleButton);
        click(*m_styles.back());
        if (m_style != StyleCount - 1 || m_depth->ActualHeight() < 75 || m_depth->RenderResult() != S_OK) return 24;
        // Exercise both source buttons without starting the system capture timer.
        const auto localHeight = m_depth->ActualHeight();
        click(*m_systemButton);
        if (!m_systemMode || !m_monitor || m_depth->ActualHeight() <= localHeight ||
            m_localControls->Visibility() != gui::Visibility::Collapsed || m_listen->ActualWidth() < 90) return 30;
        click(*m_listen);
        if (m_monitor || !m_systemMode) return 31;
        ::SendMessageW(m_window.Handle(), WM_KEYDOWN, VK_SPACE, 0);
        if (!m_monitor || m_loading) return 32;
        click(*m_localButton);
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
        return m_list->Children().empty() && !m_progress->IsEnabled() ? 0 : 5;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int show)
{
    const bool verify = std::wstring_view(commandLine) == L"--verify";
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
    music::Player player(window);
    if (verify)
    {
        int result = player.Verify();
        if (result) std::fprintf(stderr, "Music player verification failed at check %d\n", result);
        window.Destroy();
        return result;
    }
    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
