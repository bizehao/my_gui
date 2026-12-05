#pragma once

#include "gui/Core/ContentControl.h"

namespace gui
{
    /// 投影参数：模糊半径 / 不透明度 / Y 偏移。半径 <= 0 表示不投影。
    struct ShadowStyle
    {
        float blurRadius = 0.0f;
        float opacity = 0.22f;
        float offsetY = 4.0f;
    };

    /// 卡片容器：单内容子元素，在 Control 之上叠加投影与毛玻璃两种合成特效。
    ///
    /// 与 ScrollView 一样只承载一个内容子元素（Content），自身尺寸即外框，
    /// 内容铺满 padding 内的内容区。投影 / 毛玻璃依赖离屏视觉与系统模糊，
    /// 只有卡片这类“面”元素需要，因此从 Control 里拆出来收敛到 Card。
    ///
    ///   * 投影：独立的 SpriteVisual + DropShadow，圆角轮廓由离屏 ShapeVisual 生成的遮罩提供；
    ///   * 毛玻璃：HostBackdropBrush 只能挂在 SpriteVisual 上，用独立视觉 + 圆角几何裁剪。
    ///
    /// 布局仍是 DIP，视觉树与几何一律物理像素，与 Control 的 DPI 约定一致。
    /// 必须在 UI 线程使用。
    class Card : public ContentControl
    {
    public:
        Card();
        ~Card() override;

        Card(const Card &) = delete;
        Card &operator=(const Card &) = delete;

        //==================== 内容 ====================

        /// 设置唯一的内容子元素（旧内容会被移除）
        void Content(std::shared_ptr<Control> content);
        Control *Content() const noexcept { return m_content.get(); }

        //==================== 投影 ====================

        void Shadow(const ShadowStyle &value);
        void Shadow(float blurRadius, float opacity = 0.22f, float offsetY = 4.0f);
        const ShadowStyle &Shadow() const noexcept { return m_shadow; }

        //==================== 毛玻璃 ====================

        /// 控件背后的模糊半径（需配合半透明背景）；<= 0 关闭
        void BackdropBlur(float value);
        float BackdropBlur() const noexcept { return m_backdropBlur; }

    protected:
        void VisitChildren(const std::function<void(Control &)> &visitor) override;
        Size MeasureOverride(Size availableSize) override;
        Size ArrangeOverride(Size finalSize, Point rootOrigin) override;
        Control *HitTest(Point pointInRoot) override;
        void RenderChildren() override;

        void OnAttached() override;
        void OnDetached() override;
        void SyncEffects() override;

    private:
        /// 挂载 / 摘下唯一内容子元素的视觉（对齐 ScrollView 的职责）
        void AttachContentVisual();
        void DetachContentVisual();

        void ApplyShadow();
        void ApplyGlass();
        /// 把投影 / 毛玻璃视觉从父视觉上摘下并释放
        void DetachEffects();

        std::shared_ptr<Control> m_content;

        ShadowStyle m_shadow{};
        float m_backdropBlur = 0.0f;

        // 投影：独立 SpriteVisual 承载 DropShadow，放在 chrome 视觉下面。
        winrt::Windows::UI::Composition::SpriteVisual m_shadowVisual{ nullptr };
        winrt::Windows::UI::Composition::DropShadow m_dropShadow{ nullptr };
        // 圆角遮罩：离屏 ShapeVisual -> CompositionVisualSurface -> SurfaceBrush -> DropShadow.Mask
        winrt::Windows::UI::Composition::ShapeVisual m_shadowMaskVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionSpriteShape m_shadowMaskShape{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_shadowMaskGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionVisualSurface m_shadowMaskSurface{ nullptr };
        winrt::Windows::UI::Composition::CompositionSurfaceBrush m_shadowMaskBrush{ nullptr };
        int32_t m_shadowMaskWidth = 0;
        int32_t m_shadowMaskHeight = 0;

        // 毛玻璃：HostBackdropBrush 只能挂在 SpriteVisual 上，因此用独立视觉 + 圆角裁剪
        winrt::Windows::UI::Composition::SpriteVisual m_glassVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionGeometricClip m_glassClip{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_glassClipGeometry{ nullptr };
        winrt::Windows::UI::Composition::CompositionBrush m_glassBrush{ nullptr };
    };
} // namespace gui
