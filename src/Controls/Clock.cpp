#include "gui/Controls/Clock.h"

#include "gui/Rendering/D2D.h"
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

    //====================================================================
    // 构造 / 析构
    //====================================================================

    Clock::Clock()
    {
        // 默认 180x180 的正方形表盘；调用方可用 Size/Width/Height 覆盖
        PreferredWidth(180.0);
        PreferredHeight(180.0);
    }

    Clock::~Clock()
    {
        StopTimer();
    }

    //====================================================================
    // 外观
    //====================================================================

    void Clock::DialColor(Color value)
    {
        m_dialColor = value;
        InvalidateRender();
    }

    void Clock::TickColor(Color value)
    {
        m_tickColor = value;
        InvalidateRender();
    }

    void Clock::HandColor(Color value)
    {
        m_handColor = value;
        InvalidateRender();
    }

    void Clock::SecondHandColor(Color value)
    {
        m_secondHandColor = value;
        InvalidateRender();
    }

    void Clock::ShowSecondHand(bool value)
    {
        if (m_showSecondHand == value)
        {
            return;
        }
        m_showSecondHand = value;
        InvalidateRender();
    }

    //====================================================================
    // 刷新
    //====================================================================

    void Clock::RefreshInterval(uint32_t ms)
    {
        if (ms == 0 || ms == m_intervalMs)
        {
            return;
        }
        m_intervalMs = ms;
        if (m_timerId)
        {
            StopTimer();
            StartTimer();
        }
    }

    void Clock::StartTimer()
    {
        if (m_timerId || !m_uiHost)
        {
            return;
        }
        // 回调里不持有 shared_ptr，控件销毁 / 脱离后定时器随之注销。
        // 用 weak_ptr<Clock>（而不是 Control）才能在回调里访问 protected 的 InvalidateRender。
        std::weak_ptr<Clock> weak = std::static_pointer_cast<Clock>(weak_from_this().lock());
        m_timerId = m_uiHost->RegisterTimer(m_intervalMs, [weak] {
            if (auto self = weak.lock())
            {
                self->InvalidateRender();
            }
        });
    }

    void Clock::StopTimer()
    {
        if (m_timerId && m_uiHost)
        {
            m_uiHost->UnregisterTimer(m_timerId);
        }
        m_timerId = 0;
    }

    void Clock::OnAttached()
    {
        StartTimer();
        InvalidateRender();
    }

    void Clock::OnDetached()
    {
        StopTimer();
    }

    //====================================================================
    // 布局：保持正圆
    //====================================================================

    Size Clock::MeasureOverride(Size availableSize)
    {
        float side = std::min(availableSize.Width, availableSize.Height);
        if (!(side > 0.0f))
        {
            side = 180.0f;  // 约束未知时给默认尺寸
        }
        return Size{ side, side };
    }

    //====================================================================
    // 渲染：表盘 + 刻度 + 三根指针
    //====================================================================

    void Clock::RenderOverride()
    {
        const int pxW = static_cast<int>(ActualWidth());
        const int pxH = static_cast<int>(ActualHeight());
        if (pxW <= 0 || pxH <= 0)
        {
            return;
        }

        if (!m_surface)
        {
            auto d2d = D2D::Get();
            m_surface = d2d.CreateDrawingSurface(m_visual.Compositor(),
                                                  static_cast<float>(pxW), static_cast<float>(pxH));
            auto brush = m_visual.Compositor().CreateSurfaceBrush(m_surface);
            m_visual.Brush(brush);
        }
        else
        {
            auto sz = m_surface.SizeInt32();
            if (sz.Width != pxW || sz.Height != pxH)
            {
                m_surface.Resize({ pxW, pxH });
            }
        }

        auto s = m_surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>();
        Microsoft::WRL::ComPtr<ID2D1DeviceContext> ctx;
        POINT offset{};
        s->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext),
                     reinterpret_cast<void **>(ctx.GetAddressOf()), &offset);
        ctx->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(offset.x),
                                                         static_cast<float>(offset.y)));
        ctx->Clear(0);  // 表盘只画表盘，窗口 / 容器的背景由外层负责

        const float cx = static_cast<float>(pxW) * 0.5f;
        const float cy = static_cast<float>(pxH) * 0.5f;
        const float r = std::min(cx, cy) - 2.0f;  // 留 2px 给外圈
        if (r <= 0.0f)
        {
            s->EndDraw();
            return;
        }

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        ctx->CreateSolidColorBrush(Colors::ToD2DColor(m_dialColor), brush.GetAddressOf());

        // 表盘 + 外圈
        const D2D1_ELLIPSE dial = D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r);
        ctx->FillEllipse(dial, brush.Get());
        brush->SetColor(Colors::ToD2DColor(m_tickColor));
        ctx->DrawEllipse(dial, brush.Get(), std::max(2.0f, r * 0.03f));

        // 刻度：60 根，整点 5 根加长加粗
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

        s->EndDraw();
    }

} // namespace gui
