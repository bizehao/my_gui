#pragma once

#include <array>
#include <string_view>

namespace lab
{
    // Only the entry point and the built-in uniforms are shared. Each program is editable.
    inline constexpr std::array<std::string_view, 3> Shaders{
R"(float4 main(float2 uv : TEXCOORD0) : SV_Target
{
    float2 p = (uv - .5) * resolution / resolution.y;
    float t = time * .52;
    float3 c = float3(.025, .04, .105);
    p.y += (mouse.y - .5) * .32;
    for (int i = 0; i < 7; ++i)
    {
        float s = i / 6.;
        float x = p.x * 4. + t + s * 1.8;
        float y = p.y + .16 * sin(x)
            + .07 * cos(x * 1.62 - t * 2.)
            + .04 * sin(x * 2.4 + t);
        float d = abs(y + .09 * (s - .5));
        float3 hue = .54 + .46 * cos(
            float3(1.6, 3.2, 4.7) + s * 2.
            + p.x * 2. + mouse.x * 2.);
        float glow = .007 / (.012 + d);
        c += hue * glow * glow * 2.;
        c += hue * .09 * exp(-d * 9.);
    }
    return float4(1. - exp(-c), 1.);
})",
R"(float4 main(float2 uv : TEXCOORD0) : SV_Target
{
    float2 p = (uv - .5) * resolution / resolution.y;
    p -= (mouse - .5) * .22;
    float a = atan2(p.y, p.x);
    float r = length(p);
    float t = time * .8;
    float3 color = float3(.018, .013, .045);
    for (int i = 0; i < 12; i++)
    {
        float f = i / 12.;
        float phase = f * 6.283;
        float radius = .28 + .042 * sin(a * 3. + t + phase)
            + .025 * cos(5. * a - t - phase);
        float d = abs(r - radius);
        float3 tint = .5 + .5 * cos(
            float3(.2, 2.1, 4.) + phase + a + t);
        color += tint * .0018 / (.002 + d);
    }
    return float4(color, 1.);
})",
R"(float4 main(float2 uv : TEXCOORD0) : SV_Target
{
    float2 p = (uv - .5) * resolution / resolution.y;
    float t = time * .35;
    p *= 4.;
    p += mouse * 2.;
    for (int i = 1; i < 7; ++i)
    {
        float k = float(i);
        p += .65 / k * sin(k * p.yx + t + k);
        p += .55 / k * cos(k * p.xy - t);
    }
    float v = sin(p.x + sin(p.y));
    float3 ink = float3(.025, .045, .105);
    float3 gold = float3(1., .54, .16);
    float3 c = lerp(ink, gold, smoothstep(.3, 1., v));
    c += .35 * pow(abs(cos(v * 18.)), 16.);
    return float4(c, 1.);
})"
    };
}
