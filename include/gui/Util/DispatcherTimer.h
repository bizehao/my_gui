#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>

namespace gui
{
    /// 基于当前线程 DispatcherQueue 的定时器封装（底层是 DispatcherQueueTimer）。
    ///
    /// 取代原先由渲染宿主提供的 RegisterTimer / UnregisterTimer：控件自己创建一个
    /// 定时器并自行启停，不再依赖 UiHost，也不再占用窗口的 WM_TIMER。
    /// 必须在已创建 DispatcherQueue 的 UI 线程上使用（App::Init 会创建）；
    /// 没有队列时 Start 返回 false，调用方据此走"无定时器"的降级分支。
    ///
    /// 支持重复 / 单次两种模式；在回调内部调用 Stop 也安全（延迟到回调返回后再释放）。
    class DispatcherTimer
    {
    public:
        DispatcherTimer() = default;
        ~DispatcherTimer() { Stop(); }

        DispatcherTimer(const DispatcherTimer &) = delete;
        DispatcherTimer &operator=(const DispatcherTimer &) = delete;
        DispatcherTimer(DispatcherTimer &&) = delete;
        DispatcherTimer &operator=(DispatcherTimer &&) = delete;

        /// 启动定时器：每隔 intervalMs 回调一次；repeating = false 时只触发一次后自动停止。
        /// 已在运行时先停掉旧的。返回 false 表示没有可用队列或参数非法。
        /// 不允许在自身回调里调用 Start。
        bool Start(uint32_t intervalMs, std::function<void()> callback, bool repeating = true)
        {
            if (intervalMs == 0 || !callback || m_inTick)
            {
                return false;
            }
            Stop();

            const auto queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
            if (!queue)
            {
                return false;
            }

            m_queue = queue;
            m_callback = std::move(callback);
            m_repeating = repeating;
            m_timer = queue.CreateTimer();
            m_timer.Interval(std::chrono::milliseconds(intervalMs));
            m_timer.IsRepeating(repeating);
            m_tickToken = m_timer.Tick([this](const auto &, const auto &) { OnTick(); });
            m_timer.Start();
            return true;
        }

        /// 停止并释放定时器。可在回调内部调用。
        void Stop()
        {
            if (!m_timer)
            {
                return;
            }
            if (m_inTick)
            {
                // 正在自己的回调里：等回调返回后再释放，避免在事件触发过程中销毁事件源
                m_stopRequested = true;
                return;
            }
            Release();
        }

        bool IsRunning() const noexcept { return m_timer != nullptr; }
        explicit operator bool() const noexcept { return IsRunning(); }

    private:
        void OnTick()
        {
            // 先拷贝一份：回调里可能 Stop 清空 m_callback
            const std::function<void()> callback = m_callback;
            if (callback)
            {
                m_inTick = true;
                callback();
                m_inTick = false;
            }
            // 单次定时器触发完即回收；回调里 Stop 过的也在这里统一释放
            if (m_stopRequested || !m_repeating)
            {
                m_stopRequested = false;
                Release();
            }
        }

        void Release()
        {
            if (m_timer)
            {
                m_timer.Stop();
                m_timer.Tick(m_tickToken);
                m_tickToken = {};
                m_timer = nullptr;
            }
            m_queue = nullptr;
            m_callback = nullptr;
        }

        winrt::Windows::System::DispatcherQueue m_queue{ nullptr };
        winrt::Windows::System::DispatcherQueueTimer m_timer{ nullptr };
        winrt::event_token m_tickToken{};
        std::function<void()> m_callback;
        bool m_repeating = false;
        bool m_inTick = false;
        bool m_stopRequested = false;
    };
} // namespace gui
