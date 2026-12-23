#include "GlassEffect.h"
#include "gui/Core/Control.h"
#include "gui/Core/ContentControl.h"
#include "gui/Rendering/Glass.h"
#include "gui/Controls/GlassEffectParticipant.h"
#include "gui/Rendering/D2D.h"
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <cstring>
#include <utility>
#include "KitPipeline.h"

namespace gui::kit
{
    struct Surface
    {
        SpriteVisual visual{nullptr};
        CompositionDrawingSurface surface{nullptr};

        template<typename Paint>
        void Update(const ContainerVisual& parent, float2 size, Paint paint)
        {
            int w = int(size.x), h = int(size.y);
            if (!surface)
            {
                auto comp = parent.Compositor();
                surface = D2D::Get().CreateDrawingSurface(comp, w, h, D2D::SurfaceBackend::Direct3D11);
                if (!surface) winrt::throw_hresult(E_FAIL);
                visual = comp.CreateSpriteVisual();
                auto brush = comp.CreateSurfaceBrush(surface);
                brush.Stretch(CompositionStretch::None);
                visual.Brush(brush);
            }
            else if (auto old = surface.SizeInt32(); old.Width != w || old.Height != h)
                surface.Resize({w,h});
            visual.Size(size);

            using Interop = ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop;
            auto access = surface.as<Interop>();
            POINT offset{};
            ComPtr<IDXGISurface> dxgi;
            check_hresult(access->BeginDraw(nullptr, IID_PPV_ARGS(&dxgi), &offset));
            try
            {
                ComPtr<ID3D11Texture2D> texture;
                check_hresult(dxgi.As(&texture));
                paint(texture.Get(), offset);
            }
            catch (...)
            {
                dxgi.Reset();
                access->EndDraw();
                throw;
            }
            dxgi.Reset();
            check_hresult(access->EndDraw());
        }

        void Remove()
        {
            if (visual && visual.Parent()) visual.Parent().Children().Remove(visual);
            *this = {};
        }
    };

    struct Scene
    {
        Surface image;
        ComPtr<ID3D11ShaderResourceView> view;
        float2 size{};
        float scale{};
        uint64_t revision{};
        bool dirty = true;

        void Prepare(const ShapeVisual& parent, float2 pixels, float dpi, const GlassPainter& painter)
        {
            if (!dirty && pixels == size && scale == dpi) return;
            const auto& dev = D2D::Get().Resources();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = UINT(pixels.x);
            desc.Height = UINT(pixels.y);
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            ComPtr<ID3D11Texture2D> texture;
            check_hresult(dev.d3dDevice->CreateTexture2D(&desc, nullptr, &texture));
            ComPtr<IDXGIResource1> resource;
            check_hresult(texture.As(&resource));
            ComPtr<IDXGISurface2> surface;
            check_hresult(resource->CreateSubresourceSurface(0, &surface));
            ComPtr<ID2D1DeviceContext> dc;
            check_hresult(dev.d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc));
            auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_PREMULTIPLIED), 96*dpi, 96*dpi);
            ComPtr<ID2D1Bitmap1> bitmap;
            check_hresult(dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap));
            dc->SetTarget(bitmap.Get());
            dc->SetDpi(96*dpi, 96*dpi);
            dirty = false;
            dc->BeginDraw();
            dc->Clear(D2D1::ColorF(0u,0.f));
            painter(dc.Get(), {pixels.x/dpi, pixels.y/dpi});
            check_hresult(dc->EndDraw());
            dc->SetTarget(nullptr);
            check_hresult(dev.d3dDevice->CreateShaderResourceView(texture.Get(), nullptr, view.ReleaseAndGetAddressOf()));
            dev.d3dContext->GenerateMips(view.Get());
            image.Update(parent, pixels, [&](auto* target, POINT offset) {
                dev.d3dContext->CopySubresourceRegion(target,0,offset.x,offset.y,0,texture.Get(),0,nullptr);
            });
            if (!image.visual.Parent()) parent.Children().InsertAtBottom(image.visual);
            size = pixels;
            scale = dpi;
            static thread_local uint64_t serial = 0;
            revision = ++serial;
        }
    };

    struct Layer
    {
        // UI 线程没有附加材质时，布局无需搜索玻璃节点。
        static inline thread_local size_t live = 0;
        Layer() { ++live; }
        ~Layer() { --live; }
        Layer(const Layer&) = delete;
        Layer& operator=(const Layer&) = delete;

        std::optional<GlassMaterial> material;
        int64_t cornerToken{}, enabledToken{};
        GlassPainter painter;
        Scene scene;
        ContainerVisual underlay{nullptr};
        ContainerVisual thumbOverlay{nullptr};
        Surface lens;
        SpriteVisual frost{nullptr};
        std::shared_ptr<Pipeline> pipeline;
        Point pointer{};
        Params last{};
        uint64_t revision{};

        void Clear()
        {
            lens.Remove();
            if (frost && frost.Parent()) frost.Parent().Children().Remove(frost);
            frost = nullptr;
            if (underlay && underlay.Parent()) underlay.Parent().Children().Remove(underlay);
            if (thumbOverlay && thumbOverlay.Parent()) thumbOverlay.Parent().Children().Remove(thumbOverlay);
            underlay = nullptr;
            thumbOverlay = nullptr;
            pipeline.reset();
            last = {};
            revision = 0;
        }

        void Draw(const ShapeVisual& parent, const SpriteVisual& content, float2 position,
                  const Params& p, Scene* source)
        {
            const uint64_t version = source ? source->revision : 0;
            if (lens.visual && revision == version && !std::memcmp(&p, &last, sizeof p)) return;
            if (!pipeline)
            {
                static thread_local std::weak_ptr<Pipeline> shared;
                pipeline = shared.lock();
                if (!pipeline)
                    shared = pipeline = std::make_shared<Pipeline>(D2D::Get().Resources().d3dDevice.Get());
            }
            if (!underlay)
            {
                auto compositor = parent.Compositor();
                underlay = compositor.CreateContainerVisual();
                thumbOverlay = compositor.CreateContainerVisual();
                parent.Children().InsertBelow(underlay, content);
                parent.Children().InsertAbove(thumbOverlay, content);
            }
            const float2 pad{p.margin,p.margin};
            const auto& destination = p.thumb ? thumbOverlay : underlay;
            lens.Update(destination,p.extent + pad*2.f,[&](auto* target, POINT offset) {
                pipeline->Draw(target, offset, p, source ? source->view.Get() : nullptr);
            });
            if (!lens.visual.Parent())
            {
                destination.Children().InsertAtTop(lens.visual);
            }
            lens.visual.Offset({position.x-p.margin,position.y-p.margin,0});
            if (source || p.blur == 0)
            {
                if (frost && frost.Parent()) frost.Parent().Children().Remove(frost);
                frost = nullptr;
            }
            else
            {
                // 普通视觉树的实时背景仅允许模糊；不把整个窗口读回 CPU。
                auto comp = parent.Compositor();
                const auto& frostLayer = p.thumb ? thumbOverlay : underlay;
                if (!frost || last.blur != p.blur)
                {
                    if (!frost)
                    {
                        frost = comp.CreateSpriteVisual();
                        frostLayer.Children().InsertBelow(frost,lens.visual);
                    }
                    auto blur = winrt::make_self<Effect>();
                    blur->id = CLSID_D2D1GaussianBlur;
                    blur->sources = {CompositionEffectSourceParameter(L"Backdrop")};
                    blur->properties = {PropertyValue::CreateSingle(p.blur),
                        PropertyValue::CreateUInt32(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED),
                        PropertyValue::CreateUInt32(D2D1_BORDER_MODE_HARD)};
                    auto brush = comp.CreateEffectFactory(blur.as<fx::IGraphicsEffect>()).CreateBrush();
                    brush.SetSourceParameter(L"Backdrop",comp.CreateBackdropBrush());
                    frost.Brush(brush);
                }
                frost.Offset({position.x,position.y,0});
                frost.Size(p.extent);
                if (!frost.Clip() || last.extent != p.extent || last.radius != p.radius)
                {
                    auto clip = comp.CreateRoundedRectangleGeometry();
                    clip.Size(p.extent);
                    clip.CornerRadius({p.radius,p.radius});
                    frost.Clip(comp.CreateGeometricClip(clip));
                }
            }
            last = p;
            revision = version;
        }
    };
}

namespace gui
{
    using namespace winrt::Windows::Foundation::Numerics;

    namespace
    {
        using LayerPtr = std::shared_ptr<kit::Layer>;

        const DependencyProperty& LayerProperty()
        {
            static const auto property = DependencyProperty::Register<LayerPtr,Control>(L"KitGlassLayer");
            return property;
        }

        LayerPtr Find(const Control& control)
        {
            return kit::Layer::live ? control.GetValue<LayerPtr>(LayerProperty()) : nullptr;
        }

        LayerPtr Ensure(Control& control)
        {
            if (auto layer = Find(control)) return layer;
            auto layer = std::make_shared<kit::Layer>();
            control.SetValue(LayerProperty(), layer);
            return layer;
        }

        auto Element(const Control& control)
        {
            return control.GetVisual().Parent().as<winrt::Windows::UI::Composition::ShapeVisual>();
        }

        void RefreshTree(Control& control)
        {
            if (auto* effect = dynamic_cast<GlassEffectParticipant*>(&control))
                effect->RefreshVisualEffect();
            if (auto* container = dynamic_cast<ContentControl*>(&control))
                for (auto* child : container->Children())
                    if (child) RefreshTree(*child);
        }
    }

    void Glass::Invalidate(Control& control)
    {
        if (auto* effect = dynamic_cast<GlassEffectParticipant*>(&control))
            effect->RefreshVisualEffect();
    }

    void Glass::Set(Control& control, GlassMaterial material)
    {
        auto layer = Ensure(control);
        if (layer->material == material) return;
        const bool first = !layer->material;
        layer->material = material;
        if (first)
        {
            // 不占用 SetPseudoClassObserver，允许与 HoverAnimation 同时使用。
            auto update = [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
                Glass::Invalidate(static_cast<Control&>(sender));
            };
            layer->cornerToken = control.RegisterPropertyChangedCallback(Control::CornerRadiusProperty(), update);
            layer->enabledToken = control.RegisterPropertyChangedCallback(Control::IsEnabledProperty(), update);
        }
        if (auto* effect = dynamic_cast<GlassEffectParticipant*>(&control))
            effect->SetVisualEffectActive(true);
        Invalidate(control);
    }

    void Glass::Clear(Control& control)
    {
        auto layer = Find(control);
        if (!layer || !layer->material) return;
        control.UnregisterPropertyChangedCallback(Control::CornerRadiusProperty(), layer->cornerToken);
        control.UnregisterPropertyChangedCallback(Control::IsEnabledProperty(), layer->enabledToken);
        layer->material.reset();
        layer->Clear();
        if (!layer->painter) control.ClearValue(LayerProperty());
        if (auto* effect = dynamic_cast<GlassEffectParticipant*>(&control))
            effect->SetVisualEffectActive(false);
        Invalidate(control);
    }

    std::optional<GlassMaterial> Glass::Get(const Control& control)
    {
        auto layer = Find(control);
        return layer ? layer->material : std::nullopt;
    }

    bool Glass::HasRefraction(const Control& control)
    {
        auto layer = Find(control);
        return layer && layer->revision != 0 && layer->last.bend > 0;
    }

    void Glass::SetBackdrop(Control& control, GlassPainter painter)
    {
        if (!painter && !Find(control)) return;
        auto layer = Ensure(control);
        layer->painter = std::move(painter);
        if (!layer->painter)
        {
            layer->scene.image.Remove();
            layer->scene = {};
            if (!layer->material) control.ClearValue(LayerProperty());
        }
        else layer->scene.dirty = true;
        RefreshTree(control);
    }

    void Glass::RefreshBackdrop(Control& control)
    {
        if (auto layer = Find(control); layer && layer->painter)
        {
            layer->scene.dirty = true;
            RefreshTree(control);
        }
    }

    void Glass::Detach(Control& control)
    {
        if (auto layer = Find(control))
        {
            layer->Clear();
            layer->pointer = {};
            layer->scene.image.Remove();
            layer->scene = {};
        }
    }

    void Glass::SetPointer(Control& target, Point root)
    {
        if (auto layer = Find(target); layer && layer->material)
        {
            layer->pointer = target.PointFromRoot(root);
            Invalidate(target);
        }
    }

    void Glass::Sync(Control& control, float dpi, Color color)
    {
        const auto layer = Find(control);
        if (!layer) return;
        const auto element = Element(control);
        const float2 size = element.Size();
        if (size.x <= 0 || size.y <= 0)
        {
            Detach(control);
            return;
        }

        // 逐层累加已取整的物理像素偏移，包含滚动，止于最近的背景源。
        Point origin{};
        LayerPtr source;
        Control* sourceControl = nullptr;
        for (auto* node = &control; node; node = node->Parent())
        {
            if (node->Visibility() == gui::Visibility::Collapsed) return;
            if (source) continue;
            auto ancestor = Find(*node);
            if (ancestor && ancestor->painter)
            {
                source = ancestor;
                sourceControl = node;
                continue;
            }
            const auto offset = Element(*node).Offset();
            origin.X += offset.x;
            origin.Y += offset.y;
        }
        if (source && sourceControl != &control)
        {
            const auto sourceVisual = Element(*sourceControl);
            source->scene.Prepare(sourceVisual, sourceVisual.Size(), dpi, source->painter);
        }
        if (layer->painter) layer->scene.Prepare(element,size,dpi,layer->painter);
        if (!layer->material) return;
        const auto& material = *layer->material;
        const auto at = element.Offset();
        std::optional<Rect> thumb;
        if (auto* provider = dynamic_cast<GlassThumbProvider*>(&control)) thumb = provider->GlassThumb();
        kit::Params p{};
        p.dpi = dpi;
        p.enabled = control.IsEnabled();
        p.press = p.enabled && control.HasPseudoClass(PseudoClass::Pressed);
        p.hover = p.enabled && (control.HasPseudoClass(PseudoClass::PointerOver) || p.press);
        p.thumb = thumb.has_value();
        p.extent = size;
        float2 position{};
        if (thumb)
        {
            position = {DipToPx(thumb->X,dpi),DipToPx(thumb->Y,dpi)};
            p.extent = {std::max(1.f,DipToPx(thumb->Width,dpi)),std::max(1.f,DipToPx(thumb->Height,dpi))};
        }
        else if (p.press)
        {
            const float inset = std::min(std::round(dpi),std::floor(std::min(size.x,size.y)*.1f));
            position = {inset,inset};
            p.extent -= position * 2.f;
        }
        float2 center = position + p.extent * .5f;
        p.origin = float2{origin.X,origin.Y} + center;
        p.radius = thumb ? p.extent.y*.5f : std::clamp(control.CornerRadius()*dpi,0.f,.5f*std::min(p.extent.x,p.extent.y));
        if (p.hover) p.pointer = float2{layer->pointer.X*dpi,layer->pointer.Y*dpi} - center;
        p.blur = material.Blur()*dpi;
        p.bend = material.Refraction();
        p.dispersion = material.Dispersion();
        p.light = material.Highlight();
        float alpha = color.A/255.f;
        if (alpha > .65f)
            alpha = std::max({color.R,color.G,color.B})-std::min({color.R,color.G,color.B}) > 35 ? .63f : .23f;
        p.tint = {color.R/255.f,color.G/255.f,color.B/255.f,alpha};
        if (thumb) p.tint = {1,1,1,.25f};
        if (source)
        {
            auto pixels = source->scene.size;
            p.hasScene = 1;
            p.inverseSize = {1/pixels.x,1/pixels.y};
        }
        p.fusion = material.Fusion()*dpi;
        if (p.fusion && control.Parent() && !thumb)
        {
            auto parent = control.Parent()->YogaNode();
            auto total = YGNodeGetChildCount(parent);
            for (size_t i=0; i<total && p.count<4; ++i)
            {
                auto* other = static_cast<Control*>(YGNodeGetContext(YGNodeGetChild(parent,i)));
                if (!other || other == &control || !other->GetVisual() ||
                    other->Visibility() == gui::Visibility::Collapsed) continue;
                const auto neighbor = Get(*other);
                if (!neighbor || neighbor->Fusion() != material.Fusion() ||
                    dynamic_cast<GlassThumbProvider*>(other)) continue;
                const auto visual = Element(*other);
                auto half = visual.Size()*.5f;
                auto pos = visual.Offset();
                auto delta = float2{pos.x-at.x,pos.y-at.y} + half - center;
                if (other->HasPseudoClass(PseudoClass::Pressed))
                {
                    const float inset = std::min(std::round(dpi),std::floor(std::min(half.x,half.y)*.2f));
                    half -= float2{inset,inset};
                }
                if (std::abs(delta.x) > half.x+p.extent.x*.5f+p.fusion ||
                    std::abs(delta.y) > half.y+p.extent.y*.5f+p.fusion) continue;
                const int index = int(p.count++);
                p.peers[index] = {delta.x,delta.y,half.x,half.y};
                p.corners[index] = std::clamp(other->CornerRadius()*dpi,0.f,std::min(half.x,half.y));
            }
        }
        p.margin = std::ceil(std::max(10*dpi,p.fusion));
        layer->Draw(element,control.GetVisual().as<winrt::Windows::UI::Composition::SpriteVisual>(),position,p,
            source ? &source->scene : nullptr);
    }
}
