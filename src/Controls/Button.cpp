#include "gui/Controls/Button.h"
#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"

#include <windows.ui.composition.interop.h>

#include <algorithm>
#include <cmath>

namespace gui
{
    const DependencyProperty& Button::TextProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, Button>(L"Text", L"", [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_text = c.GetValue<std::wstring>(TextProperty()); c.MakeTextLayout(); c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Button::FontSizeProperty()
    {
        static const auto p = DependencyProperty::Register<float, Button>(L"FontSize", 14.0f, [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_fontSize = c.GetValue<float>(FontSizeProperty());
            if (c.m_textLayout) c.m_textLayout->SetFontSize(c.m_fontSize, { 0, INT_MAX }); c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Button::FontWeightProperty()
    {
        static const auto p = DependencyProperty::Register<gui::FontWeight, Button>(L"FontWeight", gui::FontWeight::Normal, [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_fontWeight = c.GetValue<gui::FontWeight>(FontWeightProperty());
            if (c.m_textLayout) c.m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(c.m_fontWeight), { 0, INT_MAX }); c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Button::FontFamilyProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, Button>(L"FontFamily", L"", [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_fontFamily = c.GetValue<std::wstring>(FontFamilyProperty()); c.MakeTextLayout(); c.InvalidateMeasure(); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Button::ForegroundProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Button>(L"Foreground", Color{ 0xE4, 0, 0, 0 }, [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_foreground = c.GetValue<Color>(ForegroundProperty()); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Button::AccentProperty()
    {
        static const auto p = DependencyProperty::Register<bool, Button>(L"Accent", false, [](DependencyObject& d, const DependencyPropertyChangedEventArgs&) {
            auto& c = static_cast<Button&>(d); c.m_accent = c.GetValue<bool>(AccentProperty()); c.ApplyFluentStyle();
        }); return p;
    }
    //====================================================================
    // 构造 / 析构
    //====================================================================

    Button::Button()
    {
        // 默认外观由 Fluent 四态样式表驱动（gui/Theme/Fluent.h），
        // 状态切换只改伪类，不再逐项算颜色。
        Padding(gui::LengthThickness{
            gui::LengthValue::Point(fluent::ButtonPadding.Left),
            gui::LengthValue::Point(fluent::ButtonPadding.Top),
            gui::LengthValue::Point(fluent::ButtonPadding.Right),
            gui::LengthValue::Point(fluent::ButtonPadding.Bottom) });
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ControlCornerRadius);
        // WinUI 的 Button 默认 MinWidth 为 0：宽度完全由内边距 + 文案决定
        MinWidth(DimensionValue::Auto());
        MinHeight(DimensionValue::Point(fluent::ControlMinHeight));
        ApplyFluentStyle();
    }

    void Button::ApplyFluentStyle()
    {
        ApplyTypeDefaultStyle(fluent::ButtonStyle(m_accent));
        UpdateForegroundDefault();
        // 前景色属于自绘内容，强调色切换后必须重画文案
        InvalidateRender();
    }

    void Button::ApplyThemeDefaults()
    {
        // 四态背景 / 描边与状态前景色都写默认值层；用户设置的本地值仍然优先。
        ApplyTypeDefaultStyle(fluent::ButtonStyle(m_accent));
        UpdateForegroundDefault();
    }

    void Button::UpdateForegroundDefault()
    {
        // 状态色写入默认值层：用户设过本地 Foreground 时有效值不变，
        // 未设置时 DP 回调会更新 m_foreground 并按需触发重绘。
        SetDefaultValue(ForegroundProperty(), fluent::ButtonStateColors(m_accent, IsEnabled(),
            HasPseudoClass(PseudoClass::Pressed),
            HasPseudoClass(PseudoClass::PointerOver)).foreground);
    }

    Color Button::CurrentForeground() const
    {
        // 保持既有语义：禁用态固定使用 Fluent 禁用色，即使用户设置过 Foreground。
        if (!IsEnabled())
        {
            return fluent::ButtonStateColors(m_accent, false, false, false).foreground;
        }
        // m_foreground 已由 DP 回调解析好（本地值 > 状态默认值），绘制无需再判断来源。
        return m_foreground;
    }

    void Button::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        (void)value;
        (void)on;
        UpdateForegroundDefault();
        // 只有文案颜色真的变化时才重画；背景 / 描边由样式层直接同步到合成视觉。
        if (!m_hasDrawnForeground || !fluent::SameColor(CurrentForeground(), m_lastDrawnForeground))
        {
            InvalidateRender();
        }
    }

    HCURSOR Button::CursorOverride(Point pointInRoot) const
    {
        (void)pointInRoot;
        // WinUI 的按钮悬停即显示手型光标；禁用时不指定，交回系统默认
        return IsEnabled() ? ::LoadCursorW(nullptr, IDC_HAND) : nullptr;
    }

    Button::~Button() = default;

    //====================================================================
    // 文案 / 文案样式
    //====================================================================

    void Button::Text(std::wstring value) { SetValue(TextProperty(), std::move(value)); }

    void Button::FontSize(float value)
    {
        SetValue(FontSizeProperty(), value);
    }

    void Button::FontWeight(gui::FontWeight value)
    {
        SetValue(FontWeightProperty(), value);
    }

    void Button::Accent(bool value)
    {
        SetValue(AccentProperty(), value);
    }

    void Button::FontFamily(std::wstring value)
    {
        SetValue(FontFamilyProperty(), std::move(value));
    }

    void Button::Foreground(Color value)
    {
        SetValue(ForegroundProperty(), value);
    }

    //====================================================================
    // Click 事件订阅
    //====================================================================

    winrt::event_token Button::Click(winrt::delegate<> e)
    {
        return m_clickEvent.add(std::move(e));
    }

    void Button::Click(winrt::event_token token)
    {
        m_clickEvent.remove(token);
    }

    //====================================================================
    // DWrite 文本布局（测量 + 绘制共用）
    //====================================================================

    void Button::MakeTextLayout()
    {
        auto& d2d = D2D::Get();
        auto format = d2d.GetTextFormat(m_fontFamily);
        m_textLayout = D2D::MakeTextLayout(m_text, format);
        if (!m_textLayout)
        {
            return;
        }
        m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
        if (!m_fontFamily.empty())
        {
            // format 已绑对应集合；这句在同一集合内指定具体族名
            m_textLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
        }
    }

    //====================================================================
    // Measure
    //
    // 优先用 DWrite 精确测量；布局尚未建好（D2D 未初始化 / 空文案）时退回经验估算，
    // 保证按钮在任何阶段都有合理的期望尺寸。
    //====================================================================

    Size Button::MeasureOverride(const MeasureConstraints& constraints)
    {
        const Size availableSize = constraints.Available;
        float w = 0.0f;
        float h = 0.0f;

        if (m_textLayout)
        {
            DWRITE_TEXT_METRICS m{};
            m_textLayout->GetMetrics(&m);
            w = std::ceil(m.width);
            h = std::ceil(m.height);
        }
        else
        {
            // 回退：ASCII 8px / 其他 14px，行高 18px
            for (wchar_t c : m_text)
            {
                w += (c > 0x7F) ? 14.0f : 8.0f;
            }
            h = 18.0f;
        }

        // availableSize 是父容器给的上限（已是内容区，扣过 padding），不能超过
        if (availableSize.Width > 0.0f)  w = std::min(w, static_cast<float>(availableSize.Width));
        if (availableSize.Height > 0.0f) h = std::min(h, static_cast<float>(availableSize.Height));

        return Size{ w, h };
    }

    //====================================================================
    // Render：D2D 画文案，在内容区（padding 内）水平 / 垂直居中
    //====================================================================

    void Button::RenderOverride()
    {
        // 背景已由样式层在 Control::Render 里按伪类状态同步，这里只画文案
        if (!m_textLayout)
        {
            return;
        }

        // 内容区尺寸 = 控件实际尺寸扣掉 padding，与 m_visual（内容视觉）的尺寸一致
        const Size content = ContentSize();
        if (content.Width <= 0.f || content.Height <= 0.f)
        {
            return;
        }
        auto ww = std::roundf(content.Width * DpiScale());
        auto hh = std::roundf(content.Height * DpiScale());

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
        if (!draw)
        {
            return;
        }

        // 文案在内容区内居中
        DWRITE_TEXT_METRICS tm{};
        m_textLayout->GetMetrics(&tm);
        const float x = (content.Width - tm.width) * 0.5f;
        const float y = (content.Height - tm.height) * 0.5f;

        // 前景：启用状态 / 用户覆盖 / 伪类状态共同决定，由控件自己解析
        const Color fg = CurrentForeground();
        m_lastDrawnForeground = fg;
        m_hasDrawnForeground = true;

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(fg), brush.GetAddressOf());
        draw->DrawTextLayout({ x, y }, m_textLayout.Get(), brush.Get());
    }

    //====================================================================
    // 指针事件 —— 状态机驱动
    //
    // 规则见 Button.h 注释。关键点：
    //   * 按下由宿主捕获指针，保证拖出控件也能收到 Released
    //   * Released 时只有"先按下 → 最后在按钮内抬起"才触发 Click
    //   * IsEnabled = false 时基类 RaisePointer 已经拦截，不会调用到这里
    //====================================================================

    void Button::OnPointerPressed(PointerArgs &args)
    {
        (void)args;
        SetPseudoClass(PseudoClass::Pressed, true);
    }

    void Button::OnPointerMoved(PointerArgs &args)
    {
        SetPseudoClass(PseudoClass::PointerOver, IsInBounds(args.Position));
    }

    void Button::OnPointerReleased(PointerArgs &args)
    {
        // 只有"按下 → 在按钮内抬起"才算 Click
        const bool wasPressed = HasPseudoClass(PseudoClass::Pressed);
        const bool releasedInside = IsInBounds(args.Position);

        SetPseudoClass(PseudoClass::Pressed, false);
        SetPseudoClass(PseudoClass::PointerOver, releasedInside); // 抬起后若仍在按钮内，保持 hover

        if (wasPressed && releasedInside)
        {
            m_clickEvent();
        }
    }

    //====================================================================
    // 辅助
    //====================================================================

    bool Button::IsInBounds(Point pointLocal) const
    {
        // 右 / 下边界取开区间：相邻兄弟控件共用边界线，若两侧都算“在内”，
        // 指针从上一个控件滑入下一个控件时，旧控件会收到一条“仍在内部”的离开事件而残留 hover
        return pointLocal.X >= 0.0f && pointLocal.X < static_cast<float>(ActualWidth())
            && pointLocal.Y >= 0.0f && pointLocal.Y < static_cast<float>(ActualHeight());
    }

} // namespace gui
