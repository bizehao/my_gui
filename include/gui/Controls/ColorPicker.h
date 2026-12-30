#pragma once

#include "gui/Core/Control.h"

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 取色器：饱和度 / 明度色域方块 + 右侧色相滑条 + 可选透明度滑条。
    ///
    ///   * Color / IsAlphaEnabled
    ///   * 在色域内按下 / 拖动同时修改饱和度与明度；色相与透明度滑条各自独立拖动
    ///   * 色相在灰度、黑色状态下会保留，拖动明度时不会跳回红色
    ///   * 色域与滑条全部用 D2D 自绘，外框背景 / 描边沿用样式层
    ///   * ColorChanged 在拖动过程中连续触发
    ///
    /// 取值统一走 HSV 内部状态，对外始终暴露 gui::Color（A/R/G/B）。
    /// 暂不支持键盘操作、直接输入十六进制和颜色预设。
    class ColorPicker : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty& ColorProperty();
        static const DependencyProperty& IsAlphaEnabledProperty();

        ColorPicker();
        ~ColorPicker() override;

        ColorPicker(const ColorPicker &) = delete;
        ColorPicker &operator=(const ColorPicker &) = delete;

        //==================== 颜色 ====================

        void Color(gui::Color value);
        gui::Color Color() const noexcept;

        /// 是否显示透明度滑条，默认 true。关闭后颜色自身的 Alpha 保持不变
        void IsAlphaEnabled(bool value);
        bool IsAlphaEnabled() const noexcept;

        //==================== 事件 ====================

        /// 颜色变化（拖动 / 代码赋值都会触发；颜色值未变化时不触发）
        winrt::event_token ColorChanged(winrt::delegate<gui::Color> e);
        void ColorChanged(winrt::event_token token);

    protected:
        Size MeasureOverride(const MeasureConstraints &constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;

        void ApplyThemeDefaults() override;

    private:
        /// 内容区里的三个可交互区域
        enum class Part
        {
            None,     ///< 控件外或间隙
            Spectrum, ///< 饱和度 / 明度色域
            Hue,      ///< 色相滑条
            Alpha,    ///< 透明度滑条
        };

        /// 内容区坐标系下的各区域位置
        struct PickerLayout
        {
            Rect spectrum{};
            Rect hue{};
            Rect alpha{};
        };

        /// 按当前内容区尺寸计算区域位置（整体居中）
        PickerLayout ComputeLayout(Size content) const;
        /// 按本地坐标判定落在哪个区域上
        Part PartAt(Point pointLocal) const;
        /// 按区域与本地坐标更新 HSV / Alpha，并写回 Color 依赖属性
        void UpdateColorFromPosition(Part part, Point pointLocal);
        /// 由当前颜色反推 HSV；灰 / 黑等色相无意义的状态下保留原色相
        void SyncHsvFromColor();
        /// 由当前 HSV 合成颜色并写回依赖属性
        void ApplyHsv();
        /// 内部写入颜色（由 HSV / Alpha 推导），回调里不再从 RGB 反推 HSV，
        /// 避免 8 位量化误差让色相在色域拖动时逐步漂移
        void SetColorInternal(gui::Color value);

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };

        gui::Color m_color{ 0xFF, 0x00, 0x00, 0x00 };
        float m_hue = 0.0f;        // [0, 360)
        float m_saturation = 0.0f; // [0, 1]
        float m_value = 0.0f;      // [0, 1]
        /// 当前 Color 变化是否由控件内部 HSV 推导产生
        bool m_internalColorUpdate = false;

        /// 本次拖动由哪个区域发起；未拖动时为 None
        Part m_activePart = Part::None;

        winrt::event<winrt::delegate<gui::Color>> m_colorChanged;
    };
} // namespace gui
