#include "KitPipeline.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// 在与真实透镜相同的 D3D11 管线上绘制条纹，读取离屏结果验证光学行为。
// 只有测试进行 GPU 回读；控件渲染始终留在显存中。
bool VerifyKitPixels()
{
    using namespace gui::kit;
    const auto& dev = gui::D2D::Get().Resources();
    Pipeline pipe(dev.d3dDevice.Get());
    constexpr int width = 288, height = 128;
    using Image = std::vector<uint32_t>;
    Image stripes(width*height);
    for (int y=0; y<height; ++y)
        for (int x=0; x<width; ++x)
            stripes[y*width+x] = (x/8 + y/8)%2 ? 0xffeeeeee : 0xff252525;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> scene, target, readback;
    ComPtr<ID3D11ShaderResourceView> view;
    check_hresult(dev.d3dDevice->CreateTexture2D(&desc,nullptr,&scene));
    dev.d3dContext->UpdateSubresource(scene.Get(),0,nullptr,stripes.data(),width*4,0);
    check_hresult(dev.d3dDevice->CreateShaderResourceView(scene.Get(),nullptr,&view));
    dev.d3dContext->GenerateMips(view.Get());
    desc.MipLevels = 1;
    desc.MiscFlags = 0;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    check_hresult(dev.d3dDevice->CreateTexture2D(&desc,nullptr,&target));
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    check_hresult(dev.d3dDevice->CreateTexture2D(&desc,nullptr,&readback));
    Params p{};
    p.margin = 16;
    p.extent = {width-32.f,height-32.f};
    p.origin = {width/2.f,height/2.f};
    p.inverseSize = {1.f/width,1.f/height};
    p.radius = 36;
    p.hasScene = p.dpi = p.enabled = 1;
    auto render = [&] {
        pipe.Draw(target.Get(),{},p,view.Get());
        dev.d3dContext->CopyResource(readback.Get(),target.Get());
        Image pixels(width*height);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(dev.d3dContext->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped));
        for (int row=0; row<height; ++row)
            std::memcpy(pixels.data()+row*width,static_cast<const char*>(mapped.pData)+row*mapped.RowPitch,width*4);
        dev.d3dContext->Unmap(readback.Get(),0);
        return pixels;
    };

    auto flat = render();
    p.bend = .85f;
    auto bent = render();
    p.dispersion = .7f;
    auto color = render();
    p.light = 1;
    auto lit = render();
    p.blur = 9;
    auto frost = render();
    const int center = width*(height/2)+width/2;
    auto fringe = [](uint32_t pixel) { return std::abs(int(pixel&255)-int((pixel>>16)&255)) > 12; };
    if (flat[0] != 0 || flat[center] != bent[center] || flat == bent || lit == color ||
        std::any_of(bent.begin(),bent.end(),fringe) || std::count_if(color.begin(),color.end(),fringe) < 100 ||
        std::abs(int(frost[center]&255)-int(lit[center]&255)) < 40)
    {
        std::fputs("Unexpected Kit refraction, dispersion, lighting or blur output\n",stderr);
        return false;
    }
    p.count = 1;
    p.fusion = 16;
    p.peers[0] = {262,0,128,48};
    p.corners[0] = 36;
    auto joined = render();
    const int gap = width*(height/2)+width-14;
    return (joined[gap]>>24) > 200 && (frost[gap]>>24) < 100;
}
