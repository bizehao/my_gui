#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Audio.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace music
{
    using Samples = std::array<float, 4096>;
    using Bands = std::array<float, 64>;
    using Equalizer = std::array<int, 4>; // Gain in dB
    inline constexpr Equalizer Frequencies{ 100, 500, 2000, 8000 };
    Bands Analyze(const Samples& samples, unsigned sampleRate);

    // A lifetime-scoped monitor of the Windows default playback endpoint.
    class SystemAudio
    {
    public:
        struct Frame
        {
            Bands bands{};
            std::wstring device;
            HRESULT status = S_FALSE;
        };
        // Called from the UI timer. The first read starts the worker.
        Frame Read();

    private:
        void Run(std::stop_token stop);
        void Capture(std::stop_token stop);
        std::mutex m_mutex;
        Samples m_samples{};
        std::wstring m_device;
        HRESULT m_status = S_FALSE;
        uint64_t m_lastPacket = 0;
        std::jthread m_worker; // Stop and join before destroying the shared data.
    };

    // One session per song. Only the UI starts a successfully opened, still-current session.
    class Audio
    {
    public:
        static winrt::Windows::Foundation::IAsyncAction Open(
            std::shared_ptr<Audio> session, std::wstring path);
        ~Audio();

        void Play(bool playing);
        void Volume(double gain);
        void SetEqualizer(const Equalizer& gains);
        void Seek(double seconds);
        double Position() const;
        double Duration() const;
        Bands Spectrum() const;
        bool Finished() const { return m_signal->finished; }
        bool Failed() const { return m_signal->failed; }

    private:
        struct Signal
        {
            std::atomic_bool finished{}, failed{};
            std::mutex mutex;
            Samples samples{};
            size_t cursor = 0;
            void Append(const winrt::Windows::Media::Audio::AudioFrameOutputNode& tap, unsigned channels);
        };

        std::shared_ptr<Signal> m_signal = std::make_shared<Signal>();
        winrt::Windows::Media::Audio::AudioGraph m_graph{ nullptr };
        winrt::Windows::Media::Audio::AudioDeviceOutputNode m_device{ nullptr };
        winrt::Windows::Media::Audio::AudioGraphConnection m_speaker{ nullptr };
        winrt::Windows::Media::Audio::AudioFileInputNode m_file{ nullptr };
        winrt::Windows::Media::Audio::EqualizerEffectDefinition m_equalizer{ nullptr };
        unsigned m_rate = 0;
    };
}
