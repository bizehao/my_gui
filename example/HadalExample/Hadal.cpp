#include "HadalVisuals.h"

#include <gui/Controls/Button.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/VirtualListView.h>
#include <gui/Core/App.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>

#include <dwmapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <memory>
#include <string_view>

namespace hadal
{
    namespace
    {
        using gui::Button;
        using gui::Control;
        using gui::DimensionValue;
        using gui::FlexAlign;
        using gui::FlexDirection;
        using gui::FontWeight;
        using gui::Panel;
        using gui::TextBlock;

        constexpr int HistorySize = 240;
        constexpr UINT_PTR AnimationTimer = 41;
        constexpr auto SoftPanel = Ink(0x15242E);
        constexpr auto Secondary = Ink(0xBACBD0);

        gui::LengthThickness Insets(float horizontal, float vertical)
        {
            const auto x = gui::LengthValue::Point(horizontal);
            const auto y = gui::LengthValue::Point(vertical);
            return { x, y, x, y };
        }

        void Fill(Control& control, gui::Color background, float radius = 0.0f,
            gui::Color border = Ink(0, 0))
        {
            control.Background(gui::PseudoClass::None, background);
            control.BorderColor(gui::PseudoClass::None, border);
            control.CornerRadius(radius);
            control.BorderThickness(border.A > 0 ? 1.0f : 0.0f);
        }

        std::shared_ptr<Panel> Row(float gap = 0.0f)
        {
            auto row = std::make_shared<Panel>();
            row->FlexDirection(FlexDirection::Row);
            row->AlignItems(FlexAlign::Center);
            row->ColumnGap(gap);
            return row;
        }

        std::shared_ptr<Panel> Column(float gap = 0.0f)
        {
            auto column = std::make_shared<Panel>();
            column->RowGap(gap);
            return column;
        }

        std::shared_ptr<TextBlock> Label(const std::wstring& text, float size = 13.0f,
            gui::Color color = TextColor, FontWeight weight = FontWeight::Normal, bool mono = false)
        {
            auto label = std::make_shared<TextBlock>();
            label->FontFamily(mono ? L"JetBrains Mono" : L"Instrument Sans");
            label->FontSize(size);
            label->FontWeight(weight);
            label->Foreground(color);
            label->Text(text);
            label->IsHitTestVisible(false);
            return label;
        }

        void Spacer(Panel& panel)
        {
            auto gap = std::make_shared<Panel>();
            gap->FlexGrow(1.0f);
            gap->IsHitTestVisible(false);
            panel.AddChild(gap);
        }

        std::shared_ptr<Control> Dot(gui::Color color, float radius = 3.0f)
        {
            auto dot = std::make_shared<Panel>();
            dot->Height(DimensionValue::Point(2.0f * radius));
            dot->Width(DimensionValue::Point(2.0f * radius));
            Fill(*dot, color, radius);
            dot->IsHitTestVisible(false);
            return dot;
        }

        void ButtonStyle(Button& button, bool active)
        {
            button.Background(gui::PseudoClass::None, active ? Ink(0x83E9D1) : SoftPanel);
            button.BorderColor(gui::PseudoClass::None, active ? Cyan : LineColor);
            button.Background(gui::PseudoClass::PointerOver, active ? Ink(0xB1FBE9) : Ink(0x203541));
            button.BorderColor(gui::PseudoClass::PointerOver, active ? Cyan : Ink(0x49736F));
            button.Background(gui::PseudoClass::Pressed, active ? Ink(0x60C9B0) : Ink(0x2D4B56));
            button.Foreground(active ? Ink(0x092420) : TextColor);
        }

        std::shared_ptr<Button> Action(const std::wstring& title, float width, float height, bool active = false)
        {
            auto button = std::make_shared<Button>();
            button->FontFamily(L"Instrument Sans");
            button->FontSize(13.0f);
            button->FontWeight(FontWeight::SemiBold);
            button->Text(title);
            button->Padding(Insets(4, 0));
            button->CornerRadius(8.0f);
            button->Width(DimensionValue::Point(width));
            button->Height(DimensionValue::Point(height));
            ButtonStyle(*button, active);
            return button;
        }

        std::shared_ptr<Panel> Card(float gap = 0.0f)
        {
            auto card = Column(gap);
            Fill(*card, PanelColor, 14.0f, LineColor);
            card->ClipToBounds(true);
            return card;
        }

        std::shared_ptr<Panel> Metric(const wchar_t* label, const wchar_t* value, const wchar_t* unit,
            gui::Color accent, int series)
        {
            auto card = Row(8.0f);
            card->FlexGrow(1.0f);
            card->FlexBasis(DimensionValue::Point(0.0f));
            card->Height(DimensionValue::Point(86.0f));
            card->Padding(Insets(17.0f, 10.0f));
            Fill(*card, PanelColor, 12.0f, LineColor);

            auto description = Column(4.0f);
            auto heading = Row(7.0f);
            heading->AddChild(Dot(accent, 2.5f));
            heading->AddChild(Label(label, 10.5f, Secondary, FontWeight::Medium, true));
            description->AddChild(heading);

            auto reading = Row(7.0f);
            reading->AlignItems(FlexAlign::Baseline);
            reading->AddChild(Label(value, 29.0f, TextColor, FontWeight::SemiBold));
            reading->AddChild(Label(unit, 12.0f, Muted));
            description->AddChild(reading);
            card->AddChild(description);
            Spacer(*card);

            auto trace = std::make_shared<Sparkline>(accent, series);
            trace->Width(DimensionValue::Point(86.0f));
            trace->Height(DimensionValue::Point(44.0f));
            trace->IsHitTestVisible(false);
            card->AddChild(trace);
            return card;
        }

        void BindEchoRow(Control& node, int index, bool)
        {
            // Row identity is kept by the list. The three labels are stable children of the row.
            auto& row = static_cast<Panel&>(node);
            auto& indicator = *row.GetChild(0);
            auto& description = static_cast<Panel&>(*row.GetChild(1));
            auto& name = static_cast<TextBlock&>(*description.GetChild(0));
            auto& details = static_cast<TextBlock&>(*description.GetChild(1));
            auto& strength = static_cast<TextBlock&>(*row.GetChild(3));
            const auto& echo = Contact(index);
            Fill(row, index % 2 == 0 ? Ink(0x14242C) : Ink(0x111D25), 7.0f);
            Fill(indicator, echo.color, 3.0f);
            name.Text(echo.name);
            details.Text(std::format(L"{}  ·  {:03}°", Code(index), echo.bearing));
            strength.Foreground(echo.color);
            strength.Text(std::format(L"{:02}%", echo.intensity));
        }

        std::shared_ptr<Control> CreateEchoRow(int index, bool selected)
        {
            auto row = Row(10.0f);
            row->Padding(Insets(12.0f, 0.0f));
            row->AddChild(Dot(Cyan));
            auto description = Column(3.0f);
            description->AddChild(Label(L"", 13.0f, TextColor, FontWeight::SemiBold));
            description->AddChild(Label(L"", 10.5f, Muted, FontWeight::Normal, true));
            row->AddChild(description);
            Spacer(*row);
            row->AddChild(Label(L"", 11.5f, Cyan, FontWeight::Normal, true));
            BindEchoRow(*row, index, selected);
            return row;
        }

        class Observatory
        {
        public:
            explicit Observatory(gui::Window& window) : m_window(window)
            {
                Build(*window.RootPanel());
            }

            void Start()
            {
                m_clock = Clock::now();
                m_window.Timer([this](UINT id)
                {
                    if (id == AnimationTimer)
                    {
                        const auto now = Clock::now();
                        const float dt = std::chrono::duration<float>(now - m_clock).count();
                        m_clock = now;
                        if (!::IsIconic(m_window.Handle()))
                        {
                            Advance(std::clamp(dt, 0.0f, 0.1f));
                        }
                    }
                });
                ::SetTimer(m_window.Handle(), AnimationTimer, 32, nullptr);
                m_window.KeyDown([this](UINT key)
                {
                    switch (key)
                    {
                    case VK_SPACE: SetPlaying(!m_playing); break;
                    case 'P': Ping(); break;
                    case '1': SetRange(1); break;
                    case '2': SetRange(2); break;
                    case '4': SetRange(4); break;
                    case VK_F2: SetInset(!m_inset); break;
                    default: break;
                    }
                });
            }

            int Verify()
            {
                const auto flush = [this]
                {
                    ::SendMessageW(m_window.Handle(), WM_PAINT, 0, 0);
                    ::SendMessageW(m_window.Handle(), WM_PAINT, 0, 0);
                };
                const auto close = [](double a, double b) { return std::abs(a - b) <= 0.01; };
                int failures = 0;
                const auto check = [&failures](bool ok, const char* label)
                {
                    if (!ok)
                    {
                        std::fprintf(stderr, "%s\n", label);
                        ++failures;
                    }
                };

                flush();
                const int atlasDraws = m_atlas->DrawCount();
                const int sweepDraws = m_sweep->DrawCount();
                const int waveDraws = m_wave->DrawCount();
                check(atlasDraws > 0 && sweepDraws > 0 && waveDraws > 0, "All surfaces draw their first frame");
                const auto layersAligned = [&] {
                    return close(m_atlas->ActualOffset().X, m_sweep->ActualOffset().X) &&
                        close(m_atlas->ActualOffset().Y, m_sweep->ActualOffset().Y) &&
                        close(m_atlas->ActualWidth(), m_sweep->ActualWidth()) &&
                        close(m_atlas->ActualHeight(), m_sweep->ActualHeight());
                };
                check(layersAligned(), "The sweep covers the atlas");
                // ActualOffset 相对父控件边框盒，ContentSize 是内容区尺寸，
                // 两者混用会漏掉父级 border/padding，因此改用父控件边框盒高度比较。
                check(m_wave->ActualOffset().Y + m_wave->ActualHeight() <= m_wave->Parent()->ActualHeight() + 0.01,
                    "The waveform and its time axis fit below the chart header");

                for (int i = 0; i < 4; ++i)
                {
                    Advance(0.085f);
                    flush();
                }
                check(m_atlas->DrawCount() == atlasDraws && m_sweep->DrawCount() > sweepDraws &&
                    m_wave->DrawCount() > waveDraws, "Live animation redraws the sweep and trace while reusing the atlas");

                SetPlaying(false);
                const int pausedDraws = m_sweep->DrawCount();
                Advance(0.10f);
                flush();
                check(m_sweep->DrawCount() == pausedDraws, "Pause leaves the sweep surface unchanged");

                const auto outerWidth = m_wave->ActualWidth();
                const auto innerWidth = m_wave->ContentSize().Width;
                const int sizeChanges = m_wave->SizeChanges();
                const int beforeInset = m_wave->DrawCount();
                SetInset(true);
                flush();
                check(close(m_wave->ActualWidth(), outerWidth) && close(m_wave->ContentSize().Width, innerWidth - 20.0) &&
                    m_wave->SizeChanges() == sizeChanges + 1 && m_wave->DrawCount() > beforeInset,
                    "Changing wave padding redraws a resized content box inside the same outer box");

                SetRange(4);
                Select(1);
                flush();
                check(m_atlas->DrawCount() == atlasDraws + 1 && m_log->SelectedIndex() == 1 &&
                    m_echoCode->Text() == L"C-12", "Range and contact selection update the atlas and inspector");

                bool recycled = false;
                if (!m_log->Children().empty())
                {
                    const auto first = m_log->Children().front();
                    m_log->ScrollToIndex(90);
                    flush();
                    recycled = !m_log->Children().empty() && m_log->Children().front() != first &&
                        m_log->Children().size() < 24 &&
                        !m_log->GetVisual().as<winrt::Windows::UI::Composition::SpriteVisual>().Brush();
                }
                check(recycled, "Scrolling replaces the mounted row window and uses the Composition scrollbar");

                const auto wide = m_atlas->ActualWidth();
                m_window.SetSize(1080, 730);
                flush();
                check(m_atlas->ActualWidth() < wide && m_atlas->ActualWidth() > 450.0 && layersAligned(),
                    "Resizing runs Yoga and preserves a usable sonar viewport");

                Ping();
                Advance(0.085f);
                flush();
                check(m_playing && m_pingAge < 0.15f && m_pingCount == 1, "A manual ping resumes and advances the simulation");
                return failures > 0 ? 1 : 0;
            }

        private:
            using Clock = std::chrono::steady_clock;

            void Build(Panel& root)
            {
                Fill(root, Background);

                auto nav = Row(12.0f);
                nav->Height(DimensionValue::Point(60.0f));
                nav->Padding(Insets(26.0f, 0.0f));
                Fill(*nav, Ink(0x0D171F));
                auto mark = std::make_shared<Mark>();
                mark->Width(DimensionValue::Point(37.0f));
                mark->Height(DimensionValue::Point(37.0f));
                Fill(*mark, Ink(0x132B2C), 9.0f, Ink(0x2C544E));
                mark->IsHitTestVisible(false);
                nav->AddChild(mark);
                nav->AddChild(Label(L"HADAL", 22.0f, TextColor, FontWeight::Bold));
                nav->AddChild(Label(L"OCEAN OBSERVATORY", 10.0f, Muted, FontWeight::Normal, true));
                Spacer(*nav);
                m_statusDot = Dot(Cyan, 3.5f);
                nav->AddChild(m_statusDot);
                m_status = Label(L"SIMULATION LIVE", 10.5f, Cyan, FontWeight::Normal, true);
                m_status->Width(DimensionValue::Point(118.0f));
                nav->AddChild(m_status);
                m_timeLabel = Label(L"14:32:08 UTC", 11.0f, Secondary, FontWeight::Normal, true);
                m_timeLabel->Width(DimensionValue::Point(87.0f));
                nav->AddChild(m_timeLabel);
                root.AddChild(nav);

                auto divider = Column();
                divider->Height(DimensionValue::Point(1.0f));
                Fill(*divider, LineColor);
                root.AddChild(divider);

                auto body = Column(14.0f);
                body->FlexGrow(1.0f);
                body->FlexBasis(DimensionValue::Point(0.0f));
                body->Padding(Insets(26.0f, 16.0f));
                root.AddChild(body);

                auto masthead = Row(10.0f);
                auto heading = Column(4.0f);
                heading->AddChild(Label(L"MARIANA TRENCH   /   STATION 07", 11.5f, Cyan, FontWeight::Normal, true));
                heading->AddChild(Label(L"Deep ocean watch", 42.0f, TextColor, FontWeight::SemiBold));
                heading->AddChild(Label(L"Multibeam sonar and hydrophone telemetry from the Pacific array.", 14.0f, Muted));
                masthead->AddChild(heading);
                Spacer(*masthead);
                m_pause = Action(L"Pause", 104.0f, 36.0f);
                m_pause->Click([this] { SetPlaying(!m_playing); });
                auto ping = Action(L"Send ping", 110.0f, 36.0f, true);
                ping->Click([this] { Ping(); });
                masthead->AddChild(m_pause);
                masthead->AddChild(ping);
                body->AddChild(masthead);

                auto metrics = Row(13.0f);
                metrics->AddChild(Metric(L"SEAFLOOR DEPTH", L"10,842", L"m", Cyan, 1));
                metrics->AddChild(Metric(L"WATER TEMPERATURE", L"1.84", L"°C", Blue, 3));
                metrics->AddChild(Metric(L"HYDROSTATIC PRESSURE", L"108.6", L"MPa", Amber, 6));
                body->AddChild(metrics);

                auto instruments = Row(14.0f);
                instruments->FlexGrow(1.0f);
                instruments->FlexBasis(DimensionValue::Point(0.0f));
                instruments->AlignItems(FlexAlign::Stretch);
                instruments->AddChild(BuildSignalColumn());
                instruments->AddChild(BuildContactColumn());
                body->AddChild(instruments);

                auto footer = Row(8.0f);
                footer->AddChild(Label(L"SIMULATED DATA", 10.0f, Muted, FontWeight::Normal, true));
                m_pings = Label(L"·  0 MANUAL PINGS", 10.0f, Muted, FontWeight::Normal, true);
                footer->AddChild(m_pings);
                Spacer(*footer);
                footer->AddChild(Label(L"SPACE  Pause     P  Ping     1/2/4  Range", 10.5f, Muted, FontWeight::Normal, true));
                m_paddingButton = Action(L"Inset plot  F2", 104.0f, 27.0f);
                m_paddingButton->FontSize(11.5f);
                m_paddingButton->Click([this] { SetInset(!m_inset); });
                footer->AddChild(m_paddingButton);
                body->AddChild(footer);

                m_log->SelectedIndex(0);
                SetRange(2);
            }

            std::shared_ptr<Panel> BuildSignalColumn()
            {
                auto signals = Column(12.0f);
                signals->FlexGrow(1.0f);
                signals->FlexBasis(DimensionValue::Point(0.0f));

                auto field = Card();
                field->FlexGrow(1.0f);
                field->FlexBasis(DimensionValue::Point(0.0f));
                auto fieldHeader = Row(6.0f);
                fieldHeader->Height(DimensionValue::Point(49.0f));
                fieldHeader->Padding(Insets(15.0f, 0.0f));
                fieldHeader->AddChild(Label(L"Multibeam sonar", 17.0f, TextColor, FontWeight::SemiBold));
                Spacer(*fieldHeader);
                fieldHeader->AddChild(Label(L"RANGE", 10.0f, Muted, FontWeight::Normal, true));
                const std::array ranges{ 1, 2, 4 };
                for (size_t i = 0; i < ranges.size(); ++i)
                {
                    const int km = ranges[i];
                    m_ranges[i] = Action(std::format(L"{} km", km), 55.0f, 27.0f, km == m_range);
                    m_ranges[i]->FontSize(11.0f);
                    m_ranges[i]->Click([this, km] { SetRange(km); });
                    fieldHeader->AddChild(m_ranges[i]);
                }
                field->AddChild(fieldHeader);

                auto display = Column();
                display->FlexGrow(1.0f);
                display->FlexBasis(DimensionValue::Point(0.0f));
                display->ClipToBounds(true);
                m_atlas = std::make_shared<Atlas>();
                m_atlas->FlexGrow(1.0f);
                m_atlas->FlexBasis(DimensionValue::Point(0.0f));
                m_atlas->IsHitTestVisible(false);
                m_sweep = std::make_shared<Sweep>([this](int index) { Select(index); });
                m_sweep->Position(gui::PositionType::Absolute);
                m_sweep->Inset(gui::DimensionThickness::All(DimensionValue::Point(0.0f)));
                display->AddChild(m_atlas);
                display->AddChild(m_sweep);
                field->AddChild(display);
                signals->AddChild(field);

                auto record = Card();
                record->Height(DimensionValue::Point(142.0f));
                auto recordHeader = Row(8.0f);
                recordHeader->Height(DimensionValue::Point(39.0f));
                recordHeader->Padding(Insets(15.0f, 0.0f));
                recordHeader->AddChild(Label(L"Hydrophone", 16.0f, TextColor, FontWeight::SemiBold));
                Spacer(*recordHeader);
                recordHeader->AddChild(Dot(Cyan, 2.5f));
                recordHeader->AddChild(Label(L"CHANNEL 01   /   NORMALIZED AMPLITUDE", 10.0f, Muted, FontWeight::Normal, true));
                record->AddChild(recordHeader);
                m_wave = std::make_shared<Waveform>();
                m_wave->FlexGrow(1.0f);
                m_wave->FlexBasis(DimensionValue::Point(0.0f));
                record->AddChild(m_wave);
                signals->AddChild(record);
                return signals;
            }

            std::shared_ptr<Panel> BuildContactColumn()
            {
                auto contacts = Column(12.0f);
                contacts->Width(DimensionValue::Point(312.0f));

                auto history = Card();
                history->FlexGrow(1.0f);
                history->FlexBasis(DimensionValue::Point(0.0f));
                auto historyHeader = Row(8.0f);
                historyHeader->Height(DimensionValue::Point(49.0f));
                historyHeader->Padding(Insets(15.0f, 0.0f));
                historyHeader->AddChild(Label(L"Contact log", 17.0f, TextColor, FontWeight::SemiBold));
                Spacer(*historyHeader);
                historyHeader->AddChild(Label(L"240 RETURNS", 10.0f, Muted, FontWeight::Normal, true));
                history->AddChild(historyHeader);
                m_log = std::make_shared<gui::VirtualListView>();
                m_log->FlexGrow(1.0f);
                m_log->FlexBasis(DimensionValue::Point(0.0f));
                m_log->RowHeight(48.0f);
                m_log->Padding(Insets(9.0f, 0.0f));
                m_log->ItemCount([] { return HistorySize; });
                m_log->RenderItem(CreateEchoRow, BindEchoRow);
                m_log->SelectionChanged([this](int index) { ShowEcho(index); });
                history->AddChild(m_log);
                contacts->AddChild(history);

                auto detail = Card(8.0f);
                detail->Height(DimensionValue::Point(142.0f));
                detail->Padding(Insets(14.0f, 11.0f));
                auto detailHeader = Row(8.0f);
                detailHeader->AddChild(Label(L"Selected return", 15.0f, TextColor, FontWeight::SemiBold));
                Spacer(*detailHeader);
                m_echoCode = Label(L"", 11.0f, Cyan, FontWeight::Normal, true);
                detailHeader->AddChild(m_echoCode);
                detail->AddChild(detailHeader);
                m_echoName = Label(L"", 12.0f, Muted);
                detail->AddChild(m_echoName);
                auto echoStats = Row(12.0f);
                const wchar_t* labels[] = { L"BEARING", L"DISTANCE", L"STRENGTH" };
                for (size_t i = 0; i < m_echoStats.size(); ++i)
                {
                    auto stat = Column(4.0f);
                    stat->FlexGrow(1.0f);
                    stat->FlexBasis(DimensionValue::Point(0.0f));
                    stat->AddChild(Label(labels[i], 9.5f, Muted, FontWeight::Normal, true));
                    m_echoStats[i] = Label(L"", 19.0f, TextColor, FontWeight::SemiBold);
                    stat->AddChild(m_echoStats[i]);
                    echoStats->AddChild(stat);
                }
                detail->AddChild(echoStats);
                contacts->AddChild(detail);
                return contacts;
            }

            void Advance(float elapsed)
            {
                if (!m_playing)
                {
                    return;
                }
                m_elapsed += elapsed;
                m_pingAge += elapsed;
                UpdateSweep();
                m_waveElapsed += elapsed;
                if (m_waveElapsed >= 0.072f)
                {
                    m_waveElapsed = 0.0f;
                    m_wave->Update(m_elapsed + 1.8f, m_pingAge);
                }
                const int whole = static_cast<int>(m_elapsed);
                if (whole != m_second)
                {
                    m_second = whole;
                    const int seconds = (14 * 3600 + 32 * 60 + 8 + whole) % 86400;
                    m_timeLabel->Text(std::format(L"{:02}:{:02}:{:02} UTC",
                        seconds / 3600, seconds / 60 % 60, seconds % 60));
                }
            }

            void SetPlaying(bool playing)
            {
                m_playing = playing;
                const auto color = playing ? Cyan : Amber;
                Fill(*m_statusDot, color, 3.5f);
                m_status->Foreground(color);
                m_status->Text(playing ? L"SIMULATION LIVE" : L"SIMULATION HOLD");
                m_pause->Text(playing ? L"Pause" : L"Resume");
            }

            void Ping()
            {
                SetPlaying(true);
                m_pingAge = 0.0f;
                ++m_pingCount;
                m_pings->Text(std::format(L"·  {} MANUAL {}", m_pingCount, m_pingCount == 1 ? L"PING" : L"PINGS"));
                UpdateSweep();
                m_wave->Update(m_elapsed + 1.8f, m_pingAge);
            }

            void SetRange(int range)
            {
                m_range = range;
                m_atlas->Range(range);
                const std::array ranges{ 1, 2, 4 };
                for (size_t i = 0; i < ranges.size(); ++i)
                {
                    ButtonStyle(*m_ranges[i], ranges[i] == range);
                }
                UpdateSweep();
            }

            void Select(int index)
            {
                m_log->SelectedIndex(index);
                m_log->ScrollToIndex(index);
            }

            void ShowEcho(int index)
            {
                if (index < 0)
                {
                    return;
                }
                m_selected = index;
                const auto& echo = Contact(index);
                m_echoCode->Foreground(echo.color);
                m_echoCode->Text(Code(index));
                m_echoName->Text(echo.name);
                m_echoStats[0]->Text(std::format(L"{:03}°", echo.bearing));
                m_echoStats[1]->Text(std::format(L"{:.2f} km", echo.meters / 1000.0f));
                m_echoStats[2]->Text(std::format(L"{}%", echo.intensity));
                UpdateSweep();
            }

            void UpdateSweep()
            {
                m_sweep->Update(m_elapsed + 1.8f, m_pingAge, m_selected, m_range);
            }

            void SetInset(bool enabled)
            {
                m_inset = enabled;
                m_wave->Padding(Insets(enabled ? 10.0f : 0.0f, enabled ? 4.0f : 0.0f));
                ButtonStyle(*m_paddingButton, enabled);
            }

            gui::Window& m_window;
            std::shared_ptr<Atlas> m_atlas;
            std::shared_ptr<Sweep> m_sweep;
            std::shared_ptr<Waveform> m_wave;
            std::shared_ptr<gui::VirtualListView> m_log;
            std::shared_ptr<Control> m_statusDot;
            std::shared_ptr<Button> m_pause;
            std::shared_ptr<Button> m_paddingButton;
            std::shared_ptr<TextBlock> m_status;
            std::shared_ptr<TextBlock> m_timeLabel;
            std::shared_ptr<TextBlock> m_pings;
            std::shared_ptr<TextBlock> m_echoCode;
            std::shared_ptr<TextBlock> m_echoName;
            std::array<std::shared_ptr<Button>, 3> m_ranges;
            std::array<std::shared_ptr<TextBlock>, 3> m_echoStats;
            Clock::time_point m_clock{};
            float m_elapsed = 0.0f;
            float m_waveElapsed = 0.0f;
            float m_pingAge = 3.0f;
            int m_second = 0;
            int m_range = 2;
            int m_selected = 0;
            int m_pingCount = 0;
            bool m_playing = true;
            bool m_inset = false;
        };
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int show)
{
    const bool verify = std::wstring_view(commandLine) == L"--verify";
    gui::App::Init();
    gui::App::Get().AddFonts({ L"HADAL_REGULAR", L"HADAL_BOLD", L"HADAL_MONO" });
    gui::Window window(L"Hadal  |  Ocean Observatory");
    if (!window.IsValid())
    {
        return 1;
    }

    const BOOL dark = TRUE;
    const COLORREF title = RGB(13, 23, 31);
    const COLORREF border = RGB(35, 55, 66);
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_CAPTION_COLOR, &title, sizeof(title));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_BORDER_COLOR, &border, sizeof(border));

    window.SetMinSize(980, 665);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    float width = 1280.0f;
    float height = 826.0f;
    if (!verify && ::GetMonitorInfoW(::MonitorFromWindow(window.Handle(), MONITOR_DEFAULTTONEAREST), &monitor))
    {
        const float scale = static_cast<float>(window.GetScale());
        width = std::min(width, (monitor.rcWork.right - monitor.rcWork.left) / scale - 26.0f);
        height = std::min(height, (monitor.rcWork.bottom - monitor.rcWork.top) / scale - 66.0f);
    }
    window.SetSize(width, height);

    hadal::Observatory demo(window);
    if (verify)
    {
        const int result = demo.Verify();
        window.Destroy();
        return result;
    }

    window.SetCenter();
    demo.Start();
    window.Show(show);
    return gui::App::Get().Run();
}
