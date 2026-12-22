#include "gui/Animation/Animator.h"

#include "AnimationClock.h"

#include <algorithm>

namespace gui
{
    std::size_t Animator::AddListener(AnimatorListener listener)
    {
        const std::size_t token = m_nextListenerToken++;
        m_listeners.emplace_back(token, std::move(listener));
        return token;
    }

    void Animator::RemoveListener(std::size_t token)
    {
        const auto it = std::find_if(m_listeners.begin(), m_listeners.end(),
            [token](const auto &item) { return item.first == token; });
        if (it != m_listeners.end())
        {
            m_listeners.erase(it);
        }
    }

    void Animator::RemoveAllListeners()
    {
        m_listeners.clear();
    }

    //====================================================================
    // 通知：先拷一份，回调里增删监听器不影响本次派发
    //====================================================================

    void Animator::NotifyStart()
    {
        const auto snapshot = m_listeners;
        for (const auto &[token, listener] : snapshot)
        {
            if (listener.onStart)
            {
                listener.onStart(*this);
            }
        }
    }

    void Animator::NotifyEnd()
    {
        const auto snapshot = m_listeners;
        for (const auto &[token, listener] : snapshot)
        {
            if (listener.onEnd)
            {
                listener.onEnd(*this);
            }
        }
    }

    void Animator::NotifyCancel()
    {
        const auto snapshot = m_listeners;
        for (const auto &[token, listener] : snapshot)
        {
            if (listener.onCancel)
            {
                listener.onCancel(*this);
            }
        }
    }

    void Animator::NotifyRepeat(int repeatIndex)
    {
        const auto snapshot = m_listeners;
        for (const auto &[token, listener] : snapshot)
        {
            if (listener.onRepeat)
            {
                listener.onRepeat(*this, repeatIndex);
            }
        }
    }

    //====================================================================
    // 帧驱动
    //====================================================================

    bool Animator::RegisterWithClock()
    {
        try
        {
            return AnimationClock::Get().Add(shared_from_this());
        }
        catch (const std::bad_weak_ptr &)
        {
            // 不是由 shared_ptr 持有：无法安全地交给时钟，调用方走立即完成分支
            return false;
        }
    }

    void Animator::UnregisterFromClock()
    {
        AnimationClock::Get().Remove(this);
    }
} // namespace gui
