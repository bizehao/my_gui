#pragma once

// 进程级动画时钟：所有正在播放的属性动画共用一条 16ms 的帧节拍。
//
// 只在实现内部使用（不随公共头暴露）：Animator::RegisterWithClock 负责入队，
// 队列空了自动停表，避免空闲时白白唤醒 CPU。
//
// 必须在 UI 线程使用；没有 DispatcherQueue（无窗口 / 控制台）时 Add 返回 false，
// 调用方据此把动画直接推到终态。

#include "gui/Animation/Animator.h"
#include "gui/Util/DispatcherTimer.h"

#include <chrono>
#include <memory>
#include <vector>

namespace gui
{
    class AnimationClock
    {
    public:
        static AnimationClock &Get();

        /// 加入播放队列；返回 false 表示没有可用的帧节拍
        bool Add(const std::shared_ptr<Animator> &animator);
        /// 移出播放队列（重复移除无副作用）
        void Remove(const Animator *animator);

        bool IsEmpty() const noexcept { return m_running.empty(); }

    private:
        AnimationClock() = default;

        void Tick();

        std::vector<std::shared_ptr<Animator>> m_running;
        DispatcherTimer m_timer;
        std::chrono::steady_clock::time_point m_lastTick{};
    };
} // namespace gui
