#pragma once

// 属性动画（对齐 Android ObjectAnimator）：把 ValueAnimator 的插值结果写回目标对象属性。
//
//   auto anim = ObjectAnimator::OfFloat(stepper, &Stepper::Value, &Stepper::Value, {100.0f});
//   anim->Duration(500)->Start();
//
//   * 目标用 weak_ptr 持有：对象销毁后动画自动失效，不会访问悬垂指针
//   * 只给一个目标值时，起点取开始瞬间属性的当前值（同 Android）
//   * 支持 float / double / Color 三类属性

#include "gui/Animation/ValueAnimator.h"

namespace gui
{
    class ObjectAnimator : public ValueAnimator
    {
    public:
        ObjectAnimator();
        ~ObjectAnimator() override;

        //==================== 浮点属性 ====================

        template <class T>
        static std::shared_ptr<ObjectAnimator> OfFloat(std::shared_ptr<T> target,
            float (T::*getter)() const,
            void (T::*setter)(float),
            std::initializer_list<float> values)
        {
            auto animator = std::make_shared<ObjectAnimator>();
            const std::weak_ptr<T> weak = target;
            animator->m_targetAlive = [weak] { return !weak.expired(); };
            animator->m_readFloat = [weak, getter]
            {
                const auto instance = weak.lock();
                return instance ? (instance.get()->*getter)() : 0.0f;
            };
            animator->m_writeFloat = [weak, setter](float value)
            {
                if (const auto instance = weak.lock())
                {
                    (instance.get()->*setter)(value);
                }
            };
            animator->BindFloatValues(values);
            return animator;
        }

        /// double 属性（如 Slider / Stepper 的 Value）：按 float 插值后写回
        template <class T>
        static std::shared_ptr<ObjectAnimator> OfFloat(std::shared_ptr<T> target,
            double (T::*getter)() const,
            void (T::*setter)(double),
            std::initializer_list<float> values)
        {
            auto animator = std::make_shared<ObjectAnimator>();
            const std::weak_ptr<T> weak = target;
            animator->m_targetAlive = [weak] { return !weak.expired(); };
            animator->m_readFloat = [weak, getter]
            {
                const auto instance = weak.lock();
                return instance ? static_cast<float>((instance.get()->*getter)()) : 0.0f;
            };
            animator->m_writeFloat = [weak, setter](float value)
            {
                if (const auto instance = weak.lock())
                {
                    (instance.get()->*setter)(static_cast<double>(value));
                }
            };
            animator->BindFloatValues(values);
            return animator;
        }

        //==================== 颜色属性 ====================

        template <class T>
        static std::shared_ptr<ObjectAnimator> OfColor(std::shared_ptr<T> target,
            Color (T::*getter)() const,
            void (T::*setter)(Color),
            std::initializer_list<Color> values)
        {
            auto animator = std::make_shared<ObjectAnimator>();
            const std::weak_ptr<T> weak = target;
            animator->m_targetAlive = [weak] { return !weak.expired(); };
            animator->m_readColor = [weak, getter]
            {
                const auto instance = weak.lock();
                return instance ? (instance.get()->*getter)() : Color{};
            };
            animator->m_writeColor = [weak, setter](Color value)
            {
                if (const auto instance = weak.lock())
                {
                    (instance.get()->*setter)(value);
                }
            };
            animator->BindColorValues(values);
            return animator;
        }

        void Start() override;

    protected:
        void OnValueUpdated(float animatedFraction) override;

    private:
        void StartContained() override;
        /// 把目标属性的当前值写进首个关键帧（只给了目标值时使用）
        void StartFromTarget();
        void BindFloatValues(std::initializer_list<float> values);
        void BindColorValues(std::initializer_list<Color> values);
        bool TargetAlive() const;

        std::function<bool()> m_targetAlive;
        std::function<float()> m_readFloat;
        std::function<void(float)> m_writeFloat;
        std::function<Color()> m_readColor;
        std::function<void(Color)> m_writeColor;
        bool m_colorProperty = false;
        bool m_autoFrom = false;
    };
} // namespace gui
