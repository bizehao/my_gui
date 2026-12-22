#include "gui/Animation/ValueAnimator.h"

#include <algorithm>
#include <limits>

namespace gui
{
    namespace
    {
        /// 无限循环的"总时长"：足够大，不会溢出，也不会在可预见的时间内结束
        constexpr long long kInfiniteDuration = std::numeric_limits<long long>::max() / 4;
    } // namespace

    ValueAnimator::ValueAnimator()
        : m_interpolator(Interpolators::AccelerateDecelerate())
    {
    }

    ValueAnimator::~ValueAnimator() = default;

    //====================================================================
    // 构造
    //====================================================================

    std::shared_ptr<ValueAnimator> ValueAnimator::OfFloat(std::initializer_list<float> values)
    {
        auto animator = std::make_shared<ValueAnimator>();
        animator->SetFloatKeyframes(MakeEvenKeyframes(std::vector<float>(values)));
        return animator;
    }

    std::shared_ptr<ValueAnimator> ValueAnimator::OfFloat(std::vector<Keyframe<float>> keyframes)
    {
        auto animator = std::make_shared<ValueAnimator>();
        animator->SetFloatKeyframes(std::move(keyframes));
        return animator;
    }

    std::shared_ptr<ValueAnimator> ValueAnimator::OfColor(std::initializer_list<Color> values)
    {
        auto animator = std::make_shared<ValueAnimator>();
        animator->SetColorKeyframes(MakeEvenKeyframes(std::vector<Color>(values)));
        return animator;
    }

    std::shared_ptr<ValueAnimator> ValueAnimator::OfColor(std::vector<Keyframe<Color>> keyframes)
    {
        auto animator = std::make_shared<ValueAnimator>();
        animator->SetColorKeyframes(std::move(keyframes));
        return animator;
    }

    //====================================================================
    // 时间轴配置
    //====================================================================

    ValueAnimator &ValueAnimator::Duration(int milliseconds)
    {
        m_duration = std::max(0, milliseconds);
        return *this;
    }

    ValueAnimator &ValueAnimator::StartDelay(int milliseconds)
    {
        m_startDelay = std::max(0, milliseconds);
        return *this;
    }

    ValueAnimator &ValueAnimator::RepeatCount(int count)
    {
        m_repeatCount = std::max(-1, count);
        return *this;
    }

    ValueAnimator &ValueAnimator::RepeatMode(gui::RepeatMode mode)
    {
        m_repeatMode = mode;
        return *this;
    }

    ValueAnimator &ValueAnimator::SetInterpolator(InterpolatorPtr interpolator)
    {
        m_interpolator = interpolator ? std::move(interpolator) : Interpolators::Linear();
        return *this;
    }

    //====================================================================
    // 更新事件
    //====================================================================

    std::size_t ValueAnimator::AddUpdateListener(UpdateCallback callback)
    {
        const std::size_t token = m_nextUpdateToken++;
        m_updateListeners.emplace_back(token, std::move(callback));
        return token;
    }

    void ValueAnimator::RemoveUpdateListener(std::size_t token)
    {
        const auto it = std::find_if(m_updateListeners.begin(), m_updateListeners.end(),
            [token](const auto &item) { return item.first == token; });
        if (it != m_updateListeners.end())
        {
            m_updateListeners.erase(it);
        }
    }

    void ValueAnimator::RemoveAllUpdateListeners()
    {
        m_updateListeners.clear();
    }

    //====================================================================
    // 关键帧
    //====================================================================

    void ValueAnimator::SetFloatKeyframes(std::vector<Keyframe<float>> frames)
    {
        m_valueKind = ValueKind::Float;
        m_floatFrames = std::move(frames);
        m_colorFrames.clear();
    }

    void ValueAnimator::SetColorKeyframes(std::vector<Keyframe<Color>> frames)
    {
        m_valueKind = ValueKind::Color;
        m_colorFrames = std::move(frames);
        m_floatFrames.clear();
    }

    void ValueAnimator::SetFirstValue(float value)
    {
        if (!m_floatFrames.empty())
        {
            m_floatFrames.front().value = value;
        }
    }

    void ValueAnimator::SetFirstValue(Color value)
    {
        if (!m_colorFrames.empty())
        {
            m_colorFrames.front().value = value;
        }
    }

    bool ValueAnimator::HasKeyframes() const noexcept
    {
        return !m_floatFrames.empty() || !m_colorFrames.empty();
    }

    //====================================================================
    // 播放控制
    //====================================================================

    void ValueAnimator::Start()
    {
        StartInternal(true);
    }

    void ValueAnimator::StartContained()
    {
        StartInternal(false);
    }

    void ValueAnimator::StartInternal(bool registerClock)
    {
        if (!HasKeyframes())
        {
            return;
        }

        // 同一实例只能有一条时间轴
        if (m_running)
        {
            Cancel();
        }

        m_elapsed = 0;
        m_repeatIndex = 0;
        m_running = true;
        m_started = true;

        NotifyStart();
        if (!m_running)
        {
            // onStart 里取消了动画
            return;
        }

        // StartDelay 为 0 时立即落到首帧；有延迟则等时间到了再取值
        if (m_startDelay <= 0)
        {
            ApplyFraction(0.0f);
        }

        if (registerClock && !RegisterWithClock())
        {
            // 没有帧时钟：直接落到终态，保证界面不会停在半路
            FinishAtEnd();
            return;
        }

        // 零时长：不必等下一帧
        if (m_duration <= 0 && m_repeatCount <= 0)
        {
            FinishAtEnd();
        }
    }

    void ValueAnimator::Cancel()
    {
        if (!m_running)
        {
            return;
        }

        m_running = false;
        m_started = false;
        UnregisterFromClock();
        NotifyCancel();
    }

    void ValueAnimator::End()
    {
        if (!m_running)
        {
            return;
        }
        FinishAtEnd();
    }

    void ValueAnimator::FinishAtEnd()
    {
        if (!m_running)
        {
            return;
        }

        // 最后一轮的方向决定终值：Reverse 且总循环次数为偶数时停在 0
        float finalFraction = 1.0f;
        if (m_repeatMode == RepeatMode::Reverse && m_repeatCount > 0 && (m_repeatCount % 2) == 1)
        {
            finalFraction = 0.0f;
        }

        m_running = false;
        m_started = false;
        UnregisterFromClock();
        ApplyFraction(finalFraction);
        NotifyEnd();
    }

    void ValueAnimator::Advance(long long deltaMs)
    {
        if (!m_running)
        {
            return;
        }
        if (!HasKeyframes())
        {
            FinishAtEnd();
            return;
        }

        if (deltaMs > 0)
        {
            m_elapsed += deltaMs;
        }
        if (m_elapsed < m_startDelay)
        {
            return;
        }

        const long long playTime = m_elapsed - m_startDelay;
        const long long loop = std::max<long long>(1, m_duration);
        const long long total = m_repeatCount < 0
            ? kInfiniteDuration
            : loop * (m_repeatCount + 1);

        if (playTime >= total)
        {
            FinishAtEnd();
            return;
        }

        const long long index = playTime / loop;
        while (m_repeatIndex < index)
        {
            ++m_repeatIndex;
            NotifyRepeat(m_repeatIndex);
            if (!m_running)
            {
                // onRepeat 里取消了动画
                return;
            }
        }

        float fraction = static_cast<float>(playTime % loop) / static_cast<float>(loop);
        if (m_repeatMode == RepeatMode::Reverse && (index % 2) == 1)
        {
            fraction = 1.0f - fraction;
        }
        ApplyFraction(fraction);
    }

    long long ValueAnimator::TotalDuration() const noexcept
    {
        if (m_repeatCount < 0)
        {
            return kInfiniteDuration;
        }
        return static_cast<long long>(m_startDelay) +
            static_cast<long long>(m_duration) * (m_repeatCount + 1);
    }

    //====================================================================
    // 取值
    //====================================================================

    void ValueAnimator::ApplyFraction(float fraction)
    {
        m_fraction = std::clamp(fraction, 0.0f, 1.0f);
        m_animatedFraction = m_interpolator ? m_interpolator->Sample(m_fraction) : m_fraction;

        if (m_valueKind == ValueKind::Float)
        {
            m_animatedFloat = EvaluateKeyframes(m_floatFrames, m_animatedFraction);
        }
        else
        {
            m_animatedColor = EvaluateKeyframes(m_colorFrames, m_animatedFraction);
        }

        // 先写目标属性，再派发更新事件：监听器读到的界面状态与当前值一致
        OnValueUpdated(m_animatedFraction);

        const auto listeners = m_updateListeners;
        for (const auto &[token, callback] : listeners)
        {
            if (callback)
            {
                callback(*this);
            }
        }
    }
} // namespace gui
