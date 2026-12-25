#include "gui/Controls/ToolTip.h"

#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>

namespace gui
{
    //====================================================================
    // 附加属性侧表
    //====================================================================

    namespace
    {
        struct Entry
        {
            std::weak_ptr<Control> owner; ///< 用于识别控件已销毁，防止指针复用串状态
            ToolTipOptions options;
        };

        /// 控件 -> tooltip 配置。只在 UI 线程访问。
        std::unordered_map<const Control *, Entry> &States()
        {
            static std::unordered_map<const Control *, Entry> states;
            return states;
        }

        /// 惰性清理已销毁控件的条目
        void PruneExpired()
        {
            auto &states = States();
            for (auto it = states.begin(); it != states.end();)
            {
                it = it->second.owner.expired() ? states.erase(it) : std::next(it);
            }
        }

        /// tooltip 浮层底板：Fluent 的浮层底色 + 一像素描边
        ControlStyle ToolTipStyle()
        {
            ControlStyle style;
            style.normal.Background(fluent::ToolTipBackground)
                .BorderColor(fluent::ToolTipBorderColor);
            return style;
        }
    } // namespace

    void ToolTip::Set(Control &control, ToolTipOptions options)
    {
        if (options.text.empty())
        {
            Clear(control);
            return;
        }
        if (options.showDelayMs < 0)
        {
            options.showDelayMs = 0;
        }
        if (options.durationMs < 0)
        {
            options.durationMs = 0;
        }
        if (options.maxWidth <= 0.0f)
        {
            options.maxWidth = fluent::ToolTipMaxWidth;
        }

        PruneExpired();

        Entry entry;
        try
        {
            entry.owner = control.shared_from_this();
        }
        catch (const std::bad_weak_ptr &)
        {
            // 控件不是由 shared_ptr 持有（极少见）：退化为不校验生命周期
        }
        entry.options = std::move(options);
        States()[&control] = std::move(entry);
    }

    void ToolTip::Set(Control &control, std::wstring text)
    {
        ToolTipOptions options;
        options.text = std::move(text);
        Set(control, std::move(options));
    }

    std::optional<ToolTipOptions> ToolTip::Get(const Control &control)
    {
        PruneExpired();
        const auto &states = States();
        const auto it = states.find(&control);
        if (it == states.end())
        {
            return std::nullopt;
        }
        return it->second.options;
    }

    void ToolTip::Clear(Control &control)
    {
        States().erase(&control);
    }

    //====================================================================
    // ToolTipView
    //====================================================================

    const DependencyProperty& ToolTipView::FontSizeProperty()
    {
        static const auto p = DependencyProperty::Register<float, ToolTipView>(L"FontSize", fluent::ToolTipFontSize, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<ToolTipView&>(d); c.m_fontSize = std::any_cast<float>(e.NewValue);
            if (c.m_textLayout) c.m_textLayout->SetFontSize(c.m_fontSize, { 0, INT_MAX });
            c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& ToolTipView::FontFamilyProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, ToolTipView>(L"FontFamily", L"", [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<ToolTipView&>(d); c.m_fontFamily = std::any_cast<std::wstring>(e.NewValue);
            // 族名可能意味着换字体集合（图标字体），只改 layout 上的族名不够，重建 layout
            c.MakeTextLayout(c.m_maxContentWidth); c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& ToolTipView::FontWeightProperty()
    {
        static const auto p = DependencyProperty::Register<gui::FontWeight, ToolTipView>(L"FontWeight", gui::FontWeight::Normal, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<ToolTipView&>(d); c.m_fontWeight = std::any_cast<gui::FontWeight>(e.NewValue);
            if (c.m_textLayout) c.m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(c.m_fontWeight), { 0, INT_MAX });
            c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& ToolTipView::ForegroundProperty()
    {
        static const auto p = DependencyProperty::Register<Color, ToolTipView>(L"Foreground", fluent::ToolTipForeground, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<ToolTipView&>(d); c.m_foreground = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
        }); return p;
    }

    ToolTipView::ToolTipView()
    {
        // 浮层内绝对定位；tooltip 不能参与命中，避免挡住它覆盖的控件
        Position(gui::PositionType::Absolute);
        IsHitTestVisible(false);
        Visibility(gui::Visibility::Collapsed);
        // 高于 popup（ZIndex 从 100 起），保证 tooltip 永远盖在弹窗之上
        ZIndex(1000);

        ApplyTypeDefaultStyle(ToolTipStyle());

        Padding(gui::LengthThickness{
            gui::LengthValue::Point(fluent::ToolTipPadding.Left),
            gui::LengthValue::Point(fluent::ToolTipPadding.Top),
            gui::LengthValue::Point(fluent::ToolTipPadding.Right),
            gui::LengthValue::Point(fluent::ToolTipPadding.Bottom) });
        BorderThickness(fluent::ToolTipBorderThickness);
        CornerRadius(fluent::ToolTipCornerRadius);
    }

    void ToolTipView::ApplyThemeDefaults()
    {
        // 四态底色 / 描边与文字色都写默认值层；用户显式设置的本地值继续优先。
        ApplyTypeDefaultStyle(ToolTipStyle());
        SetDefaultValue(ForegroundProperty(), fluent::ToolTipForeground);
    }

    //====================================================================
    // 文案 / 文案样式
    //====================================================================

    void ToolTipView::FontSize(float value)
    {
        SetValue(FontSizeProperty(), value);
    }

    void ToolTipView::FontFamily(const std::wstring &value)
    {
        SetValue(FontFamilyProperty(), value);
    }

    void ToolTipView::FontWeight(gui::FontWeight value)
    {
        SetValue(FontWeightProperty(), value);
    }

    void ToolTipView::Foreground(Color value)
    {
        SetValue(ForegroundProperty(), value);
    }

    //====================================================================
    // 文本布局 / 测量
    //====================================================================

    void ToolTipView::MakeTextLayout(float maxContentWidth)
    {
        if (maxContentWidth <= 0.0f)
        {
            maxContentWidth = FLT_MAX;
        }
        m_maxContentWidth = maxContentWidth;

        auto &d2d = D2D::Get();
        auto format = d2d.GetTextFormat(m_fontFamily);
        m_textLayout = D2D::MakeTextLayout(m_text, format, m_maxContentWidth, FLT_MAX);
        if (!m_textLayout)
        {
            return;
        }

        // tooltip 必须折行，否则长文本会撑出屏幕
        m_textLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
        if (!m_fontFamily.empty())
        {
            m_textLayout->SetFontFamilyName(m_fontFamily.c_str(), { 0, INT_MAX });
        }
    }

    Size ToolTipView::Prepare(const std::wstring &text, float maxWidth)
    {
        m_text = text;

        const auto padding = Padding();
        const float paddingX = padding[gui::Edge::Left].Value() + padding[gui::Edge::Right].Value();
        const float paddingY = padding[gui::Edge::Top].Value() + padding[gui::Edge::Bottom].Value();
        // BorderThickness 是等边厚度；边框盒宽高 = 文本 + padding + 两侧 border
        const float border = BorderThickness() * 2.0f;

        const float contentMax = maxWidth > 0.0f
            ? std::max(1.0f, maxWidth - paddingX - border)
            : FLT_MAX;
        MakeTextLayout(contentMax);

        float textWidth = 0.0f;
        float textHeight = 0.0f;
        if (m_textLayout)
        {
            DWRITE_TEXT_METRICS metrics{};
            m_textLayout->GetMetrics(&metrics);
            textWidth = std::ceil(metrics.width);
            textHeight = std::ceil(metrics.height);
        }

        const Size size{ textWidth + paddingX + border, textHeight + paddingY + border };

        // 显式设定尺寸：浮层里不需要再依赖 measure，宿主也能直接拿到定位所需大小
        Width(DimensionValue::Point(size.Width));
        Height(DimensionValue::Point(size.Height));
        InvalidateRender();

        return size;
    }

    Size ToolTipView::MeasureOverride(const MeasureConstraints &constraints)
    {
        const float available = constraints.Available.Width;
        const float maxWidth = available > 0.0f && std::isfinite(available)
            ? available
            : m_maxContentWidth;

        if (!m_textLayout)
        {
            MakeTextLayout(maxWidth);
        }
        if (!m_textLayout)
        {
            return {};
        }

        // constraints.Available 已经是内容区约束，这里返回的也是内容区尺寸
        DWRITE_TEXT_METRICS metrics{};
        m_textLayout->GetMetrics(&metrics);
        return { std::ceil(metrics.width), std::ceil(metrics.height) };
    }

    void ToolTipView::RenderOverride()
    {
        const Size content = ContentSize();
        if (content.Width <= 0.0f || content.Height <= 0.0f)
        {
            return;
        }

        if (!m_textLayout)
        {
            MakeTextLayout(content.Width);
        }
        if (!m_textLayout)
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
        if (!draw)
        {
            return;
        }

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(Foreground()), brush.GetAddressOf());
        draw->DrawTextLayout({ 0.0f, 0.0f }, m_textLayout.Get(), brush.Get());
    }

} // namespace gui
