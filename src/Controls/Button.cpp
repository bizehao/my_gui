#include "gui/Controls/Button.h"
#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"

#include <windows.ui.composition.interop.h>

#include <algorithm>
#include <cmath>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    Button::Button()
    {
        // 默认外观对齐 WinUI 3（Fluent 2 浅色主题）的 Button：
        //   ControlFillColorDefault #B3FFFFFF / ControlStrokeColorDefault #0F000000
        //   ControlCornerRadius 4 / ButtonPadding 11,5,11,6 / ControlMinHeight 32
        Background(Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF));
        BorderColor(Colors::FromArgb(0x0F, 0x00, 0x00, 0x00));
        BorderThickness(Thickness{ 1.0f });
        CornerRadius(4.0f);
        Padding(Thickness{ 11.0f, 5.0f, 11.0f, 6.0f });
        MinWidth(32.0);
        MinHeight(32.0);
    }

    Button::~Button() = default;

    //====================================================================
    // 文案 / 文案样式
    //====================================================================

    void Button::Text(const std::wstring &value)
    {
        if (m_text == value)
        {
            return;
        }
        m_text = value;
        MakeTextLayout();
        InvalidateMeasure();   // 文案长度变了 → 期望尺寸可能变
        InvalidateRender();    // 文案内容变了 → 必须重画 surface
    }

    void Button::FontSize(float value)
    {
        if (m_fontSize == value)
        {
            return;
        }
        m_fontSize = value;
        if (m_textLayout)
        {
            m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        }
        InvalidateMeasure();
        InvalidateRender();
    }

    void Button::FontFamily(const std::wstring &value)
    {
        if (m_fontFamily == value)
        {
            return;
        }
        m_fontFamily = value;
        // 族名可能意味着换字体集合（图标字体），只改 layout 上的族名不够，重建 layout
        MakeTextLayout();
        InvalidateMeasure();
        InvalidateRender();
    }

    void Button::Foreground(Color value)
    {
        if (m_foreground == value)
        {
            return;
        }
        m_foreground = value;
        InvalidateRender();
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
        auto d2d = D2D::Get();
        if (!d2d.dwriteFactory)
        {
            return;
        }
        auto format = d2d.GetTextFormat(m_fontFamily);
        d2d.dwriteFactory->CreateTextLayout(
            m_text.data(), static_cast<UINT32>(m_text.length()),
            format, FLT_MAX, FLT_MAX,
            m_textLayout.ReleaseAndGetAddressOf());
        if (!m_textLayout)
        {
            return;
        }
        m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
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

    Size Button::MeasureOverride(Size availableSize)
    {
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
        // IsEnabled / 状态变化只调了 InvalidateRender，不会走到指针处理器；
        // 这里在每次重绘前同步一次背景色，保证禁用态也能正确显示
        UpdateVisualState();

        if (!m_textLayout)
        {
            return;
        }

        // 内容区尺寸 = 控件实际尺寸扣掉 padding，与 m_visual（内容视觉）的尺寸一致
        const auto pad = Padding();
        const float contentW = std::max(0.0f,
            static_cast<float>(ActualWidth()) - static_cast<float>(pad.Left + pad.Right));
        const float contentH = std::max(0.0f,
            static_cast<float>(ActualHeight()) - static_cast<float>(pad.Top + pad.Bottom));

        const int pxW = static_cast<int>(contentW);
        const int pxH = static_cast<int>(contentH);
        if (pxW <= 0 || pxH <= 0)
        {
            return;
        }

        // 创建 / 按需 resize 绘制表面，并把它设为内容视觉的画刷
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
        ctx->Clear(0);  // surface 只画文案，背景由 chrome 负责

        // 文案在内容区内居中
        DWRITE_TEXT_METRICS tm{};
        m_textLayout->GetMetrics(&tm);
        const float x = (static_cast<float>(pxW) - tm.width) * 0.5f;
        const float y = (static_cast<float>(pxH) - tm.height) * 0.5f;

        // 禁用态把文案派生为灰色，不覆盖用户设定的 m_foreground
        const Color fg = IsEnabled()
            ? m_foreground
            : Colors::FromArgb(0x5C, 0x00, 0x00, 0x00);  // TextFillColorDisabled（浅色）

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        ctx->CreateSolidColorBrush(Colors::ToD2DColor(fg), brush.GetAddressOf());
        ctx->DrawTextLayout({ x, y }, m_textLayout.Get(), brush.Get());
        s->EndDraw();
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
        m_pressed = true;
        UpdateVisualState();
    }

    void Button::OnPointerMoved(PointerArgs &args)
    {
        m_hovered = IsInBounds(args.Position);
        UpdateVisualState();
    }

    void Button::OnPointerReleased(PointerArgs &args)
    {
        // 只有"按下 → 在按钮内抬起"才算 Click
        const bool wasPressed = m_pressed;
        const bool releasedInside = IsInBounds(args.Position);

        m_pressed = false;
        m_hovered = releasedInside;   // 抬起后若仍在按钮内，保持 hover
        UpdateVisualState();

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
        return pointLocal.X >= 0.0f && pointLocal.X <= static_cast<float>(ActualWidth())
            && pointLocal.Y >= 0.0f && pointLocal.Y <= static_cast<float>(ActualHeight());
    }

    void Button::UpdateVisualState()
    {
        // 常态基准直接从 Background() getter 取（永远是用户设定的原色，
        // 因为状态切换只改画刷、不写属性）；再按状态派生临时色。
        const Color base = Background();
        Color bg;
        if (!IsEnabled())
        {
            // 禁用：向 Fluent 的 ControlFillColorDisabled 靠拢，呈现褪色 / 半透明的灰
            bg = Colors::Lerp(base, Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9), 0.65f);
        }
        else if (m_pressed && m_hovered)
        {
            bg = Colors::Darken(base, 0.18f);  // 按下：明显更深
        }
        else if (m_hovered)
        {
            bg = Colors::Darken(base, 0.06f);  // 悬停：略深（WinUI 是压暗而不是提亮）
        }
        else
        {
            bg = base;                          // 常态
        }

        // 只改合成画刷，不写 m_background：状态切换不污染属性，离开状态即恢复原色。
        m_backgroundBrush.Color(bg);
    }

} // namespace gui
