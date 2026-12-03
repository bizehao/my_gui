#pragma once

#include "gui/Core/Control.h"

#include <chrono>
#include <optional>

namespace gui
{
    /// 附加属性：悬停弹簧缩放（Hover Animation）。
    ///
    /// 与 Control 解耦：Control 不引用本类，也不持有它的状态；
    /// 本类通过 Control::SetPseudoClassObserver 这个通用观察者接口监听 PointerOver，
    /// 配置参数保存在内部侧表里。用法：
    ///
    ///   HoverAnimation::Set(button, HoverAnimation::Settings{ .scale = 1.04f });
    ///   HoverAnimation::SetScale(button, 1.04f);   // 只改缩放的语法糖
    ///   HoverAnimation::Get(button);               // std::optional<Settings>
    ///   HoverAnimation::Clear(button);
    ///
    /// DSL 里的 .HoverScale(f) 等价于 SetScale。
    /// 动画只改合成层 Scale，不触发 D2D 重绘。
    struct HoverAnimation
    {
        /// 可调参数（弹簧模型）
        struct Settings
        {
            float scale = 1.03f;                    ///< 悬停时的目标缩放
            float dampingRatio = 0.6f;              ///< 弹簧阻尼比，越小回弹越明显
            std::chrono::milliseconds period{ 60 }; ///< 弹簧周期
        };

        /// 设置附加属性；scale <= 0 或 == 1 视为关闭（等同 Clear）
        static void Set(Control &control, const Settings &settings);

        /// 只设置缩放系数的语法糖
        static void SetScale(Control &control, float scale);

        /// 读取当前设置；未设置返回 nullopt
        static std::optional<Settings> Get(const Control &control);

        /// 移除附加属性，并立即把缩放复位到 1
        static void Clear(Control &control);

    private:
        /// 伪类变化回调（注册到 Control 观察者槽位）
        static void HandlePseudoClassChanged(Control &control, PseudoClass value, bool on);
        /// 把视觉弹簧缩放到 scale
        static void Animate(Control &control, float scale, const Settings &settings);
    };
} // namespace gui
