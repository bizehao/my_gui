#pragma once

// 轻量伪类 / 样式层。
//
// 目标：用一份 ControlStyle 描述控件的普通外观和不同交互状态，
// 不引入 FUI 的 Widget / Style / Renderer 体系，也不在 Control 中重复保存视觉属性。
//
// 规则：
//   * PseudoClass 是状态位标志：PointerOver / Pressed / Disabled，可组合。
//   * PseudoStyle 描述“某个状态下要覆盖哪些视觉属性”；未声明的项沿用下一层的值。
//   * ControlStyle 把四套 PseudoStyle 收在一起。
//   * 解析优先级：命中状态的样式 > Normal 样式 > 类型默认值。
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

    struct ShadowStyle
    {
        float blurRadius = 0.0f;
        float opacity = 0.22f;
        float offsetY = 4.0f;
    };

    /// 各视觉属性未在任何样式中声明时的默认值；前景色默认值由具体控件提供。
    inline constexpr Color DefaultBackgroundColor{ 0, 0, 0, 0 };
    inline constexpr Color DefaultBorderColor{ 0, 0, 0, 0 };
    inline constexpr Thickness DefaultBorderThickness{};
    inline constexpr float DefaultCornerRadius = 0.0f;
    inline constexpr float DefaultOpacity = 1.0f;
    inline constexpr bool DefaultClipToBounds = false;
    inline constexpr ShadowStyle DefaultShadow{};
    inline constexpr float DefaultBackdropBlur = 0.0f;

    /// 单个伪类状态下要覆盖的视觉属性。全部可选：未设置的项不参与覆盖。
    struct PseudoStyle
    {
        std::optional<Color> background;
        std::optional<Color> borderColor;
        std::optional<Thickness> borderThickness;
        std::optional<float> cornerRadius;
        std::optional<float> opacity;
        std::optional<bool> clipToBounds;
        std::optional<Color> foreground;
        std::optional<ShadowStyle> shadow;
        std::optional<float> backdropBlur;

        PseudoStyle &Background(Color value) { background = value; return *this; }
        PseudoStyle &BorderColor(Color value) { borderColor = value; return *this; }
        PseudoStyle &BorderThickness(Thickness value) { borderThickness = value; return *this; }
        PseudoStyle &BorderThickness(float value) { borderThickness = Thickness{ value }; return *this; }
        PseudoStyle &CornerRadius(float value) { cornerRadius = value; return *this; }
        PseudoStyle &Opacity(float value) { opacity = value; return *this; }
        PseudoStyle &ClipToBounds(bool value) { clipToBounds = value; return *this; }
        PseudoStyle &Foreground(Color value) { foreground = value; return *this; }
        PseudoStyle &Shadow(ShadowStyle value) { shadow = value; return *this; }
        PseudoStyle &Shadow(float blurRadius, float opacity = 0.22f, float offsetY = 4.0f)
        {
            shadow = ShadowStyle{ blurRadius, opacity, offsetY };
            return *this;
        }
        PseudoStyle &BackdropBlur(float value) { backdropBlur = value; return *this; }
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
