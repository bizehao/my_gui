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
        return static_cast<float>(std::round(dip * static_cast<double>(scale)));
    }

    /// 与 WinUI3 一致：Collapsed 不参与布局也不命中测试
    enum class Visibility
    {
        Visible,
        Collapsed,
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

    /// 水平对齐方式：控件在父容器分配的布局槽内如何水平放置
    enum class HorizontalAlignment
    {
        Left,
        Center,
        Right,
        Stretch, // 默认：填满分配的宽度
    };

    /// 垂直对齐方式：控件在父容器分配的布局槽内如何垂直放置
    enum class VerticalAlignment
    {
        Top,
        Center,
        Bottom,
        Stretch, // 默认：填满分配的高度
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
