#pragma once

// 属性动画的公共基类（对齐 Android Animator / ValueAnimator 的公共部分）：
// 生命周期、开始 / 结束 / 取消 / 重复通知、监听器、帧驱动注册。
//
// 具体时间轴由子类实现：
//   * ValueAnimator     —— 在关键帧之间插值，并通过更新事件驱动属性
//   * AnimatorSet       —— 按并排 / 顺序 / 依赖关系编排多个动画
//
// 动画由进程级的 AnimationClock 每帧推进（DispatcherQueueTimer，约 60Hz）。
// 必须在 UI 线程使用；动画对象需要由 shared_ptr 持有（Start 内部会 shared_from_this）。

#include "gui/Animation/Interpolator.h"

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace gui
{
    class Animator;

    /// 动画生命周期监听器（对齐 Android Animator.AnimatorListener）。
    /// 未赋值的回调不会被调用，按需填写即可。
    struct AnimatorListener
    {
        std::function<void(Animator &)> onStart;
        std::function<void(Animator &)> onEnd;
        std::function<void(Animator &)> onCancel;
        /// 第 repeatIndex 次重复开始时触发（从 1 开始）
        std::function<void(Animator &, int)> onRepeat;
    };

    /// 动画基类
    class Animator : public std::enable_shared_from_this<Animator>
    {
    public:
        Animator() = default;
        virtual ~Animator() = default;

        Animator(const Animator &) = delete;
        Animator &operator=(const Animator &) = delete;

        //==================== 播放控制 ====================

        /// 从头开始播放；已在播放时会先取消再重来
        virtual void Start() = 0;
        /// 取消：停在当前状态，派发 onCancel
        virtual void Cancel() = 0;
        /// 立即跳到动画终点，派发 onEnd
        virtual void End() = 0;

        virtual bool IsRunning() const noexcept = 0;
        virtual bool IsStarted() const noexcept = 0;

        /// 手动推进时间轴（毫秒）。动画时钟每帧调用；
        /// 也可以在没有窗口的场景逐帧驱动，便于验证。
        virtual void Advance(long long deltaMs) = 0;

        /// 整条动画的总时长（含 startDelay、重复次数），供 AnimatorSet 排期
        virtual long long TotalDuration() const noexcept = 0;

        //==================== 监听器 ====================

        /// 注册监听器，返回可用于移除的令牌
        std::size_t AddListener(AnimatorListener listener);
        void RemoveListener(std::size_t token);
        void RemoveAllListeners();

    protected:
        void NotifyStart();
        void NotifyEnd();
        void NotifyCancel();
        void NotifyRepeat(int repeatIndex);

        /// 注册到进程级动画时钟；返回 false 表示没有可用的 DispatcherQueue
        bool RegisterWithClock();
        void UnregisterFromClock();

    private:
        friend class AnimatorSet;

        /// 由父动画（AnimatorSet）驱动：播放但不注册到动画时钟
        virtual void StartContained() = 0;

        std::vector<std::pair<std::size_t, AnimatorListener>> m_listeners;
        std::size_t m_nextListenerToken = 1;
    };
} // namespace gui
