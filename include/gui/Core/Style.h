#pragma once

// 轻量伪类 / 样式层。
//
// 目标：在现有 Control 的视觉属性之上，用最少的机制描述“不同交互状态下用哪套颜色”，
// 不引入 FUI 的 Widget / Style / Renderer 体系，也不替换 Control 现有的属性接口。
//
// 规则：
//   * PseudoClass 是状态位标志：PointerOver / Pressed / Disabled，可组合。
//   * PseudoStyle 描述“某个状态下要覆盖哪些视觉属性”；未声明的项沿用下一层的值。
//   * ControlStyle 把四套 PseudoStyle 收在一起。
//   * 解析优先级：显式调用 Background()/BorderColor()/... > 命中状态的样式 >
//     Normal 样式 > 应用样式时的基线值。
//   * Disabled > Pressed > PointerOver > Normal。

#include "gui/Core/Types.h"

#include <cstdint>
#include <optional>

namespace gui
{
    /// 伪类状态位标志
    enum class PseudoClass : uint32_t
    {
        None = 0,
        PointerOver = 1u << 0,
        Pressed = 1u << 1,
        Disabled = 1u << 2,
    };

    constexpr PseudoClass operator|(PseudoClass a, PseudoClass b) noexcept
    {
        return static_cast<PseudoClass>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }

    constexpr PseudoClass operator&(PseudoClass a, PseudoClass b) noexcept
    {
        return static_cast<PseudoClass>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
    }

    constexpr PseudoClass operator~(PseudoClass a) noexcept
    {
        return static_cast<PseudoClass>(~static_cast<uint32_t>(a));
    }

    constexpr PseudoClass &operator|=(PseudoClass &a, PseudoClass b) noexcept
    {
        return a = (a | b);
    }

    constexpr PseudoClass &operator&=(PseudoClass &a, PseudoClass b) noexcept
    {
        return a = (a & b);
    }

    /// set 是否包含 value（value 为 None 时返回 false）
    constexpr bool PseudoClassContains(PseudoClass set, PseudoClass value) noexcept
    {
        const uint32_t v = static_cast<uint32_t>(value);
        return v != 0 && (static_cast<uint32_t>(set) & v) == v;
    }

    /// 单个伪类状态下要覆盖的视觉属性。全部可选：未设置的项不参与覆盖。
    struct PseudoStyle
    {
        std::optional<Color> background;
        std::optional<Color> borderColor;
        std::optional<Thickness> borderThickness;
        std::optional<float> cornerRadius;
        std::optional<float> opacity;
        std::optional<Color> foreground;

        PseudoStyle &Background(Color value) { background = value; return *this; }
        PseudoStyle &BorderColor(Color value) { borderColor = value; return *this; }
        PseudoStyle &BorderThickness(Thickness value) { borderThickness = value; return *this; }
        PseudoStyle &BorderThickness(float value) { borderThickness = Thickness{ value }; return *this; }
        PseudoStyle &CornerRadius(float value) { cornerRadius = value; return *this; }
        PseudoStyle &Opacity(float value) { opacity = value; return *this; }
        PseudoStyle &Foreground(Color value) { foreground = value; return *this; }
    };

    /// 四态样式表。
    ///
    ///   ControlStyle s;
    ///   s.normal.Background(...).Foreground(...);
    ///   s.pointerOver.Background(...);
    ///   control.Style(s);
    struct ControlStyle
    {
        PseudoStyle normal;
        PseudoStyle pointerOver;
        PseudoStyle pressed;
        PseudoStyle disabled;
    };
} // namespace gui
