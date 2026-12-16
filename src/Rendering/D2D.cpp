#include "gui/Rendering/D2D.h"
#include "gui/Util/Util.h"
#include <wincodec.h>
#include <winrt/base.h>
#include <windows.ui.composition.interop.h>
#include <winrt/windows.ui.composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <iostream>
#include <algorithm>
#include <cmath>
#include "gui/Core/Types.h"

namespace gui {

    using namespace Microsoft::WRL;
    using namespace winrt::Windows::UI;
    using namespace winrt::Windows::UI::Composition;

    static std::unique_ptr<D2D> d2d;
    std::vector<std::wstring> D2D::fontNames;

    D2D::D2D()
    {
        InitDevice();
        InitFont();
        LoadFonts();
    }
    D2D::~D2D()
    {
    }
    void D2D::Init()
    {
        if (!d2d) d2d.reset(new D2D());
    }

    D2D& D2D::Get() noexcept
    {
        assert(d2d);
        return *d2d;
    }


    void D2D::Dispose()
    {
        d2d.reset();
    }

    //====================================================================
    // 设备资源
    //====================================================================

    void D2D::InitDevice()
    {
        D3D_FEATURE_LEVEL levels[]{ D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_10_1 };
        auto count = std::size(levels);
        // 顺带拿到 immediate context，与 FUI 的 DeviceResources 一致，
        // 方便以后在整帧渲染里直接提交 GPU 命令
        auto hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, count, D3D11_SDK_VERSION,
            m_devices.d3dDevice.ReleaseAndGetAddressOf(), nullptr,
            m_devices.d3dContext.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"D3D11CreateDevice，error");
            return;
        }
        D2D1_FACTORY_OPTIONS options{};
        hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_ID2D1Factory1, &options,
            reinterpret_cast<void**>(m_devices.d2dFactory.ReleaseAndGetAddressOf()));
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"D2D1CreateFactory，error");
            return;
        }
        ComPtr<IDXGIDevice> dxgiDevice;
        m_devices.d3dDevice->QueryInterface(dxgiDevice.ReleaseAndGetAddressOf());
        // 顺着 device -> adapter -> factory 拿到 IDXGIFactory2，CreateSwapChain 要用它
        ComPtr<IDXGIAdapter> adapter;
        if (SUCCEEDED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))) {
            adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(m_devices.dxgiFactory.ReleaseAndGetAddressOf()));
        }
        hr = m_devices.d2dFactory->CreateDevice(dxgiDevice.Get(), m_devices.d2dDevice.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"D2D1CreateFactory CreateDevice，error");
            return;
        }
        hr = m_devices.d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
            m_devices.d2dContext.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"CreateDeviceContext，error");
        }
    }

    // 1. 初始化：只建工厂和默认 TextFormat。
    // CreateTextFormat 的字体集合传 nullptr = 直接用 DWrite 的系统字体集合。
    // 早先的做法是把系统字体集经 FontSetBuilder 在进程内重建一份再绑上去，那份副本
    // （每个 face 的族名/样式/文件引用等元数据）随机器上装的字体数量增长，能占好几 MB，
    // 而且 AddFonts 一来还要以它为基底再重建一遍。自定义字体现在单独成集合，见 LoadFonts
    void D2D::InitFont()
    {
        auto hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED,__uuidof(IDWriteFactory5),reinterpret_cast<::IUnknown**>(dwriteFactory.ReleaseAndGetAddressOf()));
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"DWriteCreateFactory, error");
            return;
        }
        hr = dwriteFactory->CreateTextFormat(L"Microsoft YaHei", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            12.f, L"zh-CN", baseTextFormat.GetAddressOf());
    }

    // 2. 附加：只把资源名记下来，真正的加载交给 LoadFonts。设备可能还没建（启动到托盘时
    //    就是这样），这里绝不能因为加字体就把整套 D3D 拉起来
    void D2D::AddFonts(const std::vector<std::wstring>& fontResourceNames)
    {
        if (fontResourceNames.empty()) return;
        fontNames.insert(fontNames.end(), fontResourceNames.begin(), fontResourceNames.end());
        if (d2d) d2d->LoadFonts();
    }

    // 自定义字体单独成一个集合，不与系统字体合并（合并的代价见 InitFont 的注释）。
    // 每次都按 fontNames 全量重建，所以不必操心与上一份集合的合并
    void D2D::LoadFonts()
    {
        if (fontNames.empty() || !dwriteFactory) return;
        ComPtr<IDWriteFontSetBuilder1> builder;
        if (FAILED(dwriteFactory->CreateFontSetBuilder(&builder))) {
            _ASSERT_EXPR(FALSE, L"CreateFontSetBuilder, error");
            return;
        }
        if (!fontLoader) {
            dwriteFactory->CreateInMemoryFontFileLoader(fontLoader.GetAddressOf());
            dwriteFactory->RegisterFontFileLoader(fontLoader.Get());
        }
        // 逐个加载并追加自定义字体
        for (const auto& resName : fontNames) {
            auto [pData, size] = Util::getRes(resName.c_str());
            if (pData == nullptr || size == 0) {
                _ASSERT_EXPR(FALSE, L"load font res, error");
                return;
            }
            ComPtr<IDWriteFontFile> fontFile;
            auto hr = fontLoader->CreateInMemoryFontFileReference(dwriteFactory.Get(), pData, size, nullptr, fontFile.GetAddressOf());
            if (FAILED(hr)) {
                _ASSERT_EXPR(FALSE, L"font res decode, error");
                continue;
            }
            builder->AddFontFile(fontFile.Get());
        }
        ComPtr<IDWriteFontSet> customFontSet;
        if (FAILED(builder->CreateFontSet(&customFontSet))) {
            _ASSERT_EXPR(FALSE, L"CreateFontSet, error");
            return;
        }
        if (FAILED(dwriteFactory->CreateFontCollectionFromFontSet(customFontSet.Get(), customFontCollection.ReleaseAndGetAddressOf()))) {
            _ASSERT_EXPR(FALSE, L"CreateFontCollectionFromFontSet, error");
            return;
        }
        MakeCustomFormats();
    }

    void D2D::MakeCustomFormats()
    {
        customFormats.clear();
        if (!customFontCollection) return;
        auto familyCount = customFontCollection->GetFontFamilyCount();
        for (UINT32 i = 0; i < familyCount; i++) {
            ComPtr<IDWriteFontFamily> family;
            if (FAILED(customFontCollection->GetFontFamily(i, family.GetAddressOf()))) continue;
            ComPtr<IDWriteLocalizedStrings> names;
            if (FAILED(family->GetFamilyNames(names.GetAddressOf()))) continue;
            auto nameCount = names->GetCount();
            if (nameCount == 0) continue;
            // 先取第 0 个名字建 format
            UINT32 len{ 0 };
            if (FAILED(names->GetStringLength(0, &len))) continue;
            std::wstring first(len, L'\0');
            if (FAILED(names->GetString(0, first.data(), len + 1))) continue;
            ComPtr<IDWriteTextFormat> format;
            if (FAILED(dwriteFactory->CreateTextFormat(first.data(), customFontCollection.Get(),
                DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                12.f, L"zh-CN", format.GetAddressOf()))) continue;
            // 各本地化名字都登记一份（同一个 format），调用方写哪个名字都能命中
            for (UINT32 j = 0; j < nameCount; j++) {
                if (FAILED(names->GetStringLength(j, &len))) continue;
                std::wstring name(len, L'\0');
                if (FAILED(names->GetString(j, name.data(), len + 1))) continue;
                std::transform(name.begin(), name.end(), name.begin(), ::towlower);
                customFormats[name] = format;
            }
        }
    }

    IDWriteTextFormat* D2D::GetTextFormat(const std::wstring& fontFamily)
    {
        if (fontFamily.empty() || customFormats.empty()) return baseTextFormat.Get();
        std::wstring key{ fontFamily };
        std::transform(key.begin(), key.end(), key.begin(), ::towlower);
        auto it = customFormats.find(key);
        return it == customFormats.end() ? baseTextFormat.Get() : it->second.Get();
    }

    //====================================================================
    // 合成表面
    //====================================================================

    CompositionGraphicsDevice D2D::GetGraphicsDevice(const Composition::Compositor& comp, SurfaceBackend backend)
    {
        const bool direct3D = backend == SurfaceBackend::Direct3D11;
        IUnknown* device = direct3D ? static_cast<IUnknown*>(m_devices.d3dDevice.Get())
                                    : static_cast<IUnknown*>(m_devices.d2dDevice.Get());
        if (!comp || !device) return nullptr;

        auto& cache = direct3D ? m_d3dGraphicsDevices : m_graphicsDevices;
        void* key = static_cast<void*>(winrt::get_abi(comp));
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;

        CompositionGraphicsDevice graphicsDevice{ nullptr };
        auto interop = comp.as<ABI::Windows::UI::Composition::ICompositorInterop>();
        auto hr = interop->CreateGraphicsDevice(
            device,
            reinterpret_cast<ABI::Windows::UI::Composition::ICompositionGraphicsDevice**>(winrt::put_abi(graphicsDevice)));
        if (FAILED(hr)) {
            if (direct3D) winrt::throw_hresult(hr);
            _ASSERT_EXPR(FALSE, L"CreateGraphicsDevice，error");
            return nullptr;
        }
        cache.emplace(key, graphicsDevice);
        return graphicsDevice;
    }

    Composition::CompositionDrawingSurface D2D::CreateDrawingSurface(
        const Composition::Compositor& comp, int w, int h, SurfaceBackend backend)
    {
        auto graphicsDevice = GetGraphicsDevice(comp, backend);
        if (!graphicsDevice) return nullptr;
        return graphicsDevice.CreateDrawingSurface2(
            winrt::Windows::Graphics::SizeInt32{ w, h },
            winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            winrt::Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied
        );
    }

    ComPtr<IDXGISwapChain1> D2D::CreateSwapChain(UINT w, UINT h)
    {
        ComPtr<IDXGISwapChain1> swap;
        if (!m_devices.dxgiFactory || !m_devices.d3dDevice || w == 0 || h == 0) return swap;
        DXGI_SWAP_CHAIN_DESC1 scd{
            .Width{ w },
            .Height{ h },
            .Format{ DXGI_FORMAT_B8G8R8A8_UNORM },
            .SampleDesc{ .Count{ 1 } },
            .BufferUsage{ DXGI_USAGE_RENDER_TARGET_OUTPUT },
            // 双缓冲：一张给合成器读，一张给我们画。Present 只是换指针，没有拷贝
            .BufferCount{ 2 },
            .Scaling{ DXGI_SCALING_STRETCH },
            .SwapEffect{ DXGI_SWAP_EFFECT_FLIP_DISCARD },
            // 窗口是 WS_EX_NOREDIRECTIONBITMAP 的分层窗口，得让 swap chain 也带 alpha
            .AlphaMode{ DXGI_ALPHA_MODE_PREMULTIPLIED }
        };
        auto hr = m_devices.dxgiFactory->CreateSwapChainForComposition(m_devices.d3dDevice.Get(), &scd, nullptr, swap.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            _ASSERT_EXPR(FALSE, L"CreateSwapChainForComposition，error");
            swap.Reset();
        }
        return swap;
    }

    Composition::ICompositionSurface D2D::CreateSurfaceForSwapChain(const Composition::Compositor& comp, IDXGISwapChain1* swap)
    {
        Composition::ICompositionSurface surface{ nullptr };
        if (!swap) return surface;
        auto interop = comp.as<ABI::Windows::UI::Composition::ICompositorInterop>();
        interop->CreateCompositionSurfaceForSwapChain(swap, reinterpret_cast<ABI::Windows::UI::Composition::ICompositionSurface**>(winrt::put_abi(surface)));
        return surface;
    }

    //====================================================================
    // SurfaceDrawScope：一次 BeginDraw / EndDraw 的 RAII 封装
    //====================================================================

    D2D::SurfaceDrawScope::SurfaceDrawScope(Composition::CompositionDrawingSurface& surface,
        const Composition::SpriteVisual& visual,
        float dipWidth, float dipHeight, float dpiScale) : m_surface(surface)
    {
        if (dipWidth <= 0 || dipHeight <= 0) return;
        const float scale = dpiScale > 0.0f ? dpiScale : 1.0f;

        // 使用与内容视觉相同的 DIP → 像素转换。
        const int pxW = static_cast<int>(DipToPx(dipWidth, scale));
        const int pxH = static_cast<int>(DipToPx(dipHeight, scale));
        if (pxW <= 0 || pxH <= 0) return;

        // 首次创建：顺带把 surface 设成 visual 的画刷；之后只按需 resize
        if (!m_surface)
        {
            m_surface = D2D::Get().CreateDrawingSurface(visual.Compositor(), pxW, pxH);
            if (!m_surface) return;
        }
        else
        {
            const auto size = m_surface.SizeInt32();
            if (size.Width != pxW || size.Height != pxH)
            {
                m_surface.Resize({ pxW, pxH });
            }
        }

        // 画刷必须指向当前视觉：控件被摘下再挂回（虚拟列表复用行）时，
        // 内容视觉是新建的、身上没有画刷，只 resize 的话绘制结果根本不会显示。
        if (!visual.Brush())
        {
            auto brush = visual.Compositor().CreateSurfaceBrush(m_surface);
            brush.Stretch(CompositionStretch::None);
            visual.Brush(brush);
        }

        auto interop = m_surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>();
        POINT offset{};
        if (FAILED(interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext),
            reinterpret_cast<void**>(m_context.GetAddressOf()), &offset)))
        {
            m_context.Reset();
            return;
        }

        m_context->SetDpi(96, 96);
        // 平移到 surface 在图集里的位置：offset 是物理像素，而变换作用在 DIP 上，故除以 scale
        m_context->SetTransform(
            D2D1::Matrix3x2F::Scale(scale, scale)*
            D2D1::Matrix3x2F::Translation(static_cast<float>(offset.x), static_cast<float>(offset.y))
            );

        m_context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        // surface 只画内容，背景由容器视觉负责
        m_context->Clear(0);

        m_size = D2D1::SizeU(static_cast<UINT32>(pxW), static_cast<UINT32>(pxH));
    }

    D2D::SurfaceDrawScope::~SurfaceDrawScope()
    {
        if (!m_context) return;
        m_surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>()->EndDraw();
    }

    //====================================================================
    // 文本布局
    //====================================================================

    ComPtr<IDWriteTextLayout> D2D::MakeTextLayout(const std::wstring& text, float fontSize, float w, float h)
    {
        if (!d2d) return {};
        return MakeTextLayout(text, d2d->baseTextFormat.Get(), w, h);
    }

    ComPtr<IDWriteTextLayout> D2D::MakeTextLayout(const std::wstring& text, IDWriteTextFormat* format, float w, float h)
    {
        ComPtr<IDWriteTextLayout> layout;
        if (!d2d || !format) return layout;
        d2d->dwriteFactory->CreateTextLayout(text.data(), (UINT32)text.length(), format, w, h, layout.GetAddressOf());
        return layout;
    }

}
