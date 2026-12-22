#pragma once

// 属性动画的取值模型：关键帧 + 分段求值。
//
//   * Keyframe<T>：fraction 处的值，可选一个只作用于「本帧 → 下一帧」的插值器
//   * EvaluateKeyframes：按进度在关键帧序列里取值，越界取端点值
//   * MakeEvenKeyframes：把一串等距取值（Android 的 ofFloat(a, b, c)）转成关键帧
//
// Color 按 ARGB 分量分别插值，与 Android ArgbEvaluator 的行为一致。

#include "gui/Animation/Interpolator.h"
#include "gui/Core/Types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace gui
{
    /// 关键帧之间的线性求值；数值类型直接用 from + (to - from) * t
    template <class T>
    T LerpValue(const T &from, const T &to, float fraction)
    {
        return static_cast<T>(from + (to - from) * fraction);
    }

    template <>
    inline Color LerpValue<Color>(const Color &from, const Color &to, float fraction)
    {
        auto mix = [fraction](std::uint8_t a, std::uint8_t b)
        {
            return static_cast<std::uint8_t>(std::lround(
                static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * fraction));
        };

        Color result{};
        result.A = mix(from.A, to.A);
        result.R = mix(from.R, to.R);
        result.G = mix(from.G, to.G);
        result.B = mix(from.B, to.B);
        return result;
    }

    /// 单个关键帧
    template <class T>
    struct Keyframe
    {
        float fraction = 0.0f;
        T value{};
        /// 只作用于本帧到下一帧这一段的插值器；为空表示线性
        InterpolatorPtr interpolator;

        Keyframe() = default;
        Keyframe(float at, T value)
            : fraction(at)
            , value(std::move(value))
        {
        }

        static Keyframe Of(float at, T value)
        {
            return Keyframe(at, std::move(value));
        }

        Keyframe &WithInterpolator(InterpolatorPtr value)
        {
            interpolator = std::move(value);
            return *this;
        }
    };

    /// 按进度在关键帧序列里取值；进度超出首尾时直接取端点值
    template <class T>
    T EvaluateKeyframes(const std::vector<Keyframe<T>> &frames, float fraction)
    {
        if (frames.empty())
        {
            return T{};
        }
        if (frames.size() == 1)
        {
            return frames.front().value;
        }
        if (fraction <= frames.front().fraction)
        {
            return frames.front().value;
        }
        if (fraction >= frames.back().fraction)
        {
            return frames.back().value;
        }

        for (std::size_t i = 0; i + 1 < frames.size(); ++i)
        {
            const Keyframe<T> &from = frames[i];
            const Keyframe<T> &to = frames[i + 1];
            if (fraction > to.fraction)
            {
                continue;
            }

            const float span = to.fraction - from.fraction;
            float local = span > 1e-6f ? (fraction - from.fraction) / span : 1.0f;
            local = std::clamp(local, 0.0f, 1.0f);
            if (from.interpolator)
            {
                local = from.interpolator->Sample(local);
            }
            return LerpValue(from.value, to.value, local);
        }

        return frames.back().value;
    }

    /// 等距取值 → 关键帧（首个 fraction 0，末个 1）
    template <class T>
    std::vector<Keyframe<T>> MakeEvenKeyframes(const std::vector<T> &values)
    {
        std::vector<Keyframe<T>> frames;
        if (values.empty())
        {
            return frames;
        }

        const float last = static_cast<float>(values.size() - 1);
        for (std::size_t i = 0; i < values.size(); ++i)
        {
            const float fraction = values.size() == 1
                ? 0.0f
                : static_cast<float>(i) / last;
            frames.emplace_back(fraction, values[i]);
        }
        return frames;
    }
} // namespace gui
