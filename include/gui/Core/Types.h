#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>

#include <cstdint>
#include <cmath>
#include <string>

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
    };
} // namespace gui
