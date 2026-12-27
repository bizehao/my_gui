#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>

#include <cstdint>
#include <cassert>
#include <cmath>
#include <string>
#include <unordered_map>
#include <variant>

namespace gui
{
    using winrt::Windows::Foundation::Point;
    using winrt::Windows::Foundation::Rect;
    using winrt::Windows::Foundation::Size;
    using winrt::Windows::UI::Color;

    /// DIP → 物理像素。布局统一 DIP，视觉树统一物理像素、根视觉不缩放；
    /// 取整让视觉落在整数像素上，合成器对 surface 才是 1:1 采样，文字不会被二次插值。
    inline float DipToPx(double dip, float scale) noexcept
    {
        return std::roundf(dip * static_cast<double>(scale));
    }

    /// 与 WinUI3 一致：Collapsed 不参与布局也不命中测试
    enum class Visibility
    {
        Visible,
        Collapsed,
    };

    /// 主轴方向（flex 容器）
    enum class FlexDirection
    {
        Row,
        Column,
        RowReverse,
        ColumnReverse,
    };

    /// 堆叠方向（DSL 的 Stack_ 使用，映射到 FlexDirection）
    enum class Orientation
    {
        Horizontal,
        Vertical,
    };

    /// 换行策略
    enum class FlexWrap
    {
        NoWrap,
        Wrap,
        WrapReverse,
    };

    /// 主轴剩余空间的分配方式
    enum class FlexJustify
    {
        Start,
        End,
        Center,
        SpaceBetween,
        SpaceAround,
        SpaceEvenly,
    };

    /// 交叉轴对齐方式（AlignItems / AlignContent / 子元素 AlignSelf 共用）
    enum class FlexAlign
    {
        Auto,         ///< 仅 AlignSelf 有意义：交由容器 AlignItems 决定
        Start,
        End,
        Center,
        Stretch,
        Baseline,
        SpaceBetween, ///< 仅 AlignContent 有意义
        SpaceAround,  ///< 仅 AlignContent 有意义
        SpaceEvenly,  ///< 仅 AlignContent 有意义
    };

    /// 溢出处理（对应 RN / Yoga 的 overflow）。
    /// Hidden / Scroll 同时会打开视觉裁剪；Scroll 额外告诉 Yoga 该节点是滚动容器。
    enum class Overflow
    {
        Visible,
        Hidden,
        Scroll,
    };

    /// 盒模型尺寸计算方式（对应 CSS box-sizing）
    enum class BoxSizing
    {
        BorderBox,  ///< width/height 含 padding + border（Yoga 默认）
        ContentBox, ///< width/height 只含内容，padding/border 额外增加
    };

    /// 显示方式（对应 Yoga display），由 Visibility 派生
    enum class DisplayMode
    {
        Flex, ///< 正常生成盒子（默认）
        None, ///< 不参与布局也不显示
    };

    /// 定位方式（对应 RN / Yoga 的 position）
    enum class PositionType
    {
        Relative, ///< 参与流式布局，top/left 等仅作相对偏移（默认）
        Absolute, ///< 脱离流式布局，按 top/right/bottom/left 相对父内容区定位
        Static,   ///< 不参与定位（Yoga 语义）
    };

    /// 滚动方向模式（对齐 WinUI3 ScrollView 的 ScrollMode）
    enum class ScrollMode
    {
        Enabled,   ///< 允许滚动
        Disabled,  ///< 不滚动，内容按视口排布
        Auto,      ///< 内容超出视口时才滚动（当前与 Enabled 行为一致）
    };

    /// 滚动条可见性（对齐 WinUI3 ScrollView 的 ScrollBarVisibility）
    enum class ScrollBarVisibility
    {
        Auto,      ///< 内容超出视口时显示
        Visible,   ///< 始终显示
        Hidden,    ///< 可滚动但不显示滚动条
        Disabled,  ///< 该方向不滚动，也不显示
    };

    /// 字重，数值与 DWRITE_FONT_WEIGHT 一致（可直接 static_cast）
    enum class FontWeight
    {
        Thin = 100,
        ExtraLight = 200,
        Light = 300,
        SemiLight = 350,
        Normal = 400,
        Medium = 500,
        SemiBold = 600,
        Bold = 700,
        ExtraBold = 800,
        Black = 900,
    };

    /// 内边距 外边距 边框厚度
    struct Thickness
    {
        constexpr Thickness() = default;
        constexpr Thickness(float v) : Left{ v }, Top{ v }, Right{ v }, Bottom{ v } {}
        constexpr Thickness(float lr, float tb) : Left{ lr }, Top{ tb }, Right{ lr }, Bottom{ tb } {}
        constexpr Thickness(float l, float t, float r, float b) : Left{ l }, Top{ t }, Right{ r }, Bottom{ b } {}
        float Top = 0.0f;
        float Left = 0.0f;
        float Bottom = 0.0f;
        float Right = 0.0f;
    };

    constexpr bool operator==(const Thickness &a, const Thickness &b) noexcept
    {
        return a.Left == b.Left && a.Top == b.Top && a.Right == b.Right && a.Bottom == b.Bottom;
    }
    constexpr bool operator!=(const Thickness &a, const Thickness &b) noexcept
    {
        return !(a == b);
    }

    /// 滚轮事件参数。Position 是相对当前控件的本地坐标；Delta 以 120 为一格
    struct PointerWheelArgs
    {
        Point Position{};
        Point PositionInRoot{};
        int Delta = 0;
        /// 置为 true 表示事件已被处理
        bool Handled = false;
    };

    /// 指针事件参数。Position 是相对当前控件的本地坐标
    struct PointerArgs
    {
        Point Position{};
        Point PositionInRoot{};
        uint32_t PointerId = 0;
        bool IsLeftButtonPressed = false;
        bool IsRightButtonPressed = false;
        /// 置为 true 表示事件已被处理
        bool Handled = false;
        /// 宿主丢失捕获时补发的释放事件，位置不代表用户松开的位置。
        bool IsCanceled = false;
    };

    struct LengthValue
    {
        enum class Unit
        {
            Point,   ///< 数值（DIP）
            Percent, ///< 百分比（0..100，相对父内容区）
        };

        static constexpr LengthValue Point(float value) noexcept { return LengthValue{ Unit::Point, value }; }

        static LengthValue Percent(float value) noexcept
        {
            assert(value >= 0.0f && value <= 100.0f);
            return LengthValue{ Unit::Percent, value };
        }

        Unit Type() const noexcept { return m_type; }
        float Value() const noexcept { return m_value; }

        bool IsPercent() const noexcept { return m_type == Unit::Percent; }

        constexpr bool operator==(const LengthValue& other) const noexcept
        {
            return m_type == other.m_type && m_value == other.m_value;
        }

    private:
        constexpr LengthValue(Unit type, float value) noexcept : m_type{ type }, m_value{ value } {}

        Unit m_type;
        float m_value;
    };

    /// 尺寸值：Auto / 像素 / 百分比（0..100）三态，对应 RN 的 width: auto | 100 | '50%'
    struct DimensionValue
    {
        enum class Unit
        {
            Auto,    ///< 由内容或父容器决定
            Point,   ///< 数值（DIP）
            Percent, ///< 百分比（0..100，相对父内容区）
        };

        // 从 LengthValue 隐式/显式转换，让 padding 直接吃 DimensionValue 的 Point/Percent
        DimensionValue(LengthValue l)
            : m_type(l.Type() == LengthValue::Unit::Percent ? Unit::Percent : Unit::Point)
            , m_value(l.Value())
        {
        }

        static constexpr DimensionValue Auto() noexcept { return DimensionValue{ Unit::Auto, 0.0f }; }

        static constexpr DimensionValue Point(float value) noexcept { return DimensionValue{ Unit::Point, value }; }

        static DimensionValue Percent(float value) noexcept
        {
            assert(value >= 0.0f && value <= 100.0f);
            return DimensionValue{ Unit::Percent, value };
        }

        Unit Type() const noexcept { return m_type; }
        float Value() const noexcept { return m_value; }

        bool IsAuto() const noexcept { return m_type == Unit::Auto; }
        bool IsPercent() const noexcept { return m_type == Unit::Percent; }

        constexpr bool operator==(const DimensionValue &other) const noexcept
        {
            return m_type == other.m_type && m_value == other.m_value;
        }

    private:
        constexpr DimensionValue(Unit type, float value) noexcept : m_type{ type }, m_value{ value } {}

        Unit m_type;
        float m_value;
    };

    /// 盒模型四边
    enum class Edge
    {
        Left,
        Top,
        Right,
        Bottom,
    };

    /// 四边尺寸值（每边都是 Auto / 像素 / 百分比三态）
    struct LengthThickness
    {
        constexpr LengthThickness(LengthValue left, LengthValue top, LengthValue right, LengthValue bottom)
            :m_left{ left }, m_top{ top }, m_right{ right }, m_bottom{ bottom }
        {
        }

        constexpr LengthValue& operator[](Edge edge) noexcept
        {
            switch (edge)
            {
            case Edge::Top:    return m_top;
            case Edge::Right:  return m_right;
            case Edge::Bottom: return m_bottom;
            case Edge::Left:
            default:           return m_left;
            }
        }

        constexpr const LengthValue& operator[](Edge edge) const noexcept
        {
            switch (edge)
            {
            case Edge::Top:    return m_top;
            case Edge::Right:  return m_right;
            case Edge::Bottom: return m_bottom;
            case Edge::Left:
            default:           return m_left;
            }
        }

        constexpr bool operator==(const LengthThickness& other) const noexcept
        {
            return m_left == other.m_left && m_top == other.m_top && m_right == other.m_right && m_bottom == other.m_bottom;
        }
        constexpr bool operator!=(const LengthThickness& other) const noexcept { return !(*this == other); }

        /// 四边取同一个值
        static constexpr LengthThickness All(LengthValue value) noexcept
        {
            return LengthThickness{ value, value, value, value };
        }

    private:
        LengthValue m_left;
        LengthValue m_top;
        LengthValue m_right;
        LengthValue m_bottom;
    };

    /// 四边尺寸值（每边都是 Auto / 像素 / 百分比三态）
    struct DimensionThickness
    {
        constexpr DimensionThickness(DimensionValue left, DimensionValue top, DimensionValue right, DimensionValue bottom)
            :m_left{ left }, m_top{ top }, m_right{ right }, m_bottom{ bottom }
        {
        }

        constexpr DimensionValue& operator[](Edge edge) noexcept
        {
            switch (edge)
            {
            case Edge::Top:    return m_top;
            case Edge::Right:  return m_right;
            case Edge::Bottom: return m_bottom;
            case Edge::Left:
            default:           return m_left;
            }
        }

        constexpr const DimensionValue& operator[](Edge edge) const noexcept
        {
            switch (edge)
            {
            case Edge::Top:    return m_top;
            case Edge::Right:  return m_right;
            case Edge::Bottom: return m_bottom;
            case Edge::Left:
            default:           return m_left;
            }
        }

        /// 四边取同一个值
        static constexpr DimensionThickness All(DimensionValue value) noexcept
        {
            return DimensionThickness{ value, value, value, value };
        }
        
        constexpr bool operator==(const DimensionThickness& other) const noexcept
        {
            return m_left == other.m_left && m_top == other.m_top && m_right == other.m_right && m_bottom == other.m_bottom;
        }
        constexpr bool operator!=(const DimensionThickness& other) const noexcept { return !(*this == other); }

    private:
        DimensionValue m_left;
        DimensionValue m_top;
        DimensionValue m_right;
        DimensionValue m_bottom;
    };

    

    /// 控件与 Fluent 共用的资源值和字典：
    ///   float             —— <Double> / <Float>，纯数值
    ///   LengthValue       —— <LengthValue>，数值或百分比
    ///   DimensionValue    —— <DimensionValue>，数值 / 百分比 / Auto
    ///   Thickness         —— <Thickness>，四边纯数值
    ///   LengthThickness   —— <LengthThickness>，四边 LengthValue
    ///   DimensionThickness—— <DimensionThickness>，四边 DimensionValue
    /// 主题字典以任意主题名索引，Default 表示回退字典。
    using ResourceValue = std::variant<Color, float, std::wstring,
        LengthValue, DimensionValue, Thickness, LengthThickness, DimensionThickness>;
    using ResourceMap = std::unordered_map<std::wstring, ResourceValue>;
    using ThemeDictionaryMap = std::unordered_map<std::wstring, ResourceMap>;

} // namespace gui
