#include "gui/Controls/D3DView.h"
#include "gui/Rendering/D2D.h"

#include <d3dcompiler.h>
#include <windows.ui.composition.interop.h>

#include <algorithm>
#include <format>
#include <stdexcept>

namespace gui
{
    RegisterControl(D3DView)
    namespace
    {
        using Microsoft::WRL::ComPtr;
        using SurfaceInterop = ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop;
        // TEXCOORD0 必须先写入 o0，与用户像素着色器的第一个输入寄存器匹配。
        constexpr char VertexSource[] = R"(
            struct Output { float2 uv : TEXCOORD0; float4 pos : SV_Position; };
            Output main(uint id : SV_VertexID)
            {
                Output v;
                v.uv = float2((id << 1) & 2, id & 2);
                v.pos = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
                return v;
            }
        )";

        constexpr char Header[] = R"(cbuffer View : register(b0)
{
    float2 resolution;
    float time;
    float dpiScale;
    float2 mouse;
    float2 surfaceOffset;
    float4 parameters;
};
#line 1
)";

        struct Constants
        {
            float width, height, time, scale;
            float mouseX, mouseY, offsetX, offsetY;
            std::array<float, 4> parameters;
        };
        static_assert(sizeof(Constants) == 48);

        ComPtr<ID3DBlob> Bytecode(std::string_view source, const char* profile, std::string& diagnostics)
        {
            ComPtr<ID3DBlob> code, messages;
            const HRESULT result = ::D3DCompile(source.data(), source.size(), "D3DView.hlsl",
                nullptr, nullptr, "main", profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &messages);
            if (messages) diagnostics += static_cast<const char*>(messages->GetBufferPointer());
            winrt::check_hresult(result);
            return code;
        }

        // BeginDraw 返回的纹理属于合成器，不能跨帧持有。失败路径也必须配对 EndDraw。
        struct DrawScope
        {
            SurfaceInterop* interop;
            ~DrawScope() { if (interop) interop->EndDraw(); }
            HRESULT Finish()
            {
                auto* active = interop;
                interop = nullptr;
                return active->EndDraw();
            }
        };
    }

    struct D3DView::Pipeline
    {
        ComPtr<ID3D11DeviceContext> deferred;
        ComPtr<ID3D11VertexShader> vertex;
        ComPtr<ID3D11PixelShader> pixel;
        ComPtr<ID3D11Buffer> constants;
        ComPtr<ID3D11Buffer> extra;
        UINT extraSize = 0;

        explicit Pipeline(ID3D11Device* device)
        {
            winrt::check_hresult(device->CreateDeferredContext(0, &deferred));
            const bool sm5 = device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0;
            std::string diagnostics;
            auto vs = Bytecode(VertexSource, sm5 ? "vs_5_0" : "vs_4_0", diagnostics);
            winrt::check_hresult(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex));
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = sizeof(Constants);
            desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            winrt::check_hresult(device->CreateBuffer(&desc, nullptr, &constants));
        }

        void Compile(ID3D11Device* device, std::string_view hlsl, std::string& diagnostics)
        {
            const bool sm5 = device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0;
            std::string text(Header);
            text.append(hlsl);
            auto ps = Bytecode(text, sm5 ? "ps_5_0" : "ps_4_0", diagnostics);
            ComPtr<ID3D11PixelShader> next;
            winrt::check_hresult(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &next));
            pixel = std::move(next);
        }

        void Draw(const D2D::DeviceResources& resources, IDXGISurface* surface, const Constants& data,
            std::span<const std::byte> payload)
        {
            if (extraSize != payload.size())
            {
                ComPtr<ID3D11Buffer> next;
                if (!payload.empty())
                {
                    D3D11_BUFFER_DESC desc{};
                    desc.ByteWidth = static_cast<UINT>(payload.size());
                    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
                    winrt::check_hresult(resources.d3dDevice->CreateBuffer(&desc, nullptr, &next));
                }
                extra = std::move(next);
                extraSize = static_cast<UINT>(payload.size());
            }
            ComPtr<ID3D11Texture2D> texture;
            winrt::check_hresult(surface->QueryInterface(IID_PPV_ARGS(&texture)));
            ComPtr<ID3D11RenderTargetView> target;
            winrt::check_hresult(resources.d3dDevice->CreateRenderTargetView(texture.Get(), nullptr, &target));

            // 纹理可能是共享图集，禁止 ClearRenderTargetView 清除整张纹理。
            // 全屏三角形经裁剪后恰好覆盖本次更新矩形。
            D3D11_VIEWPORT viewport{ data.offsetX, data.offsetY, data.width, data.height, 0, 1 };
            deferred->RSSetViewports(1, &viewport);
            deferred->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
            deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            deferred->VSSetShader(vertex.Get(), nullptr, 0);
            deferred->PSSetShader(pixel.Get(), nullptr, 0);
            deferred->UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            deferred->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            if (extra)
            {
                deferred->UpdateSubresource(extra.Get(), 0, nullptr, payload.data(), 0, 0);
                deferred->PSSetConstantBuffers(1, 1, extra.GetAddressOf());
            }
            deferred->Draw(3, 0);

            // 录制时使用独立上下文，执行后恢复共享 immediate context 原来的管线状态。
            ComPtr<ID3D11CommandList> commands;
            winrt::check_hresult(deferred->FinishCommandList(FALSE, &commands));
            resources.d3dContext->ExecuteCommandList(commands.Get(), TRUE);
        }
    };

    D3DView::D3DView() = default;
    D3DView::~D3DView() = default;

    bool D3DView::Compile(std::string_view hlsl)
    {
        m_diagnostics.clear();
        try
        {
            D2D::Init();
            auto* device = D2D::Get().Resources().d3dDevice.Get();
            winrt::check_pointer(device);
            if (!m_pipeline) m_pipeline = std::make_unique<Pipeline>(device);
            m_pipeline->Compile(device, hlsl, m_diagnostics);
            m_source = hlsl;
            InvalidateRender();
            return true;
        }
        catch (const winrt::hresult_error& e)
        {
            if (m_diagnostics.empty())
                m_diagnostics = std::format("D3D11 error 0x{:08X}", static_cast<unsigned>(e.code().value));
            return false;
        }
    }

    void D3DView::Time(float seconds)
    {
        if (m_time == seconds) return;
        m_time = seconds;
        InvalidateRender();
    }

    void D3DView::Parameters(std::array<float, 4> value)
    {
        if (m_parameters == value) return;
        m_parameters = value;
        InvalidateRender();
    }

    void D3DView::PixelConstants(std::span<const std::byte> data)
    {
        if (data.size() % 16 || data.size() > D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16)
            throw std::invalid_argument("D3DView b1 requires a multiple of 16 bytes, up to 64 KiB");
        if (data.empty()) m_pixelConstants.clear();
        else m_pixelConstants.assign(data.begin(), data.end());
        InvalidateRender();
    }

    void D3DView::OnPointerMoved(PointerArgs& args)
    {
        Control::OnPointerMoved(args);
        const auto [w, h] = ContentSize();
        if (w <= 0 || h <= 0 || !HasPseudoClass(PseudoClass::PointerOver)) return;
        m_mouse = { std::clamp((args.Position.X - m_contentBounds.X) / w, 0.f, 1.f),
                    std::clamp((args.Position.Y - m_contentBounds.Y) / h, 0.f, 1.f) };
        InvalidateRender();
    }

    Size D3DView::MeasureOverride(const MeasureConstraints& constraints)
    {
        return { std::min(320.f, constraints.Available.Width), std::min(180.f, constraints.Available.Height) };
    }

    void D3DView::OnDetached()
    {
        m_surface = nullptr;
        m_pipeline.reset();
        m_renderResult = S_FALSE;
    }

    void D3DView::RenderOverride()
    {
        if (m_source.empty()) return;
        const auto size = ContentSize();
        const int w = static_cast<int>(DipToPx(size.Width, DpiScale()));
        const int h = static_cast<int>(DipToPx(size.Height, DpiScale()));
        if (w <= 0 || h <= 0) return;

        try
        {
            auto& renderer = D2D::Get();
            const auto& resources = renderer.Resources();
            if (!m_pipeline || !m_pipeline->pixel)
            {
                // 重新挂载可能换了设备。只恢复最后一次成功的程序，保留编辑器当前的诊断。
                auto* device = winrt::check_pointer(resources.d3dDevice.Get());
                auto pipeline = std::make_unique<Pipeline>(device);
                std::string messages;
                pipeline->Compile(device, m_source, messages);
                m_pipeline = std::move(pipeline);
            }
            if (!m_surface)
            {
                auto comp = m_contentVisual.Compositor();
                m_surface = renderer.CreateDrawingSurface(comp, w, h, D2D::SurfaceBackend::Direct3D11);
                if (!m_surface) winrt::throw_hresult(E_FAIL);
                auto brush = comp.CreateSurfaceBrush(m_surface);
                brush.Stretch(winrt::Windows::UI::Composition::CompositionStretch::None);
                m_contentVisual.Brush(brush);
            }
            else
            {
                auto pixels = m_surface.SizeInt32();
                if (pixels.Width != w || pixels.Height != h) m_surface.Resize({ w, h });
            }

            auto interop = m_surface.as<SurfaceInterop>();
            POINT offset{};
            ComPtr<IDXGISurface> surface;
            winrt::check_hresult(interop->BeginDraw(nullptr, IID_PPV_ARGS(&surface), &offset));
            DrawScope draw{ interop.get() };
            m_pipeline->Draw(resources, surface.Get(), { float(w), float(h), m_time, DpiScale(),
                m_mouse.X, m_mouse.Y, float(offset.x), float(offset.y), m_parameters }, m_pixelConstants);
            surface.Reset();
            winrt::check_hresult(draw.Finish());
            m_renderResult = S_OK;
            ++m_frames;
        }
        catch (const winrt::hresult_error& e)
        {
            m_renderResult = e.code();
            m_surface = nullptr;
        }
    }
}
