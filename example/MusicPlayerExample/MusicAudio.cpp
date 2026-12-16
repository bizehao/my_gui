#include <windows.h>
#include "MusicAudio.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Effects.h>
#include <winrt/Windows.Media.MediaProperties.h>
#include <winrt/Windows.Media.Render.h>
#include <winrt/Windows.Storage.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace music
{
    using namespace winrt::Windows;
    using namespace Media::Audio;

    Foundation::IAsyncAction Audio::Open(std::shared_ptr<Audio> session, std::wstring path)
    {
        co_await winrt::resume_background();
        auto storage = co_await Storage::StorageFile::GetFileFromPathAsync(path);
        auto result = co_await AudioGraph::CreateAsync(AudioGraphSettings(Media::Render::AudioRenderCategory::Media));
        if (result.Status() != AudioGraphCreationStatus::Success)
            throw winrt::hresult_error(E_FAIL, L"无法初始化音频，请检查输出设备");

        auto graph = session->m_graph = result.Graph();
        auto output = co_await graph.CreateDeviceOutputNodeAsync();
        if (output.Status() != AudioDeviceNodeCreationStatus::Success)
            throw winrt::hresult_error(E_FAIL, L"无法打开音频输出设备");
        session->m_device = output.DeviceOutputNode();

        auto input = co_await graph.CreateFileInputNodeAsync(storage);
        if (input.Status() != AudioFileNodeCreationStatus::Success)
            throw winrt::hresult_error(E_FAIL, L"无法解码，请检查文件或选择其他歌曲");
        auto file = session->m_file = input.FileInputNode();
        auto eq = session->m_equalizer = EqualizerEffectDefinition(graph);
        for (unsigned i = 0; i < Frequencies.size(); ++i)
        {
            auto band = eq.Bands().GetAt(i);
            band.FrequencyCenter(Frequencies[i]);
            band.Bandwidth(1.0);
            band.Gain(1.0);
        }
        file.EffectDefinitions().Append(eq.as<Media::Effects::IAudioEffectDefinition>());
        auto tap = graph.CreateFrameOutputNode();
        auto format = tap.EncodingProperties();
        session->m_rate = format.SampleRate();
        file.AddOutgoingConnection(session->m_device, 0);
        session->m_speaker = file.OutgoingConnections().GetAt(0);
        file.AddOutgoingConnection(tap);

        // Callbacks share only this track's data, never the player or window.
        auto signal = session->m_signal;
        file.FileCompleted([signal](auto&&, auto&&) { signal->finished = true; });
        graph.UnrecoverableErrorOccurred([signal](auto&&, auto&&) { signal->failed = true; });
        graph.QuantumStarted([signal, tap, channels = format.ChannelCount()](auto&&, auto&&)
        {
            try { signal->Append(tap, channels); }
            catch (const winrt::hresult_error&) { signal->failed = true; }
        });
    }

    Audio::~Audio()
    {
        if (m_graph)
        {
            try { m_graph.Close(); }
            catch (const winrt::hresult_error&) {}
        }
    }

    void Audio::Play(bool playing)
    {
        if (playing) m_graph.Start();
        else m_graph.Stop();
    }

    void Audio::Volume(double gain)
    {
        m_speaker.Gain(gain);
    }

    void Audio::SetEqualizer(const Equalizer& gains)
    {
        auto bands = m_equalizer.Bands();
        for (unsigned i = 0; i < gains.size(); ++i)
            bands.GetAt(i).Gain(std::pow(10., gains[i] / 20.));
    }

    void Audio::Seek(double seconds)
    {
        m_file.Seek(Foundation::TimeSpan{ static_cast<int64_t>(seconds * 10'000'000) });
        m_signal->finished = false;
        std::lock_guard lock(m_signal->mutex);
        m_signal->samples.fill(0);
    }

    double Audio::Position() const { return m_file.Position().count() / 1e7; }
    double Audio::Duration() const { return m_file.Duration().count() / 1e7; }

    void Audio::Signal::Append(const AudioFrameOutputNode& tap, unsigned channels)
    {
        auto frame = tap.GetFrame();
        auto buffer = frame.LockBuffer(Media::AudioBufferAccessMode::Read);
        auto reference = buffer.CreateReference();
        const auto data = reinterpret_cast<const float*>(reference.data());
        const auto count = buffer.Length() / sizeof(float);

        // AudioGraph supplies interleaved float PCM. Never wait for the UI in an audio callback.
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock || !channels) return;
        for (size_t i = 0; i + channels <= count; i += channels)
        {
            float sum = 0;
            for (unsigned c = 0; c < channels; ++c) sum += data[i + c];
            samples[cursor] = sum / channels;
            cursor = (cursor + 1) % samples.size();
        }
    }

    Bands Audio::Spectrum() const
    {
        Samples copy;
        {
            std::lock_guard lock(m_signal->mutex);
            const auto& samples = m_signal->samples;
            std::rotate_copy(samples.begin(), samples.begin() + m_signal->cursor, samples.end(), copy.begin());
        }
        return Analyze(copy, m_rate);
    }

    Bands Analyze(const Samples& samples, unsigned sampleRate)
    {
        // Hann window followed by an in-place radix-2 FFT.
        constexpr float tau = 2 * std::numbers::pi_v<float>;
        constexpr size_t n = std::tuple_size_v<Samples>;
        std::array<std::complex<float>, n> bins;
        for (size_t i = 0, j = 0; i < n; ++i)
        {
            bins[j] = samples[i] * (0.5f - 0.5f * std::cos(tau * i / (n - 1)));
            size_t bit = n / 2;
            while (bit && (j & bit)) { j ^= bit; bit >>= 1; }
            j ^= bit;
        }
        for (size_t len = 2; len <= n; len *= 2)
        {
            const auto step = std::polar(1.f, -tau / len);
            for (size_t start = 0; start < n; start += len)
            {
                std::complex<float> factor = 1;
                for (size_t j = start; j < start + len / 2; ++j)
                {
                    const auto odd = factor * bins[j + len / 2];
                    bins[j + len / 2] = bins[j] - odd;
                    bins[j] += odd;
                    factor *= step;
                }
            }
        }

        // Logarithmic frequency bands, compressed to a 72 dB display range.
        Bands bands{};
        size_t first = 2;
        for (size_t i = 0; i < bands.size(); ++i)
        {
            const float hz = 30.f * std::pow(600.f, (i + 1.f) / bands.size());
            const size_t last = std::min(n / 2, static_cast<size_t>(std::ceil(hz * n / sampleRate)));
            float peak = 0;
            for (auto k = first; k < std::max(first + 1, last); ++k)
                peak = std::max(peak, std::abs(bins[k]));
            bands[i] = std::clamp(1.f + 20.f * std::log10(1e-6f + peak * 4 / n) / 72.f, 0.f, 1.f);
            first = last;
        }
        return bands;
    }
}
