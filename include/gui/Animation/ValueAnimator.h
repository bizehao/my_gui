#pragma once

// 数值属性动画（对齐 Android ValueAnimator）。
//
//   auto anim = ValueAnimator::OfFloat({0.0f, 100.0f});
//   anim->Duration(600)->RepeatCount(-1)->RepeatMode(RepeatMode::Reverse);
//   anim->AddUpdateListener([](ValueAnimator &a) { Use(a.AnimatedFloat()); });
//   anim->Start();
//
// 时间轴语义与 Android 一致：
//   * Duration 是一轮循环的时长，RepeatCount 是额外重复次数（-1 为无限）
//   * StartDelay 在第一次取值前等待，不参与单轮时长
//   * Reverse 模式下偶数轮正放、奇数轮倒放
//   * 整条动画的进度再经过一次 Interpolator，关键帧自身还能带段内插值器

#include "gui/Animation/Animator.h"
#include "gui/Animation/AnimationValue.h"

#include <initializer_list>
#include <utility>
#include <vector>

namespace gui
{
    /// 重复播放模式
    enum class RepeatMode
    {
        Restart, ///< 每一轮都从头开始
        Reverse, ///< 正放 / 倒放交替
    };

    class ValueAnimator : public Animator
    {
    public:
        using UpdateCallback = std::function<void(ValueAnimator &)>;

        ValueAnimator();
        ~ValueAnimator() override;

        //==================== 构造 ====================

        /// 等距浮点关键帧，例如 OfFloat({0.0f, 50.0f, 100.0f})
        static std::shared_ptr<ValueAnimator> OfFloat(std::initializer_list<float> values);
        /// 自定义关键帧（可逐段指定插值器）
        static std::shared_ptr<ValueAnimator> OfFloat(std::vector<Keyframe<float>> keyframes);
        /// 等距颜色关键帧
        static std::shared_ptr<ValueAnimator> OfColor(std::initializer_list<Color> values);
        /// 自定义颜色关键帧
        static std::shared_ptr<ValueAnimator> OfColor(std::vector<Keyframe<Color>> keyframes);

        //==================== 时间轴配置 ====================

        ValueAnimator &Duration(int milliseconds);
        ValueAnimator &StartDelay(int milliseconds);
        /// 额外重复次数；-1 表示无限循环
        ValueAnimator &RepeatCount(int count);
        ValueAnimator &RepeatMode(RepeatMode mode);
        ValueAnimator &SetInterpolator(InterpolatorPtr interpolator);

        int Duration() const noexcept { return m_duration; }
        int StartDelay() const noexcept { return m_startDelay; }
        int RepeatCount() const noexcept { return m_repeatCount; }
        /// 当前重复模式（方法名与类型名一致，类型需写全 gui::RepeatMode）
        gui::RepeatMode RepeatMode() const noexcept { return m_repeatMode; }
        InterpolatorPtr Interpolator() const noexcept { return m_interpolator; }

        //==================== 当前值 ====================

        /// 原始播放进度（未插值）
        float Fraction() const noexcept { return m_fraction; }
        /// 插值后的进度，回弹类插值器可能超出 [0,1]
        float AnimatedFraction() const noexcept { return m_animatedFraction; }
        /// 当前浮点值（OfFloat 时有意义）
        float AnimatedFloat() const noexcept { return m_animatedFloat; }
        /// 当前颜色值（OfColor 时有意义）
        Color AnimatedColor() const noexcept { return m_animatedColor; }
        bool IsColorValue() const noexcept { return m_valueKind == ValueKind::Color; }

        //==================== 更新事件 ====================

        std::size_t AddUpdateListener(UpdateCallback callback);
        void RemoveUpdateListener(std::size_t token);
        void RemoveAllUpdateListeners();

        //==================== Animator ====================

        void Start() override;
        void Cancel() override;
        void End() override;
        bool IsRunning() const noexcept override { return m_running; }
        bool IsStarted() const noexcept override { return m_started; }
        void Advance(long long deltaMs) override;
        long long TotalDuration() const noexcept override;

    protected:
        enum class ValueKind
        {
            Float,
            Color,
        };

        void SetFloatKeyframes(std::vector<Keyframe<float>> frames);
        void SetColorKeyframes(std::vector<Keyframe<Color>> frames);
        /// 改写首个关键帧的值（ObjectAnimator 用目标当前值作为起点）
        void SetFirstValue(float value);
        void SetFirstValue(Color value);

        /// 每帧插值结果落地钩子（ObjectAnimator 重写它写目标属性）
        virtual void OnValueUpdated(float animatedFraction) { (void)animatedFraction; }

        /// 由父动画（AnimatorSet）驱动时的启动入口
        void StartContained() override;

    private:
        void StartInternal(bool registerClock);
        void ApplyFraction(float fraction);
        void FinishAtEnd();
        bool HasKeyframes() const noexcept;

        int m_duration = 300;
        int m_startDelay = 0;
        int m_repeatCount = 0;
        gui::RepeatMode m_repeatMode = gui::RepeatMode::Restart;
        InterpolatorPtr m_interpolator;

        ValueKind m_valueKind = ValueKind::Float;
        std::vector<Keyframe<float>> m_floatFrames;
        std::vector<Keyframe<Color>> m_colorFrames;

        float m_fraction = 0.0f;
        float m_animatedFraction = 0.0f;
        float m_animatedFloat = 0.0f;
        Color m_animatedColor{};

        long long m_elapsed = 0;
        int m_repeatIndex = 0;
        bool m_running = false;
        bool m_started = false;

        std::vector<std::pair<std::size_t, UpdateCallback>> m_updateListeners;
        std::size_t m_nextUpdateToken = 1;
    };
} // namespace gui
