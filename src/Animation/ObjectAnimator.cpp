#include "gui/Animation/ObjectAnimator.h"

#include <utility>
#include <vector>

namespace gui
{
    ObjectAnimator::ObjectAnimator() = default;
    ObjectAnimator::~ObjectAnimator() = default;

    //====================================================================
    // 播放控制：开始前把目标属性的当前值补进首帧
    //====================================================================

    void ObjectAnimator::Start()
    {
        if (!TargetAlive())
        {
            return;
        }
        StartFromTarget();
        ValueAnimator::Start();
    }

    void ObjectAnimator::StartContained()
    {
        if (!TargetAlive())
        {
            return;
        }
        StartFromTarget();
        ValueAnimator::StartContained();
    }

    bool ObjectAnimator::TargetAlive() const
    {
        return !m_targetAlive || m_targetAlive();
    }

    void ObjectAnimator::StartFromTarget()
    {
        if (!m_autoFrom)
        {
            return;
        }
        if (m_colorProperty)
        {
            if (m_readColor)
            {
                SetFirstValue(m_readColor());
            }
        }
        else if (m_readFloat)
        {
            SetFirstValue(m_readFloat());
        }
    }

    //====================================================================
    // 关键帧：只给一个目标值时，首帧先占位，Start 时再换成当前值
    //====================================================================

    void ObjectAnimator::BindFloatValues(std::initializer_list<float> values)
    {
        m_colorProperty = false;

        std::vector<float> list(values);
        if (list.size() == 1)
        {
            m_autoFrom = true;
            SetFloatKeyframes({
                Keyframe<float>(0.0f, list.front()),
                Keyframe<float>(1.0f, list.front()),
            });
            return;
        }

        m_autoFrom = false;
        SetFloatKeyframes(MakeEvenKeyframes(list));
    }

    void ObjectAnimator::BindColorValues(std::initializer_list<Color> values)
    {
        m_colorProperty = true;

        std::vector<Color> list(values);
        if (list.size() == 1)
        {
            m_autoFrom = true;
            SetColorKeyframes({
                Keyframe<Color>(0.0f, list.front()),
                Keyframe<Color>(1.0f, list.front()),
            });
            return;
        }

        m_autoFrom = false;
        SetColorKeyframes(MakeEvenKeyframes(list));
    }

    //====================================================================
    // 每帧写回目标属性
    //====================================================================

    void ObjectAnimator::OnValueUpdated(float animatedFraction)
    {
        (void)animatedFraction;

        if (m_colorProperty)
        {
            if (m_writeColor)
            {
                m_writeColor(AnimatedColor());
            }
            return;
        }

        if (m_writeFloat)
        {
            m_writeFloat(AnimatedFloat());
        }
    }
} // namespace gui
