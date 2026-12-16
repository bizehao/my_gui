#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Audio.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace music
{
    using Samples = std::array<float, 4096>;
    using Bands = std::array<float, 64>;
    Bands Analyze(const Samples& samples, unsigned sampleRate);

    // One session per song. Only the UI starts a successfully opened, still-current session.
    class Audio
    {
    public:
        static winrt::Windows::Foundation::IAsyncAction Open(
            std::shared_ptr<Audio> session, std::wstring path);
        ~Audio();

        void Play(bool playing);
        void Volume(double gain);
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
        unsigned m_rate = 0;
    };
}
