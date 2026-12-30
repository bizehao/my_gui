#pragma once

#include "gui/Core/Control.h"

#include <array>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace gui
{
    /// 在 CompositionDrawingSurface 上用 D3D11 绘制全屏三角形。
    /// UI 线程调用。像素着色器入口为 float4 main(float2 uv : TEXCOORD0) : SV_Target。
    /// b0 由控件提供：float2 resolution; float time; float dpiScale;
    /// float2 mouse; float2 surfaceOffset; float4 parameters;
    /// uv 和 mouse 原点在左上角。输出 BGRA8 表面所需的预乘 alpha 颜色。
    class D3DView final : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        D3DView();
        ~D3DView() override;

        /// 同步编译并替换像素着色器。失败时保留上次成功的程序，诊断信息可从 Diagnostics 读取。
        bool Compile(std::string_view hlsl);
        const std::string& Diagnostics() const noexcept { return m_diagnostics; }
        HRESULT RenderResult() const noexcept { return m_renderResult; }
        uint64_t FrameCount() const noexcept { return m_frames; }

        /// 按需重绘，时间由调用方驱动（秒）。参数变化不会重新编译或触发布局。
        void Time(float seconds);
        float Time() const noexcept { return m_time; }
        void Parameters(std::array<float, 4> value);
        const std::array<float, 4>& Parameters() const noexcept { return m_parameters; }

        /// 可选的像素着色器常量缓冲区 b1。复制数据，字节数须为 16 的倍数且不超过 64 KiB。
        /// HLSL 中自行声明 cbuffer，传空 span 解除绑定。
        void PixelConstants(std::span<const std::byte> data);

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;
        void OnDetached() override;
        void OnPointerMoved(PointerArgs& args) override;

    private:
        struct Pipeline;
        std::unique_ptr<Pipeline> m_pipeline;
        std::string m_source;
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        std::string m_diagnostics;
        HRESULT m_renderResult = S_FALSE;
        uint64_t m_frames = 0;
        float m_time = 0;
        Point m_mouse{ .5f, .5f };
        std::array<float, 4> m_parameters{};
        std::vector<std::byte> m_pixelConstants;
    };
}
