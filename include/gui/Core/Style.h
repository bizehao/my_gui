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

    /// 各视觉属性未在任何样式中声明时的默认值。
    /// 前景色属于控件自绘内容，由具体控件自己提供，不进入样式层。
    inline constexpr Color DefaultBackgroundColor{ 0, 0, 0, 0 };
    inline constexpr Color DefaultBorderColor{ 0, 0, 0, 0 };
    inline constexpr float DefaultOpacity = 1.0f;

    /// 单个伪类状态下要覆盖的视觉属性。全部可选：未设置的项不参与覆盖。
    /// 注：borderThickness、padding、margin 属于布局属性（会改变期望尺寸），
    /// 不放进伪类切换，只作为 Control 的普通成员存在。
    struct PseudoStyle
    {
        std::optional<Color> background;
        std::optional<Color> borderColor;
        std::optional<float> opacity;

        PseudoStyle &Background(Color value) { background = value; return *this; }
        PseudoStyle &BorderColor(Color value) { borderColor = value; return *this; }
        PseudoStyle &Opacity(float value) { opacity = value; return *this; }
    };

    /// 四态样式表的「批量形态」：既能给控件构造函数 / ApplyTypeDefaultStyle
    /// 一次性提供类型默认样式（写入实例默认值层），也能作为 Style() 的便捷入口。
    ///
    ///   ControlStyle s;
    ///   s.normal.Background(...);
    ///   s.pointerOver.Background(...);
    ///   control.Style(s);          // 只写非空项，其余继续跟随主题
    ///
    /// 运行时也可以直接走单项属性，它们各自是依赖属性，
    /// 用户本地值与主题默认值分层，互不影响：
    ///   control.Background(PseudoClass::PointerOver, color);
    ///
    /// borderThickness、padding、margin 属于布局属性（会改变期望尺寸），
    /// 不放进伪类切换，也不存进 ControlStyle；直接走 Control 的普通成员 setter。
    struct ControlStyle
    {
        PseudoStyle normal;
        PseudoStyle pointerOver;
        PseudoStyle pressed;
        PseudoStyle disabled;
    };
} // namespace gui
