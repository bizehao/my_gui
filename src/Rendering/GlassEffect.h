#pragma once
#include <unknwn.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.UI.Composition.h>
#include <windows.graphics.effects.interop.h>
#include <initguid.h>
#include <d2d1_1.h>
#include <vector>

namespace gui::kit
{
    namespace fx = winrt::Windows::Graphics::Effects;
    namespace abi = ABI::Windows::Graphics::Effects;
    using namespace winrt::Windows::UI::Composition;
    using namespace winrt::Windows::Foundation;

    // 将内置 Direct2D 效果描述交给合成器，不引入 Win2D 依赖。
    struct Effect : winrt::implements<Effect, fx::IGraphicsEffect, fx::IGraphicsEffectSource,
        abi::IGraphicsEffectD2D1Interop>
    {
        GUID id;
        winrt::hstring name;
        std::vector<winrt::Windows::Foundation::IInspectable> properties;
        std::vector<fx::IGraphicsEffectSource> sources;
        winrt::hstring Name() const { return name; }
        void Name(winrt::hstring const& value) { name = value; }
        HRESULT STDMETHODCALLTYPE GetEffectId(GUID* value) noexcept override { *value = id; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR, UINT*, abi::GRAPHICS_EFFECT_PROPERTY_MAPPING*) noexcept override
        { return E_INVALIDARG; }
        HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept override
        { *count = static_cast<UINT>(properties.size()); return S_OK; }
        HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept override
        { *count = static_cast<UINT>(sources.size()); return S_OK; }
        HRESULT STDMETHODCALLTYPE GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override
        {
            if (index >= properties.size()) return E_BOUNDS;
            return winrt::get_unknown(properties[index])->QueryInterface(IID_PPV_ARGS(value));
        }
        HRESULT STDMETHODCALLTYPE GetSource(UINT index, abi::IGraphicsEffectSource** value) noexcept override
        {
            if (index >= sources.size()) return E_BOUNDS;
            return winrt::get_unknown(sources[index])->QueryInterface(IID_PPV_ARGS(value));
        }
    };
}
