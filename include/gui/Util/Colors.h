#pragma once

#include "gui/Core/Types.h"

#include <cstdint>
#include <string>
#include <d2d1.h>

namespace gui
{
    /// Color 工具集（header-only，全部 static）。
    ///
    /// gui::Color 就是 winrt::Windows::UI::Color（字段 A/R/G/B，uint8_t）。
    /// 本类提供：
    ///   * 构造：FromArgb / FromHex / FromRgbFloat
    ///   * 预设：Black / White / Transparent / Red / Green / Blue ...
    ///   * 运算：Lerp / WithAlpha / Lighten / Darken
    ///   * 转换：ToHex / FromHex
    class Colors
    {
    public:
        //==================== 构造 ====================

        /// 四通道 uint8_t（0-255）构造。A=255 不透明
        static constexpr Color FromArgb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept
        {
            return Color{ a, r, g, b };
        }

        /// 三通道 uint8_t，默认 alpha = 255
        static constexpr Color FromRgb(uint8_t r, uint8_t g, uint8_t b) noexcept
        {
            return Color{ 0xFF, r, g, b };
        }

        /// 从 0xAARRGGBB 整数构造。例：FromArgb(0xFF464646)
        static constexpr Color FromArgb(uint32_t argb) noexcept
        {
            return Color{
                static_cast<uint8_t>((argb >> 24) & 0xFFu),
                static_cast<uint8_t>((argb >> 16) & 0xFFu),
                static_cast<uint8_t>((argb >> 8) & 0xFFu),
                static_cast<uint8_t>(argb & 0xFFu)
            };
        }

        /// 从 RGB 整数构造（默认 alpha = 255）。例：FromRgb(0x464646)
        static constexpr Color FromRgb(uint32_t rgb) noexcept
        {
            return FromArgb(0xFF000000u | (rgb & 0x00FFFFFFu));
        }

        /// 字符串 "#AARRGGBB" 或 "#RRGGBB"（缺前缀也行）。解析失败返回透明
        static Color FromHex(const std::wstring &hex)
        {
            if (hex.empty()) return Color{ 0, 0, 0, 0 };

            size_t i = 0;
            if (hex[0] == L'#') i = 1;

            // 允许位数少的情况：补 0
            uint32_t raw = 0;
            for (; i < hex.size(); ++i)
            {
                wchar_t c = hex[i];
                raw <<= 4;
                if (c >= L'0' && c <= L'9')       raw |= static_cast<uint32_t>(c - L'0');
                else if (c >= L'a' && c <= L'f')  raw |= static_cast<uint32_t>(c - L'a' + 10);
                else if (c >= L'A' && c <= L'F')  raw |= static_cast<uint32_t>(c - L'A' + 10);
                else return Color{ 0, 0, 0, 0 };  // 非法字符
            }

            // 位数归一：#RGB / #ARGB → #AARRGGBB（每个分量重复一次）
            const size_t digits = hex.size() - (hex[0] == L'#');
            switch (digits)
            {
            case 3:
            case 4:
            {
                uint32_t expanded = 0;
                for (size_t remaining = digits; remaining > 0; --remaining)
                {
                    const uint32_t nibble = (raw >> ((remaining - 1) * 4)) & 0xFu;
                    expanded = (expanded << 8) | (nibble << 4) | nibble;
                }
                raw = expanded;
                if (digits == 3) raw |= 0xFF000000u;
                break;
            }
            case 6: // RRGGBB
                raw |= 0xFF000000u;
                break;
            case 8: // AARRGGBB — 原样
                break;
            default:
                return Color{ 0, 0, 0, 0 };
            }

            return FromArgb(raw);
        }

        //==================== 预设 ====================

        static constexpr Color Black()       noexcept { return FromRgb(0x00, 0x00, 0x00); }
        static constexpr Color White()       noexcept { return FromRgb(0xFF, 0xFF, 0xFF); }
        static constexpr Color Transparent() noexcept { return FromArgb(0x00, 0x00, 0x00, 0x00); }

        static constexpr Color Red()         noexcept { return FromRgb(0xFF, 0x00, 0x00); }
        static constexpr Color Green()       noexcept { return FromRgb(0x00, 0xFF, 0x00); }
        static constexpr Color Blue()        noexcept { return FromRgb(0x00, 0x00, 0xFF); }
        static constexpr Color Yellow()      noexcept { return FromRgb(0xFF, 0xFF, 0x00); }
        static constexpr Color Cyan()        noexcept { return FromRgb(0x00, 0xFF, 0xFF); }
        static constexpr Color Magenta()     noexcept { return FromRgb(0xFF, 0x00, 0xFF); }

        static constexpr Color Gray()        noexcept { return FromRgb(0x80, 0x80, 0x80); }
        static constexpr Color DarkGray()    noexcept { return FromRgb(0x40, 0x40, 0x40); }
        static constexpr Color LightGray()   noexcept { return FromRgb(0xC0, 0xC0, 0xC0); }

        //==================== 运算 ====================

        /// 两色线性插值，t ∈ [0,1]。超出范围会被钳制
        static constexpr Color Lerp(Color a, Color b, float t) noexcept
        {
            if (t <= 0.0f) return a;
            if (t >= 1.0f) return b;

            const float inv = 1.0f - t;
            return Color{
                LerpU8(a.A, b.A, t, inv),
                LerpU8(a.R, b.R, t, inv),
                LerpU8(a.G, b.G, t, inv),
                LerpU8(a.B, b.B, t, inv)
            };
        }

        /// 替换 alpha 通道
        static constexpr Color WithAlpha(Color c, uint8_t alpha) noexcept
        {
            return Color{ alpha, c.R, c.G, c.B };
        }

        /// 按系数乘 alpha（0.0 ~ 1.0）
        static constexpr Color WithAlpha(Color c, float alphaMul) noexcept
        {
            if (alphaMul <= 0.0f)  return Color{ 0, c.R, c.G, c.B };
            if (alphaMul >= 1.0f)  return c;
            const uint8_t a = static_cast<uint8_t>(static_cast<float>(c.A) * alphaMul + 0.5f);
            return Color{ a, c.R, c.G, c.B };
        }

        /// 变亮：0.0 = 原色，1.0 = White
        static constexpr Color Lighten(Color c, float amount) noexcept
        {
            return Lerp(c, White(), amount);
        }

        /// 变暗：0.0 = 原色，1.0 = Black
        static constexpr Color Darken(Color c, float amount) noexcept
        {
            return Lerp(c, Black(), amount);
        }

        //==================== 转换 ====================

        /// 输出 "#AARRGGBB" 形式的十六进制字符串
        static std::wstring ToHex(Color c)
        {
            wchar_t buf[10];
            swprintf_s(buf, L"#%02X%02X%02X%02X", c.A, c.R, c.G, c.B);
            return buf;
        }


        static D2D1_COLOR_F ToD2DColor(Color c)
        {
            return D2D1::ColorF(c.R / 255.f, c.G / 255.f, c.B / 255.f, c.A / 255.f);
        }

    private:
        static constexpr uint8_t LerpU8(uint8_t a, uint8_t b, float t, float inv) noexcept
        {
            const float v = static_cast<float>(a) * inv + static_cast<float>(b) * t;
            return static_cast<uint8_t>(v + 0.5f);
        }
    };
} // namespace gui
