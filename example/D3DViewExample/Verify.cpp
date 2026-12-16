#include "Shaders.h"
#include <gui/Controls/D3DView.h>
#include <gui/Core/Window.h>
#include <gui/Rendering/D2D.h>

#include <windows.ui.composition.interop.h>
#include <cstdio>
#include <stdexcept>

namespace
{
    namespace comp = winrt::Windows::UI::Composition;

    // Read the committed Composition surface, not a second render to a test texture.
    uint32_t ReadPixel(gui::D3DView& view, int x, int y)
    {
        auto sprite = view.GetVisual().as<comp::SpriteVisual>();
        auto surface = sprite.Brush().as<comp::CompositionSurfaceBrush>().Surface();
        auto interop = surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop2>();
        auto& gpu = gui::D2D::Get().Resources();

        D3D11_TEXTURE2D_DESC desc{};
        const auto size = surface.as<comp::CompositionDrawingSurface>().SizeInt32();
        desc.Width = size.Width;
        desc.Height = size.Height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        winrt::check_hresult(gpu.d3dDevice->CreateTexture2D(&desc, nullptr, &texture));
        if (x < 0 || y < 0 || x >= size.Width || y >= size.Height) winrt::throw_hresult(E_BOUNDS);
        winrt::check_hresult(interop->CopySurface(texture.Get(), 0, 0, nullptr));
        D3D11_MAPPED_SUBRESOURCE mapped{};
        winrt::check_hresult(gpu.d3dContext->Map(texture.Get(), 0, D3D11_MAP_READ, 0, &mapped));
        auto row = static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch;
        const auto color = reinterpret_cast<const uint32_t*>(row)[x];
        gpu.d3dContext->Unmap(texture.Get(), 0);
        return color;
    }
}

int Verify(gui::Window& window)
{
    auto view = std::make_shared<gui::D3DView>();
    auto paint = [&] { ::SendMessageW(window.Handle(), WM_PAINT, 0, 0); };
    auto& root = *window.RootPanel();
    view->FlexGrow(1);
    root.AddChild(view);
    if (!view->Compile("float4 main(float2 uv:TEXCOORD0):SV_Target { return float4(1,0,0,1); }"))
    {
        std::fprintf(stderr, "%s\n", view->Diagnostics().c_str());
        return 1;
    }
    paint();
    if (view->RenderResult() != S_OK)
    {
        std::fprintf(stderr, "D3D11 render failed: 0x%08lX\n", view->RenderResult());
        return 2;
    }
    try
    {
        if (ReadPixel(*view, 0, 0) != 0xFFFF0000) return 3;
        const auto frames = view->FrameCount();
        paint();
        if (view->FrameCount() != frames) return 4;
        if (view->Compile("broken shader") || view->Diagnostics().empty()) return 5;
        view->Time(.5f);
        paint();
        if (view->FrameCount() != frames + 1 || ReadPixel(*view, 10, 10) != 0xFFFF0000) return 6;
        if (!view->Compile(R"(
            float4 main(float2 uv : TEXCOORD0, float4 pos:SV_Position) : SV_Target {
                float2 local = (pos.xy - surfaceOffset) / resolution;
                if (any(abs(local - uv) > .001)) return 0;
                return float4(uv.x > .5, parameters.x, time * 2, 1);
            })")) return 7;
        view->Parameters({ 1, 0, 0, 0 });
        window.SetSize(910, 560);
        paint();
        auto px = view->GetVisual().Size();
        const auto first = ReadPixel(*view, 0, 0);
        const auto last = ReadPixel(*view, int(px.x) - 1, int(px.y) - 1);
        if (first != 0xFF00FFFF || last != 0xFFFFFFFF)
        {
            std::fprintf(stderr, "Corners %08X %08X size %.0f %.0f status %08lX\n",
                first, last, px.x, px.y, view->RenderResult());
            return 8;
        }
        root.RemoveChild(view.get());
        root.AddChild(view);
        paint();
        if (ReadPixel(*view, 1, 1) != 0xFF00FFFF) return 9;
        const auto inset = gui::LengthValue::Point(16);
        view->Padding({ inset, inset, inset, inset });
        if (!view->Compile(R"(
            float4 main(float2 uv : TEXCOORD0) : SV_Target {
                return float4(mouse.x < .35, mouse.y > .65, dpiScale > 0, 1);
            })")) return 13;
        paint();
        const auto content = view->ContentSize();
        const auto point = view->PointToRoot({ 16 + content.Width * .25f, 16 + content.Height * .75f });
        const double scale = window.GetScale();
        ::SendMessageW(window.Handle(), WM_MOUSEMOVE, 0,
            MAKELPARAM(std::lround(point.X * scale), std::lround(point.Y * scale)));
        auto* context = gui::D2D::Get().Resources().d3dContext.Get();
        D3D11_PRIMITIVE_TOPOLOGY previous{}, restored{};
        context->IAGetPrimitiveTopology(&previous);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        paint();
        context->IAGetPrimitiveTopology(&restored);
        context->IASetPrimitiveTopology(previous);
        if (restored != D3D11_PRIMITIVE_TOPOLOGY_LINELIST ||
            view->GetVisual().Size().x >= px.x || ReadPixel(*view, 3, 3) != 0xFFFFFFFF) return 14;
        for (auto program : lab::Shaders)
        {
            if (!view->Compile(program))
            {
                std::fprintf(stderr, "%s\n", view->Diagnostics().c_str());
                return 11;
            }
            paint();
            if (view->RenderResult() != S_OK || ReadPixel(*view, 100, 100) == ReadPixel(*view, 310, 260))
                return 12;
        }
        if (!view->Compile(R"(
            cbuffer Data : register(b1) { float4 colors[2]; };
            float4 main(float2 uv : TEXCOORD0) : SV_Target { return colors[1]; }
        )")) return 15;
        std::array<float, 8> colors{ 0,0,0,0, 1,0,0,1 };
        auto bytes = std::as_bytes(std::span(colors));
        view->PixelConstants(bytes);
        colors[4] = 0;
        colors[6] = 1;
        paint();
        if (ReadPixel(*view, 0, 0) != 0xFFFF0000) return 16;
        view->PixelConstants(bytes);
        paint();
        if (ReadPixel(*view, 0, 0) != 0xFF0000FF) return 17;
        try { view->PixelConstants(bytes.first(15)); return 18; }
        catch (const std::invalid_argument&) {}
        view->PixelConstants({});
        paint();
        if (ReadPixel(*view, 0, 0) != 0) return 19;
    }
    catch (const winrt::hresult_error& e)
    {
        std::fprintf(stderr, "Composition readback: 0x%08X\n", unsigned(e.code().value));
        return 10;
    }
    return 0;
}
