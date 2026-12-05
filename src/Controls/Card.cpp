#include "gui/Controls/Card.h"

// IVector<T>::Append 的定义在 Collections.h 里；Composition 头只带了声明。
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>

#include <algorithm>
#include <cmath>

using winrt::Windows::Foundation::Numerics::float2;
using winrt::Windows::Foundation::Numerics::float3;
using winrt::Windows::UI::Color;
using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;

namespace gui
{
    Card::Card() = default;

    Card::~Card()
    {
        DetachContentVisual();
        DetachEffects();
    }

    //====================================================================
    // 内容
    //====================================================================

    void Card::Content(std::shared_ptr<Control> content)
    {
        if (m_content == content)
        {
            return;
        }

        DetachContentVisual();
        m_content = std::move(content);
        AttachContentVisual();

        InvalidateMeasure();
    }

    void Card::AttachContentVisual()
    {
        if (!m_content)
        {
            return;
        }
        // 与 ScrollView 一致：先建立父指针（dirty 冒泡），再把子视觉挂到本控件的内容视觉下
        AttachChild(*m_content);
    }

    void Card::DetachContentVisual()
    {
        if (!m_content)
        {
            return;
        }
        DetachChild(*m_content);
    }

    //====================================================================
    // 布局 / 命中 / 渲染（单内容子元素）
    //====================================================================

    Size Card::MeasureOverride(Size availableSize)
    {
        if (!m_content)
        {
            return availableSize;
        }
        return m_content->Measure(availableSize);
    }

    Size Card::ArrangeOverride(Size finalSize, Point rootOrigin)
    {
        // 内容铺满内容区（finalSize 已扣除 padding）
        if (m_content)
        {
            m_content->Arrange(Rect{ 0.0f, 0.0f, finalSize.Width, finalSize.Height }, rootOrigin);
        }
        return finalSize;
    }

    Control *Card::HitTest(Point pointInRoot)
    {
        if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
        {
            return nullptr;
        }

        const Point local{ pointInRoot.X - m_rootOrigin.X, pointInRoot.Y - m_rootOrigin.Y };
        const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
            local.X <= static_cast<float>(m_bounds.Width) &&
            local.Y <= static_cast<float>(m_bounds.Height);
        if (!inside)
        {
            return nullptr;
        }

        if (m_content)
        {
            if (Control *hit = m_content->HitTest(pointInRoot))
            {
                return hit;
            }
        }

        return Control::HitTest(pointInRoot);
    }

    void Card::RenderChildren()
    {
        if (m_content)
        {
            m_content->Render();
        }
    }

    void Card::VisitChildren(const std::function<void(Control &)> &visitor)
    {
        if (m_content)
        {
            visitor(*m_content);
        }
    }

    void Card::OnAttached()
    {
        AttachContentVisual();
    }

    void Card::OnDetached()
    {
        DetachContentVisual();
        DetachEffects();
    }

    //====================================================================
    // 属性
    //====================================================================

    void Card::Shadow(const ShadowStyle &value)
    {
        m_shadow = value;
        ApplyShadow();
    }

    void Card::Shadow(float blurRadius, float opacity, float offsetY)
    {
        Shadow(ShadowStyle{ blurRadius, opacity, offsetY });
    }

    void Card::BackdropBlur(float value)
    {
        m_backdropBlur = value;
        ApplyGlass();
    }

    //====================================================================
    // 合成特效同步
    //====================================================================

    void Card::SyncEffects()
    {
        ApplyShadow();
        ApplyGlass();
    }

    void Card::DetachEffects()
    {
        if (m_shadowVisual)
        {
            if (const Visual parent = m_shadowVisual.Parent())
            {
                parent.as<ContainerVisual>().Children().Remove(m_shadowVisual);
            }
            m_shadowVisual = nullptr;
        }
        m_dropShadow = nullptr;
        m_shadowMaskBrush = nullptr;
        m_shadowMaskSurface = nullptr;
        m_shadowMaskVisual = nullptr;
        m_shadowMaskShape = nullptr;
        m_shadowMaskGeometry = nullptr;
        m_shadowMaskWidth = 0;
        m_shadowMaskHeight = 0;

        if (m_glassVisual)
        {
            if (const Visual parent = m_glassVisual.Parent())
            {
                parent.as<ContainerVisual>().Children().Remove(m_glassVisual);
            }
            m_glassVisual = nullptr;
        }
        m_glassBrush = nullptr;
        m_glassClip = nullptr;
        m_glassClipGeometry = nullptr;
    }

    //====================================================================
    // 投影
    //====================================================================

    void Card::ApplyShadow()
    {
        if (!m_elementVisual || !m_parentVisual)
        {
            return; // 尚未挂载：首次布局后的 SyncEffects 会创建
        }

        const float blurRadius = std::max(0.0f, m_shadow.blurRadius);
        const float shadowOpacity = std::clamp(m_shadow.opacity, 0.0f, 1.0f);

        if (blurRadius <= 0.0f)
        {
            if (m_shadowVisual)
            {
                if (const Visual parent = m_shadowVisual.Parent())
                {
                    parent.as<ContainerVisual>().Children().Remove(m_shadowVisual);
                }
                m_shadowVisual = nullptr;
                m_dropShadow = nullptr;
                m_shadowMaskBrush = nullptr;
                m_shadowMaskSurface = nullptr;
                m_shadowMaskVisual = nullptr;
                m_shadowMaskShape = nullptr;
                m_shadowMaskGeometry = nullptr;
                m_shadowMaskWidth = 0;
                m_shadowMaskHeight = 0;
            }
            return;
        }

        const float scale = DpiScale();
        const float contentW = std::max(0.0f, DipToPx(ActualWidth(), scale));
        const float contentH = std::max(0.0f, DipToPx(ActualHeight(), scale));
        const bool visible = Visibility() == gui::Visibility::Visible;

        // Collapsed / 尺寸未知时不新建，避免为看不见的控件分配离屏遮罩；已有则继续刷新
        if (!m_shadowVisual && (contentW <= 0.0f || contentH <= 0.0f || !visible))
        {
            return;
        }

        auto compositor = m_elementVisual.Compositor();

        if (!m_shadowVisual)
        {
            m_shadowVisual = compositor.CreateSpriteVisual();
            m_dropShadow = compositor.CreateDropShadow();
            // 宿主本身不可见，轮廓完全由 Mask 决定
            m_shadowVisual.Brush(compositor.CreateColorBrush(Color{ 0, 0, 0, 0 }));

            // 插到 chrome 视觉的正下方
            m_parentVisual.Children().InsertBelow(m_shadowVisual, m_elementVisual);
        }

        // 宿主要比控件大一圈，给模糊和偏移留出空间，否则阴影会被宿主边界裁掉。
        // 模糊半径、偏移、圆角都随 DPI 缩放到物理像素。
        const float pad = DipToPx(blurRadius + std::max(0.0f, m_shadow.offsetY) + 4.0f, scale);
        const float radius = ResolveStyleProperty(&PseudoStyle::cornerRadius, DefaultCornerRadius) * scale;

        const int32_t surfaceW = static_cast<int32_t>(std::ceil(contentW + pad * 2.0f));
        const int32_t surfaceH = static_cast<int32_t>(std::ceil(contentH + pad * 2.0f));

        // 遮罩只随尺寸变化而重建；圆角变化只改几何
        if (surfaceW > 0 && surfaceH > 0 &&
            (!m_shadowMaskSurface || surfaceW != m_shadowMaskWidth || surfaceH != m_shadowMaskHeight))
        {
            if (!m_shadowMaskVisual)
            {
                m_shadowMaskVisual = compositor.CreateShapeVisual();
                m_shadowMaskGeometry = compositor.CreateRoundedRectangleGeometry();
                m_shadowMaskShape = compositor.CreateSpriteShape(m_shadowMaskGeometry);
                m_shadowMaskShape.FillBrush(compositor.CreateColorBrush(Color{ 255, 255, 255, 255 }));
                m_shadowMaskVisual.Shapes().Append(m_shadowMaskShape);

                m_shadowMaskSurface = compositor.CreateVisualSurface();
                m_shadowMaskSurface.SourceVisual(m_shadowMaskVisual);
                m_shadowMaskBrush = compositor.CreateSurfaceBrush(m_shadowMaskSurface);
                m_dropShadow.Mask(m_shadowMaskBrush);
            }

            m_shadowMaskWidth = surfaceW;
            m_shadowMaskHeight = surfaceH;
            m_shadowMaskVisual.Size(float2{
                static_cast<float>(surfaceW), static_cast<float>(surfaceH) });
            m_shadowMaskSurface.SourceSize(float2{
                static_cast<float>(surfaceW), static_cast<float>(surfaceH) });
        }

        if (m_shadowMaskGeometry)
        {
            m_shadowMaskGeometry.Offset(float2{ pad, pad });
            m_shadowMaskGeometry.Size(float2{ contentW, contentH });
            m_shadowMaskGeometry.CornerRadius(float2{ radius, radius });
        }

        m_shadowVisual.Offset(float3{
            DipToPx(m_bounds.X, scale) - pad, DipToPx(m_bounds.Y, scale) - pad, 0.0f });
        m_shadowVisual.Size(float2{ contentW + pad * 2.0f, contentH + pad * 2.0f });
        m_shadowVisual.CenterPoint(float3{ pad + contentW * 0.5f, pad + contentH * 0.5f, 0.0f });
        m_shadowVisual.IsVisible(visible);

        m_dropShadow.BlurRadius(blurRadius * scale);
        m_dropShadow.Opacity(shadowOpacity);
        m_dropShadow.Offset(float3{ 0.0f, m_shadow.offsetY * scale, 0.0f });
        m_shadowVisual.Shadow(m_dropShadow);
    }

    //====================================================================
    // 毛玻璃
    //====================================================================

    void Card::ApplyGlass()
    {
        if (!m_elementVisual || !m_parentVisual)
        {
            return; // 尚未挂载：首次布局后的 SyncEffects 会创建
        }

        if (m_backdropBlur <= 0.0f)
        {
            if (m_glassVisual)
            {
                if (const Visual parent = m_glassVisual.Parent())
                {
                    parent.as<ContainerVisual>().Children().Remove(m_glassVisual);
                }
                m_glassVisual = nullptr;
                m_glassBrush = nullptr;
                m_glassClip = nullptr;
                m_glassClipGeometry = nullptr;
            }
            return;
        }

        auto compositor = m_elementVisual.Compositor();

        if (!m_glassVisual)
        {
            m_glassVisual = compositor.CreateSpriteVisual();
            // Windows.UI.Composition 没有内置高斯模糊；HostBackdropBrush 由系统提供窗口背后的模糊
            m_glassBrush = compositor.CreateHostBackdropBrush();
            m_glassVisual.Brush(m_glassBrush);

            m_glassClipGeometry = compositor.CreateRoundedRectangleGeometry();
            m_glassClip = compositor.CreateGeometricClip(m_glassClipGeometry);
            m_glassVisual.Clip(m_glassClip);

            // 垫在 chrome 视觉下面；chrome 的半透明底色叠在模糊层上
            m_parentVisual.Children().InsertBelow(m_glassVisual, m_elementVisual);
        }

        // 玻璃视觉与控件外框一致，并做同样的圆角裁剪（物理像素）
        const float scale = DpiScale();
        const float2 size{
            std::max(0.0f, DipToPx(m_bounds.Width, scale)),
            std::max(0.0f, DipToPx(m_bounds.Height, scale)) };
        const float3 pos{ DipToPx(m_bounds.X, scale), DipToPx(m_bounds.Y, scale), 0.0f };

        m_glassVisual.Offset(pos);
        m_glassVisual.Size(size);
        m_glassVisual.CenterPoint(float3{ size.x * 0.5f, size.y * 0.5f, 0.0f });
        m_glassVisual.IsVisible(Visibility() == gui::Visibility::Visible);

        if (m_glassClipGeometry)
        {
            const float gr = std::min(
                ResolveStyleProperty(&PseudoStyle::cornerRadius, DefaultCornerRadius) * scale,
                std::min(size.x, size.y) * 0.5f);
            m_glassClipGeometry.Offset(float2{ 0.0f, 0.0f });
            m_glassClipGeometry.Size(size);
            m_glassClipGeometry.CornerRadius(float2{ std::max(0.0f, gr), std::max(0.0f, gr) });
        }
    }
} // namespace gui
