#pragma once

#include "gui/Core/Control.h"
#include "gui/Theme/Fluent.h"

#include <dwrite_3.h>
#include <wrl.h>

#include <cfloat>
#include <optional>
#include <string>

namespace gui
{
    /// tooltip 附加属性参数。
    ///
    /// 与 HoverAnimation 一样走侧表保存，不侵入 Control 的成员布局；
    /// 触发与显示由 CompositionHost 统一负责。
    struct ToolTipOptions
    {
        std::wstring text;              ///< 文本；空字符串等价于清除
        int showDelayMs = 500;          ///< 悬停多久后显示
        int durationMs = 5000;          ///< 自动隐藏时间；0 表示一直显示
        float offsetX = 12.0f;          ///< 相对指针的横向偏移（DIP）
        float offsetY = 20.0f;          ///< 相对指针的纵向偏移（DIP）
        float maxWidth = fluent::ToolTipMaxWidth; ///< 最大宽度（DIP），超出后折行
    };

    /// 控件 tooltip 附加属性（侧表实现）。
    ///
    ///   ToolTip::Set(button, L"保存当前文件");
    ///   ToolTip::Set(button, ToolTipOptions{ .text = L"...", .showDelayMs = 300 });
    ///   ToolTip::Clear(button);
    ///
    /// 只在 UI 线程使用。
    struct ToolTip
    {
        static void Set(Control &control, ToolTipOptions options);
        /// 只设置文本的语法糖
        static void Set(Control &control, std::wstring text);

        /// 未设置返回 nullopt
        static std::optional<ToolTipOptions> Get(const Control &control);

        /// 移除附加属性
        static void Clear(Control &control);
    };

    /// 宿主浮层中的 tooltip 视图：圆角背景 + 自动折行文本。
    /// 由 CompositionHost 创建并挂到 Overlay 上，业务代码一般不直接使用。
    class ToolTipView final : public Control
    {
    public:
        static const DependencyProperty &FontSizeProperty();
        static const DependencyProperty &FontFamilyProperty();
        static const DependencyProperty &FontWeightProperty();
        static const DependencyProperty &ForegroundProperty();
        ToolTipView();
        ~ToolTipView() override = default;

        ToolTipView(const ToolTipView &) = delete;
        ToolTipView &operator=(const ToolTipView &) = delete;

        /// 重建文本布局（按 maxWidth 折行），并把控件尺寸设为最终边框盒大小。
        /// 返回的尺寸用于宿主定位（右 / 下越界时翻转、贴边）。
        Size Prepare(const std::wstring &text, float maxWidth);

        void FontSize(float value);
        float FontSize() const noexcept { return m_fontSize; }

        void FontFamily(const std::wstring &value);
        const std::wstring &FontFamily() const noexcept { return m_fontFamily; }

        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept { return m_fontWeight; }

        void Foreground(Color value);
        Color Foreground() const noexcept { return m_foreground; }

    protected:
        Size MeasureOverride(const MeasureConstraints &constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;
        void ApplyThemeDefaults() override;

    private:
        void MakeTextLayout(float maxContentWidth);

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        std::wstring m_text;
        std::wstring m_fontFamily;
        float m_maxContentWidth = FLT_MAX;
        float m_fontSize = fluent::ToolTipFontSize;
        gui::FontWeight m_fontWeight = gui::FontWeight::Normal;
        /// 文字色；主题切换时若用户没设过（DP 无本地值）会按当前主题刷新
        Color m_foreground = fluent::ToolTipForeground;
    };
} // namespace gui
