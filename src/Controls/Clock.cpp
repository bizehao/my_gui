#include "gui/Controls/Clock.h"

#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <windows.h>
#include <windows.ui.composition.interop.h>

#include <algorithm>
#include <cmath>

namespace gui
{
    namespace
    {
        constexpr float kPi = 3.14159265358979323846f;
    }

    const DependencyProperty& Clock::DialColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Clock>(L"DialColor", fluent::ClockDialFill, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_dialColor = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Clock::TickColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Clock>(L"TickColor", fluent::ClockTickFill, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_tickColor = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Clock::HandColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Clock>(L"HandColor", fluent::ClockHandFill, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_handColor = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Clock::SecondHandColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, Clock>(L"SecondHandColor", fluent::ClockSecondHandFill, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_secondHandColor = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Clock::ShowSecondHandProperty()
    {
        static const auto p = DependencyProperty::Register<bool, Clock>(L"ShowSecondHand", true, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_showSecondHand = std::any_cast<bool>(e.NewValue); c.InvalidateRender();
        }); return p;
    }
    const DependencyProperty& Clock::RefreshIntervalProperty()
    {
        static const auto p = DependencyProperty::Register<uint32_t, Clock>(L"RefreshInterval", 200u, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
            auto& c = static_cast<Clock&>(d); c.m_intervalMs = std::any_cast<uint32_t>(e.NewValue);
            // 间隔变了要按新周期重开定时器（未挂载时 m_timer 为空，StartTimer 会在 OnAttached 里补上）
            if (c.m_timer) { c.StopTimer(); c.StartTimer(); }
        }); return p;
    }

    //====================================================================
    // 构造 / 析构
    //====================================================================

    Clock::Clock()
    {
        // 默认取 Fluent 的卡片 / 正文色 / 强调色；调用方 setter 会整体覆盖
        m_dialColor = fluent::ClockDialFill;
        m_dialStrokeColor = fluent::ClockDialStroke;
        m_tickColor = fluent::ClockTickFill;
        m_handColor = fluent::ClockHandFill;
        m_secondHandColor = fluent::ClockSecondHandFill;

        // 默认 180x180 的正方形表盘；调用方可用 Size/Width/Height 覆盖
        Width(DimensionValue::Point(fluent::ClockDefaultSize));
        Height(DimensionValue::Point(fluent::ClockDefaultSize));
    }

    Clock::~Clock()
    {
        StopTimer();
    }

    void Clock::ApplyThemeDefaults()
    {
        // 表盘描边尚未暴露为依赖属性，直接跟随主题；
        // 其余颜色只更新默认值层，用户设置过的本地值不会被覆盖。
        m_dialStrokeColor = fluent::ClockDialStroke;
        SetDefaultValue(DialColorProperty(), fluent::ClockDialFill);
        SetDefaultValue(TickColorProperty(), fluent::ClockTickFill);
        SetDefaultValue(HandColorProperty(), fluent::ClockHandFill);
        SetDefaultValue(SecondHandColorProperty(), fluent::ClockSecondHandFill);
    }

    //====================================================================
    // 外观
    //====================================================================

    void Clock::DialColor(Color value)
    {
        SetValue(DialColorProperty(), value);
    }

    void Clock::TickColor(Color value)
    {
        SetValue(TickColorProperty(), value);
    }

    void Clock::HandColor(Color value)
    {
        SetValue(HandColorProperty(), value);
    }

    void Clock::SecondHandColor(Color value)
    {
        SetValue(SecondHandColorProperty(), value);
    }

    void Clock::ShowSecondHand(bool value)
    {
        SetValue(ShowSecondHandProperty(), value);
    }

    //====================================================================
    // 刷新
    //====================================================================

    void Clock::RefreshInterval(uint32_t ms)
    {
        // 0 是非法间隔：忽略，保持原值（与依赖属性改造前一致）
        if (ms == 0)
        {
            return;
        }
        SetValue(RefreshIntervalProperty(), ms);
    }

    void Clock::StartTimer()
    {
        if (m_timer || !IsAttached())
        {
            return;
        }
        // 回调里不持有 shared_ptr，控件销毁 / 脱离后定时器随之停止。
        // 用 weak_ptr<Clock>（而不是 Control）才能在回调里访问 protected 的 InvalidateRender。
        std::weak_ptr<Clock> weak = std::static_pointer_cast<Clock>(weak_from_this().lock());
        m_timer.Start(m_intervalMs, [weak] {
            if (auto self = weak.lock())
            {
                self->InvalidateRender();
            }
        });
    }

    void Clock::StopTimer()
    {
        m_timer.Stop();
    }

    void Clock::OnAttached()
    {
        StartTimer();
    }

    void Clock::OnDetached()
    {
        StopTimer();
    }

    //====================================================================
    // 布局：保持正圆
    //====================================================================

    Size Clock::MeasureOverride(const MeasureConstraints& constraints)
    {
        const Size availableSize = constraints.Available;
        float side = std::min(availableSize.Width, availableSize.Height);
        if (!std::isfinite(side) || !(side > 0.0f))
        {
            side = fluent::ClockDefaultSize; // 约束未知时给默认尺寸
        }
        return Size{ side, side };
    }

    //====================================================================
    // 渲染：表盘 + 刻度 + 三根指针
    //====================================================================

    void Clock::RenderOverride()
    {
        const auto [widthDip, heightDip] = ContentSize();
        if (widthDip <= 0.f || heightDip <= 0.f)
        {
            return;
        }

        // 创建 / 缩放绘制表面、BeginDraw / EndDraw、擦透明都由作用域统一处理
        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, widthDip, heightDip, DpiScale());
        if (!draw)
        {
            return;
        }
        ID2D1DeviceContext* ctx = draw.Context();

        const float cx = widthDip * 0.5f;
        const float cy = heightDip * 0.5f;
        // 留出外圈描边的空间，避免被绘制表面裁掉
        const float r = std::min(cx, cy) - fluent::ClockDialInset;
        if (r <= 0.0f)
        {
            return;
        }

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        ctx->CreateSolidColorBrush(Colors::ToD2DColor(m_dialColor), brush.GetAddressOf());

        // 表盘 + 外圈（1px 卡片描边）
        const D2D1_ELLIPSE dial = D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r);
        ctx->FillEllipse(dial, brush.Get());
        brush->SetColor(Colors::ToD2DColor(m_dialStrokeColor));
        ctx->DrawEllipse(dial, brush.Get(), fluent::ClockDialStrokeThickness);

        // 刻度：60 根，整点 5 根加长加粗
        brush->SetColor(Colors::ToD2DColor(m_tickColor));
        for (int i = 0; i < 60; ++i)
        {
            const float angle = static_cast<float>(i) * 6.0f * kPi / 180.0f;
            const float dx = std::sin(angle);
            const float dy = -std::cos(angle);  // 12 点方向为 -Y
            const bool major = (i % 5) == 0;
            const float inner = r * (major ? 0.84f : 0.90f);
            const float outer = r * 0.94f;
            const float width = major ? std::max(2.0f, r * 0.035f)
                                      : std::max(1.0f, r * 0.015f);
            ctx->DrawLine(D2D1::Point2F(cx + dx * inner, cy + dy * inner),
                          D2D1::Point2F(cx + dx * outer, cy + dy * outer),
                          brush.Get(), width);
        }

        // 当前本地时间；turns 为 0 时指向 12 点，1 表示走满一圈
        SYSTEMTIME st{};
        ::GetLocalTime(&st);
        const float sec = static_cast<float>(st.wSecond) +
                          static_cast<float>(st.wMilliseconds) * 0.001f;
        const float minute = static_cast<float>(st.wMinute) + sec / 60.0f;
        const float hour = static_cast<float>(st.wHour % 12) + minute / 60.0f;

        auto drawHand = [&](float turns, float length, float width, Color color, float tail) {
            const float angle = turns * 2.0f * kPi;
            const float dx = std::sin(angle);
            const float dy = -std::cos(angle);
            brush->SetColor(Colors::ToD2DColor(color));
            ctx->DrawLine(D2D1::Point2F(cx - dx * tail, cy - dy * tail),
                          D2D1::Point2F(cx + dx * length, cy + dy * length),
                          brush.Get(), width);
        };

        drawHand(hour / 12.0f, r * 0.50f, std::max(3.0f, r * 0.05f), m_handColor, r * 0.08f);
        drawHand(minute / 60.0f, r * 0.72f, std::max(2.0f, r * 0.035f), m_handColor, r * 0.10f);
        if (m_showSecondHand)
        {
            drawHand(sec / 60.0f, r * 0.82f, std::max(1.0f, r * 0.018f),
                     m_secondHandColor, r * 0.18f);
        }

        // 中心轴
        brush->SetColor(Colors::ToD2DColor(m_handColor));
        const float cap = std::max(3.0f, r * 0.05f);
        ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), cap, cap), brush.Get());
        if (m_showSecondHand)
        {
            brush->SetColor(Colors::ToD2DColor(m_secondHandColor));
            const float dot = std::max(1.5f, r * 0.022f);
            ctx->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), dot, dot), brush.Get());
        }
    }

} // namespace gui
