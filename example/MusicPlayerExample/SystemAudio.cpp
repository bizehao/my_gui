#include <windows.h>
#include "MusicAudio.h"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>

#include <algorithm>
#include <chrono>

namespace music
{
    namespace
    {
        constexpr unsigned Rate = 48000;
        using namespace std::chrono_literals;

        winrt::com_ptr<IMMDevice> DefaultOutput(IMMDeviceEnumerator* devices)
        {
            winrt::com_ptr<IMMDevice> output;
            winrt::check_hresult(devices->GetDefaultAudioEndpoint(eRender, eConsole, output.put()));
            return output;
        }

        std::wstring DeviceId(IMMDevice* device)
        {
            LPWSTR raw = nullptr;
            winrt::check_hresult(device->GetId(&raw));
            std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> id(raw, CoTaskMemFree);
            return id.get();
        }

        std::wstring DeviceName(IMMDevice* device)
        {
            winrt::com_ptr<IPropertyStore> properties;
            PROPVARIANT value{};
            std::wstring name = L"默认输出设备";
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, properties.put())) &&
                SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) &&
                value.vt == VT_LPWSTR && value.pwszVal)
                name = value.pwszVal;
            PropVariantClear(&value);
            return name;
        }
    }

    void SystemAudio::Run(std::stop_token stop)
    {
        const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(init))
        {
            std::lock_guard lock(m_mutex);
            m_status = init;
            return;
        }
        while (!stop.stop_requested())
        {
            try { Capture(stop); }
            catch (const winrt::hresult_error& error)
            {
                {
                    std::lock_guard lock(m_mutex);
                    m_status = error.code();
                    m_device.clear();
                    m_samples = {};
                    m_lastPacket = 0;
                }
                // Unplugged headphones, missing endpoint or audio service restart.
                for (int i = 0; i < 40 && !stop.stop_requested(); ++i)
                    std::this_thread::sleep_for(25ms);
            }
        }
        CoUninitialize();
    }

    void SystemAudio::Capture(std::stop_token stop)
    {
        auto devices = winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator));
        auto output = DefaultOutput(devices.get());
        const auto id = DeviceId(output.get());
        const auto name = DeviceName(output.get());
        winrt::com_ptr<IAudioClient> client;
        winrt::check_hresult(output->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client.put_void()));

        // Let the shared audio engine convert the endpoint mix to stereo float PCM.
        WAVEFORMATEX format{ WAVE_FORMAT_IEEE_FLOAT, 2, Rate, Rate * 8, 8, 32, 0 };
        constexpr DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        winrt::check_hresult(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 1'000'000, 0, &format, nullptr));
        winrt::com_ptr<IAudioCaptureClient> capture;
        winrt::check_hresult(client->GetService(__uuidof(IAudioCaptureClient), capture.put_void()));
        winrt::check_hresult(client->Start());
        {
            std::lock_guard lock(m_mutex);
            m_status = S_OK;
            m_device = name;
            m_samples = {};
            m_lastPacket = 0;
        }

        Samples ring{};
        size_t cursor = 0;
        auto nextCheck = GetTickCount64() + 1000;
        auto lastPacket = GetTickCount64();
        while (!stop.stop_requested())
        {
            if (GetTickCount64() >= nextCheck)
            {
                if (DeviceId(DefaultOutput(devices.get()).get()) != id) break;
                nextCheck = GetTickCount64() + 1000;
            }
            bool updated = false;
            while (!stop.stop_requested())
            {
                UINT32 frames = 0;
                winrt::check_hresult(capture->GetNextPacketSize(&frames));
                if (!frames) break;
                BYTE* bytes = nullptr;
                DWORD packetFlags = 0;
                const auto result = capture->GetBuffer(&bytes, &frames, &packetFlags, nullptr, nullptr);
                if (result == AUDCLNT_S_BUFFER_EMPTY) break;
                winrt::check_hresult(result);
                const auto now = GetTickCount64();
                if ((packetFlags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) || now - lastPacket > 100)
                    ring = {};
                const auto data = reinterpret_cast<const float*>(bytes);
                for (UINT32 i = 0; i < frames; ++i)
                {
                    ring[cursor] = (packetFlags & AUDCLNT_BUFFERFLAGS_SILENT) ? 0.f :
                        .5f * (data[2*i] + data[2*i+1]);
                    cursor = (cursor + 1) % ring.size();
                }
                winrt::check_hresult(capture->ReleaseBuffer(frames));
                lastPacket = now;
                updated = true;
            }
            if (!updated && lastPacket && GetTickCount64() - lastPacket > 100)
            {
                // Some endpoints stop issuing packets entirely while idle.
                ring = {};
                lastPacket = 0;
                updated = true;
            }
            if (updated)
            {
                std::lock_guard lock(m_mutex);
                std::rotate_copy(ring.begin(), ring.begin() + cursor, ring.end(), m_samples.begin());
                m_lastPacket = lastPacket;
            }
            std::this_thread::sleep_for(10ms);
        }
        client->Stop();
    }

    SystemAudio::Frame SystemAudio::Read()
    {
        if (!m_worker.joinable())
            m_worker = std::jthread([this](std::stop_token stop) { Run(stop); });
        Frame frame;
        Samples samples;
        {
            std::lock_guard lock(m_mutex);
            frame.status = m_status;
            frame.device = m_device;
            if (!m_lastPacket || GetTickCount64() - m_lastPacket > 100) return frame;
            samples = m_samples;
        }
        frame.bands = Analyze(samples, Rate);
        return frame;
    }
}
