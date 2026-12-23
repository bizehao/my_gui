#pragma once
#include "gui/Rendering/D2D.h"
#include <winrt/Windows.Foundation.Numerics.h>
#include <array>
#include "KitVS.h"
#include "KitPS.h"

namespace gui::kit
{
    using Microsoft::WRL::ComPtr;
    using namespace winrt::Windows::Foundation::Numerics;
    using winrt::check_hresult;

    struct Params
    {
        float2 extent, center, origin, inverseSize, pointer;
        float radius, dpi, blur, bend, dispersion, light;
        float4 tint;
        float hover, press, fusion, count;
        float4 peers[4];
        std::array<float,4> corners;
        float margin, thumb, enabled, hasScene;
    };
    static_assert(sizeof(Params) == 12 * 16);

    // 与同一设备上的其它透镜共享管线，延迟上下文隔离应用的 D3D 状态。
    struct Pipeline
    {
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        ComPtr<ID3D11SamplerState> sampler;
        ComPtr<ID3D11Buffer> constants;

        explicit Pipeline(ID3D11Device* device)
        {
            check_hresult(device->CreateDeferredContext(0, &context));
            check_hresult(device->CreateVertexShader(KitVS, sizeof KitVS, nullptr, &vs));
            check_hresult(device->CreatePixelShader(KitPS, sizeof KitPS, nullptr, &ps));
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = sizeof(Params);
            desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            check_hresult(device->CreateBuffer(&desc, nullptr, &constants));
            D3D11_SAMPLER_DESC filter{};
            filter.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            filter.ComparisonFunc = D3D11_COMPARISON_NEVER;
            filter.MaxLOD = D3D11_FLOAT32_MAX;
            check_hresult(device->CreateSamplerState(&filter, &sampler));
        }

        void Draw(ID3D11Texture2D* target, POINT offset, Params data, ID3D11ShaderResourceView* source)
        {
            const auto& dev = D2D::Get().Resources();
            ComPtr<ID3D11RenderTargetView> view;
            check_hresult(dev.d3dDevice->CreateRenderTargetView(target, nullptr, &view));
            D3D11_VIEWPORT viewport{float(offset.x), float(offset.y),
                data.extent.x + 2*data.margin, data.extent.y + 2*data.margin, 0, 1};
            data.center = {viewport.TopLeftX + viewport.Width * .5f, viewport.TopLeftY + viewport.Height * .5f};
            context->RSSetViewports(1, &viewport);
            context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(vs.Get(), nullptr, 0);
            context->PSSetShader(ps.Get(), nullptr, 0);
            context->PSSetSamplers(0, 1, sampler.GetAddressOf());
            context->PSSetShaderResources(0, 1, &source);
            context->UpdateSubresource(constants.Get(), 0, nullptr, &data, 0, 0);
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->Draw(3, 0);
            ComPtr<ID3D11CommandList> list;
            check_hresult(context->FinishCommandList(FALSE, &list));
            dev.d3dContext->ExecuteCommandList(list.Get(), TRUE);
        }
    };
}
