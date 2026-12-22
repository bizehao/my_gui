#include "AnimationClock.h"

#include <algorithm>
#include <cstdint>

namespace gui
{
    namespace
    {
        /// 约 60Hz；实际节拍受 DispatcherQueue 与合成帧率影响
        constexpr std::uint32_t kFrameIntervalMs = 16;
        /// 卡顿 / 窗口挂起后单帧最多推进的时间，避免动画瞬间跳到终点
        constexpr long long kMaxStepMs = 50;
    } // namespace

    AnimationClock &AnimationClock::Get()
    {
        static AnimationClock clock;
        return clock;
    }

    bool AnimationClock::Add(const std::shared_ptr<Animator> &animator)
    {
        if (!animator)
        {
            return false;
        }

        if (std::find(m_running.begin(), m_running.end(), animator) == m_running.end())
        {
            m_running.push_back(animator);
        }

        if (!m_timer.IsRunning())
        {
            m_lastTick = std::chrono::steady_clock::now();
            if (!m_timer.Start(kFrameIntervalMs, [this] { Tick(); }, true))
            {
                // 没有 DispatcherQueue：交给调用方走"立即完成"的降级路径
                m_running.clear();
                return false;
            }
        }
        return true;
    }

    void AnimationClock::Remove(const Animator *animator)
    {
        const auto it = std::find_if(m_running.begin(), m_running.end(),
            [animator](const std::shared_ptr<Animator> &item) { return item.get() == animator; });
        if (it != m_running.end())
        {
            m_running.erase(it);
        }
        if (m_running.empty())
        {
            m_timer.Stop();
        }
    }

    void AnimationClock::Tick()
    {
        const auto now = std::chrono::steady_clock::now();
        long long delta = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastTick).count();
        m_lastTick = now;
        if (delta <= 0)
        {
            return;
        }
        delta = std::min(delta, kMaxStepMs);

        // 快照迭代：推进过程中动画可能自行结束，或被监听器新增 / 取消
        const std::vector<std::shared_ptr<Animator>> snapshot = m_running;
        for (const auto &animator : snapshot)
        {
            if (!animator->IsRunning())
            {
                Remove(animator.get());
                continue;
            }

            animator->Advance(delta);

            if (!animator->IsRunning())
            {
                Remove(animator.get());
            }
        }

        if (m_running.empty())
        {
            m_timer.Stop();
        }
    }
} // namespace gui
