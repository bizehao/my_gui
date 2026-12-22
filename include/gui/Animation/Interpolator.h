#pragma once

// Android 风格的时间插值器（Interpolator）。
//
//   auto anim = gui::ValueAnimator::OfFloat({0.0f, 1.0f});
//   anim->SetInterpolator(gui::Interpolators::Overshoot(2.0f));
//
// Sample(fraction) 的输入是线性进度 0..1，输出是插值后的进度；
// 回弹类插值器允许输出越界（>1 / <0），关键帧求值时会按端点收敛。
// 全部为纯函数对象，可在多个动画之间共享。

#include <algorithm>
#include <cmath>
#include <memory>

namespace gui
{
    /// 插值器基类
    class Interpolator
    {
    public:
        virtual ~Interpolator() = default;
        virtual float Sample(float fraction) const = 0;
    };

    using InterpolatorPtr = std::shared_ptr<const Interpolator>;

    /// 匀速
    class LinearInterpolator final : public Interpolator
    {
    public:
        float Sample(float fraction) const override { return fraction; }
    };

    /// 两端慢、中间快（Android ValueAnimator 的默认插值器）
    class AccelerateDecelerateInterpolator final : public Interpolator
    {
    public:
        float Sample(float fraction) const override
        {
            constexpr double pi = 3.14159265358979323846;
            return static_cast<float>(std::cos((static_cast<double>(fraction) + 1.0) * pi) * 0.5 + 0.5);
        }
    };

    /// 由慢到快
    class AccelerateInterpolator final : public Interpolator
    {
    public:
        explicit AccelerateInterpolator(float factor = 2.0f)
            : m_factor(std::max(0.0f, factor))
        {
        }

        float Sample(float fraction) const override
        {
            if (m_factor == 1.0f)
            {
                return fraction;
            }
            return std::pow(fraction, m_factor);
        }

    private:
        float m_factor;
    };

    /// 由快到慢
    class DecelerateInterpolator final : public Interpolator
    {
    public:
        explicit DecelerateInterpolator(float factor = 2.0f)
            : m_factor(std::max(0.0f, factor))
        {
        }

        float Sample(float fraction) const override
        {
            if (m_factor == 1.0f)
            {
                return fraction;
            }
            return 1.0f - std::pow(1.0f - fraction, m_factor);
        }

    private:
        float m_factor;
    };

    /// 起步前先向反方向蓄力
    class AnticipateInterpolator final : public Interpolator
    {
    public:
        explicit AnticipateInterpolator(float tension = 2.0f)
            : m_tension(tension)
        {
        }

        float Sample(float fraction) const override
        {
            return fraction * fraction * ((m_tension + 1.0f) * fraction - m_tension);
        }

    private:
        float m_tension;
    };

    /// 越过终点后再回弹
    class OvershootInterpolator final : public Interpolator
    {
    public:
        explicit OvershootInterpolator(float tension = 2.0f)
            : m_tension(tension)
        {
        }

        float Sample(float fraction) const override
        {
            const float t = fraction - 1.0f;
            return t * t * ((m_tension + 1.0f) * t + m_tension) + 1.0f;
        }

    private:
        float m_tension;
    };

    /// 两端都带蓄力 / 回弹
    class AnticipateOvershootInterpolator final : public Interpolator
    {
    public:
        explicit AnticipateOvershootInterpolator(float tension = 2.0f)
            : m_tension(tension)
        {
        }

        float Sample(float fraction) const override
        {
            if (fraction < 0.5f)
            {
                return 0.5f * Anticipate(fraction * 2.0f);
            }
            return 0.5f * (Overshoot(fraction * 2.0f - 2.0f) + 2.0f);
        }

    private:
        float Anticipate(float t) const
        {
            return t * t * ((m_tension + 1.0f) * t - m_tension);
        }

        float Overshoot(float t) const
        {
            return t * t * ((m_tension + 1.0f) * t + m_tension);
        }

        float m_tension;
    };

    /// 弹跳落地
    class BounceInterpolator final : public Interpolator
    {
    public:
        float Sample(float fraction) const override
        {
            float t = fraction;
            if (t < 1.0f / 2.75f)
            {
                return 7.5625f * t * t;
            }
            if (t < 2.0f / 2.75f)
            {
                t -= 1.5f / 2.75f;
                return 7.5625f * t * t + 0.75f;
            }
            if (t < 2.5f / 2.75f)
            {
                t -= 2.25f / 2.75f;
                return 7.5625f * t * t + 0.9375f;
            }
            t -= 2.625f / 2.75f;
            return 7.5625f * t * t + 0.984375f;
        }
    };

    /// 正弦循环：动画过程中来回摆动 cycles 次
    class CycleInterpolator final : public Interpolator
    {
    public:
        explicit CycleInterpolator(float cycles = 1.0f)
            : m_cycles(cycles)
        {
        }

        float Sample(float fraction) const override
        {
            constexpr double pi = 3.14159265358979323846;
            return static_cast<float>(std::sin(2.0 * pi * static_cast<double>(m_cycles) * static_cast<double>(fraction)));
        }

    private:
        float m_cycles;
    };

    /// 三次贝塞尔缓动，等价 Android PathInterpolator(x1, y1, x2, y2)。
    /// 例如标准 Material 缓动：CubicBezier(0.4f, 0.0f, 0.2f, 1.0f)。
    class CubicBezierInterpolator final : public Interpolator
    {
    public:
        CubicBezierInterpolator(float x1, float y1, float x2, float y2)
            : m_x1(std::clamp(x1, 0.0f, 1.0f))
            , m_y1(y1)
            , m_x2(std::clamp(x2, 0.0f, 1.0f))
            , m_y2(y2)
        {
        }

        float Sample(float fraction) const override
        {
            if (fraction <= 0.0f)
            {
                return 0.0f;
            }
            if (fraction >= 1.0f)
            {
                return 1.0f;
            }

            // 先牛顿迭代解 x(t) = fraction，导数过小时退化为二分
            float t = fraction;
            for (int i = 0; i < 8; ++i)
            {
                const float error = Bezier(t, m_x1, m_x2) - fraction;
                if (std::abs(error) < 1e-5f)
                {
                    break;
                }
                const float slope = Derivative(t, m_x1, m_x2);
                if (std::abs(slope) < 1e-6f)
                {
                    break;
                }
                const float next = std::clamp(t - error / slope, 0.0f, 1.0f);
                if (next == t)
                {
                    break;
                }
                t = next;
            }
            return Bezier(t, m_y1, m_y2);
        }

    private:
        static float Bezier(float t, float p1, float p2)
        {
            const float u = 1.0f - t;
            return 3.0f * u * u * t * p1 + 3.0f * u * t * t * p2 + t * t * t;
        }

        static float Derivative(float t, float p1, float p2)
        {
            const float u = 1.0f - t;
            return 3.0f * u * u * p1 + 6.0f * u * t * (p2 - p1) + 3.0f * t * t * (1.0f - p2);
        }

        float m_x1;
        float m_y1;
        float m_x2;
        float m_y2;
    };

    /// 常用插值器的工厂：无参数的返回共享实例，带参数的按参数新建
    namespace Interpolators
    {
        inline InterpolatorPtr Linear()
        {
            static const InterpolatorPtr value = std::make_shared<LinearInterpolator>();
            return value;
        }

        inline InterpolatorPtr AccelerateDecelerate()
        {
            static const InterpolatorPtr value = std::make_shared<AccelerateDecelerateInterpolator>();
            return value;
        }

        inline InterpolatorPtr Accelerate(float factor = 2.0f)
        {
            return std::make_shared<AccelerateInterpolator>(factor);
        }

        inline InterpolatorPtr Decelerate(float factor = 2.0f)
        {
            return std::make_shared<DecelerateInterpolator>(factor);
        }

        inline InterpolatorPtr Anticipate(float tension = 2.0f)
        {
            return std::make_shared<AnticipateInterpolator>(tension);
        }

        inline InterpolatorPtr Overshoot(float tension = 2.0f)
        {
            return std::make_shared<OvershootInterpolator>(tension);
        }

        inline InterpolatorPtr AnticipateOvershoot(float tension = 2.0f)
        {
            return std::make_shared<AnticipateOvershootInterpolator>(tension);
        }

        inline InterpolatorPtr Bounce()
        {
            static const InterpolatorPtr value = std::make_shared<BounceInterpolator>();
            return value;
        }

        inline InterpolatorPtr Cycle(float cycles = 1.0f)
        {
            return std::make_shared<CycleInterpolator>(cycles);
        }

        inline InterpolatorPtr CubicBezier(float x1, float y1, float x2, float y2)
        {
            return std::make_shared<CubicBezierInterpolator>(x1, y1, x2, y2);
        }
    } // namespace Interpolators
} // namespace gui
