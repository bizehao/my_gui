#include "gui/Controls/TextBox.h"
#include "gui/Rendering/D2D.h"
#include "gui/Util/Colors.h"
#include "gui/Core/App.h"

#include <windows.ui.composition.interop.h>
#include <imm.h>
#include <cmath>
#include <algorithm>
#include <utility>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    TextBox::TextBox()
    {
        // 默认外观对齐 WinUI 3 输入框：浅色填充 + 1px 描边 + 4px 圆角，
        // 悬停 / 禁用只切伪类，聚焦时底部再补一条 2px 强调色线。
        ApplyTypeDefaultStyle(fluent::TextBoxStyle());
        BorderThickness(fluent::ControlBorderThickness);
        CornerRadius(fluent::ControlCornerRadius);
        Padding(LengthThickness{
            LengthValue::Point(fluent::TextBoxPadding.Left),
            LengthValue::Point(fluent::TextBoxPadding.Top),
            LengthValue::Point(fluent::TextBoxPadding.Right),
            LengthValue::Point(fluent::TextBoxPadding.Bottom) });
        MinHeight(DimensionValue::Point(fluent::TextBoxMinHeight));
    }

    TextBox::~TextBox() = default;

    const DependencyProperty &TextBox::ForegroundProperty()
    {
        static const auto p = DependencyProperty::Register<Color, TextBox>(L"Foreground", fluent::TextFillColorPrimary,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_color = c.GetValue<Color>(ForegroundProperty());
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::CaretColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, TextBox>(L"CaretColor", fluent::TextFillColorPrimary,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_caretColor = c.GetValue<Color>(CaretColorProperty());
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::SelectionBgColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, TextBox>(L"SelectionBgColor", fluent::TextBoxSelectionBackground,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_selectionBgColor = c.GetValue<Color>(SelectionBgColorProperty());
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::PlaceholderColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, TextBox>(L"PlaceholderColor", fluent::TextBoxPlaceholderForeground,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_placeholderColor = c.GetValue<Color>(PlaceholderColorProperty());
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::FocusUnderlineColorProperty()
    {
        static const auto p = DependencyProperty::Register<Color, TextBox>(L"FocusUnderlineColor", fluent::AccentFillColorDefault,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_focusUnderlineColor = c.GetValue<Color>(FocusUnderlineColorProperty());
                c.SyncFocusUnderline();
            });
        return p;
    }

    const DependencyProperty &TextBox::TextProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, TextBox>(L"Text", L"",
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_text = c.GetValue<std::wstring>(TextProperty());
                if (c.m_editingText) return;
                c.BuildLayout();
                c.m_caretIndex = std::clamp(c.m_caretIndex, 0, static_cast<int>(c.m_text.length()));
                c.m_selAnchor = c.m_caretIndex;
                c.ResetCaretPos(c.m_caretIndex);
                c.SetScrollY(c.m_scrollY);
                c.InvalidateMeasure();
                c.InvalidateRender();
                c.m_textChanged();
            });
        return p;
    }

    const DependencyProperty &TextBox::FontSizeProperty()
    {
        static const auto p = DependencyProperty::Register<float, TextBox>(L"FontSize", fluent::TextBoxFontSize,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_fontSize = c.GetValue<float>(FontSizeProperty());
                if (c.m_textLayout) c.m_textLayout->SetFontSize(c.m_fontSize, { 0, INT_MAX });
                if (c.m_placeholderLayout) c.m_placeholderLayout->SetFontSize(c.m_fontSize, { 0, INT_MAX });
                c.ResetCaretPos(c.m_caretIndex);
                c.InvalidateMeasure();
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::FontWeightProperty()
    {
        static const auto p = DependencyProperty::Register<gui::FontWeight, TextBox>(L"FontWeight", gui::FontWeight::Normal,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_fontWeight = c.GetValue<gui::FontWeight>(FontWeightProperty());
                if (c.m_textLayout) c.m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(c.m_fontWeight), { 0, INT_MAX });
                if (c.m_placeholderLayout) c.m_placeholderLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(c.m_fontWeight), { 0, INT_MAX });
                c.ResetCaretPos(c.m_caretIndex);
                c.InvalidateMeasure();
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::FontFamilyProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, TextBox>(L"FontFamily", L"",
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_fontFamily = c.GetValue<std::wstring>(FontFamilyProperty());
                // 换族名可能意味着换字体集合（图标字体自成一个集合），只改 layout 上的族名不够，
                // 那样在系统集合里找不到图标字体，会退回默认字体显示成方块
                c.BuildLayout();
                c.ResetCaretPos(c.m_caretIndex);
                c.InvalidateMeasure();
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &TextBox::PlaceholderProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, TextBox>(L"Placeholder", L"",
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<TextBox &>(d);
                c.m_placeholder = c.GetValue<std::wstring>(PlaceholderProperty());
                c.BuildLayout();
                c.InvalidateRender();
            });
        return p;
    }

    void TextBox::ApplyThemeDefaults()
    {
        // 四态背景 / 描边与自绘色都写默认值层：本地值优先，用户单独设置的项不会被覆盖。
        ApplyTypeDefaultStyle(fluent::TextBoxStyle());
        SetDefaultValue(ForegroundProperty(), fluent::TextFillColorPrimary);
        SetDefaultValue(CaretColorProperty(), fluent::TextFillColorPrimary);
        SetDefaultValue(SelectionBgColorProperty(), fluent::TextBoxSelectionBackground);
        SetDefaultValue(PlaceholderColorProperty(), fluent::TextBoxPlaceholderForeground);
        SetDefaultValue(FocusUnderlineColorProperty(), fluent::AccentFillColorDefault);
    }

    //====================================================================
    // 聚焦指示
    //====================================================================

    void TextBox::SyncFocusUnderline()
    {
        if (!IsAttached())
        {
            return;
        }

        // 禁用时不画聚焦线（禁用会强制失焦，这里再兜一层）
        const bool show = m_focused && IsEnabled();
        if (!show)
        {
            if (m_underlineVisual)
            {
                m_underlineVisual.IsVisible(false);
            }
            return;
        }

        if (!m_underlineVisual)
        {
            auto compositor = m_elementVisual.Compositor();
            m_underlineBrush = compositor.CreateColorBrush(m_focusUnderlineColor);
            m_underlineVisual = compositor.CreateSpriteVisual();
            m_underlineVisual.Brush(m_underlineBrush);
            m_elementVisual.Children().InsertAtTop(m_underlineVisual);
        }
        else
        {
            m_underlineBrush.Color(m_focusUnderlineColor);
        }

        // 合成视觉用物理像素：与 Control::ApplyLayout 对 elementVisual / contentVisual 的换算保持一致
        const float scale = DpiScale();
        const float w = static_cast<float>(ActualWidth());
        const float h = static_cast<float>(ActualHeight());
        const float thickness = fluent::TextBoxFocusUnderlineHeight;
        m_underlineVisual.Size({ w * scale, thickness * scale });
        m_underlineVisual.Offset({ 0.0f, std::max(0.0f, h - thickness) * scale, 0.0f });
        m_underlineVisual.IsVisible(true);
    }

    //====================================================================
    // 属性
    //====================================================================

    void TextBox::Text(const std::wstring& value)
    {
        SetValue(TextProperty(), value);
    }

    const std::wstring& TextBox::Text() const noexcept { return m_text; }

    void TextBox::SyncEditedText()
    {
        // 编辑路径已自行处理光标 / 排版 / 事件，这里只把缓冲写回依赖属性；
        // 回调看到 m_editingText 后只同步缓存，避免重复重排与重复 TextChanged。
        m_editingText = true;
        SetValue(TextProperty(), m_text);
        m_editingText = false;
    }

    winrt::event_token TextBox::TextChanged(winrt::delegate<> handler)
    {
        return m_textChanged.add(std::move(handler));
    }

    void TextBox::TextChanged(winrt::event_token token)
    {
        m_textChanged.remove(token);
    }

    void TextBox::FontSize(float val)
    {
        SetValue(FontSizeProperty(), val);
    }

    float TextBox::FontSize() const noexcept { return m_fontSize; }

    void TextBox::FontWeight(gui::FontWeight value)
    {
        SetValue(FontWeightProperty(), value);
    }

    gui::FontWeight TextBox::FontWeight() const noexcept { return m_fontWeight; }

    void TextBox::FontFamily(const std::wstring& val)
    {
        SetValue(FontFamilyProperty(), val);
    }

    const std::wstring& TextBox::FontFamily() const noexcept { return m_fontFamily; }

    void TextBox::Foreground(Color color)
    {
        SetValue(ForegroundProperty(), color);
    }

    Color TextBox::Foreground() const noexcept { return m_color; }

    void TextBox::Placeholder(const std::wstring& value)
    {
        SetValue(PlaceholderProperty(), value);
    }

    const std::wstring& TextBox::Placeholder() const noexcept { return m_placeholder; }

    void TextBox::PlaceholderColor(Color color) { SetValue(PlaceholderColorProperty(), color); }
    Color TextBox::PlaceholderColor() const noexcept { return m_placeholderColor; }

    void TextBox::CaretColor(Color color) { SetValue(CaretColorProperty(), color); }
    Color TextBox::CaretColor() const noexcept { return m_caretColor; }

    void TextBox::SelectionBgColor(Color color) { SetValue(SelectionBgColorProperty(), color); }
    Color TextBox::SelectionBgColor() const noexcept { return m_selectionBgColor; }

    void TextBox::FocusUnderlineColor(Color color)
    {
        SetValue(FocusUnderlineColorProperty(), color);
    }

    Color TextBox::FocusUnderlineColor() const noexcept { return m_focusUnderlineColor; }

    //====================================================================
    // 挂载 / 卸载
    //====================================================================

    void TextBox::OnAttached()
    {
        // 宿主已就绪，初次构建文本布局。测量会在后续的 measure 里完成（依赖内容区宽度）。
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        SyncFocusUnderline();
    }

    void TextBox::OnDetached()
    {
        // 卸载控件时关闭焦点，释放键盘目标 / 定时器
        Blur();
        // 视觉随宿主一并销毁，这里只需丢掉引用
        m_underlineVisual = nullptr;
        m_underlineBrush = nullptr;
    }

    void TextBox::OnPseudoClassChanged(PseudoClass value, bool on)
    {
        if (value == PseudoClass::Disabled && on) Blur();
    }

    //====================================================================
    // 焦点
    //====================================================================

    void TextBox::Focus()
    {
        if (!IsAttached() || !IsEnabled()) return;

        // SetFocus 可能同步触发窗口失焦消息。待它返回后再登记键盘目标和光标定时器。
        const auto hwnd = m_uiHost->HostHandle();
        if (hwnd && ::IsWindowVisible(hwnd) && ::GetFocus() != hwnd)
        {
            ::SetFocus(hwnd);
            if (!IsAttached() || ::GetFocus() != hwnd) return;
        }
        m_uiHost->SetKeyboardTarget(this);
        if (m_focused) return;

        m_focused = true;
        m_caretVisible = true;
        SyncFocusUnderline();

        if (!m_caretTimer)
        {
            m_caretTimer.Start(CaretBlinkMs, [this]()
            {
                if (m_dragging) return;
                m_caretVisible = !m_caretVisible;
                InvalidateRender();
            });
        }

        InvalidateRender();
    }

    void TextBox::Blur()
    {
        m_dragging = false;
        m_scrollBarDragging = false;
        if (!m_focused) return;
        m_focused = false;
        m_caretVisible = false;
        // 失焦时清掉选区：留着高亮会让人以为还能编辑
        m_selAnchor = m_caretIndex;
        if (m_uiHost)
        {
            if (m_uiHost->HostHandle())
            {
                m_uiHost->SetKeyboardTarget(nullptr);
            }
        }
        m_caretTimer.Stop();
        SyncFocusUnderline();
        InvalidateRender();
    }

    //====================================================================
    // 文本布局
    //====================================================================

    float TextBox::ContentW() const
    {
        return IsAttached() ? ContentSize().Width : 0.0f;
    }

    float TextBox::ContentH() const
    {
        return IsAttached() ? ContentSize().Height : 0.0f;
    }

    float TextBox::TextH() const
    {
        if (!m_textLayout) return 0.f;
        DWRITE_TEXT_METRICS m{};
        m_textLayout->GetMetrics(&m);
        return m.height;
    }

    float TextBox::WrapWidth() const
    {
        const float cw = ContentW();
        return cw > 0.f ? cw : FLT_MAX;
    }

    float TextBox::VCenterOffset() const
    {
        // 文本没有溢出时垂直居中（单行输入框与 WinUI 观感一致）；
        // 一旦溢出就退回顶对齐，滚动范围仍从 0 起算。
        // 取整像素：带小数的偏移会让文字发糊。
        const float visH = ContentH();
        const float textH = TextH();
        if (visH <= 0.f || textH <= 0.f || textH > visH) return 0.f;
        return std::round((visH - textH) * 0.5f);
    }

    void TextBox::BuildLayout()
    {
        D2D &d2d = D2D::Get();   // 单例引用，总是有效
        auto *factory = d2d.DWriteFactory().Get();
        if (!factory) return;   // 宿主尚未就绪时 D2D 还没初始化

        const float wrap = WrapWidth();
        auto format = d2d.GetTextFormat(m_fontFamily);

        // 主文本
        factory->CreateTextLayout(m_text.data(), static_cast<UINT32>(m_text.length()),
            format, wrap, FLT_MAX, m_textLayout.ReleaseAndGetAddressOf());
        if (m_textLayout)
        {
            m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
            m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
            if (!m_fontFamily.empty())
            {
                m_textLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
            }
        }

        // Placeholder —— 仅在需要时创建，节省内存
        if (!m_placeholder.empty())
        {
            factory->CreateTextLayout(m_placeholder.data(), static_cast<UINT32>(m_placeholder.length()),
                format, wrap, FLT_MAX, m_placeholderLayout.ReleaseAndGetAddressOf());
            if (m_placeholderLayout)
            {
                m_placeholderLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
                m_placeholderLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
                if (!m_fontFamily.empty())
                {
                    m_placeholderLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
                }
            }
        }
        else
        {
            m_placeholderLayout.Reset();
        }

        m_lastLayoutW = wrap;
    }

    Size TextBox::MeasureOverride(const MeasureConstraints& constraints)
    {
        const Size availableSize = constraints.Available;
        // 文本框默认填满约束；约束未知时退回经验尺寸
        const float width = (std::isfinite(availableSize.Width) && availableSize.Width > 0.0f)
            ? availableSize.Width : 200.0f;
        const float height = (std::isfinite(availableSize.Height) && availableSize.Height > 0.0f)
            ? availableSize.Height : 32.0f;
        return { width, height };
    }

    void TextBox::OnContentSizeChanged(Size contentSize)
    {
        (void)contentSize;
        // 布局拿到最终尺寸后：如果折行宽度变了，重建文本布局
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        SetScrollY(m_scrollY);
    }

    void TextBox::OnVisualSizeChanged()
    {
        // 尺寸变化（含 DPI 变化）后重新摆放下划线
        SyncFocusUnderline();
    }

    //====================================================================
    // 光标 / 选区
    //====================================================================

    void TextBox::ResetCaretPos(int textIndex)
    {
        // 文本为空时没有 textLayout（只有占位符布局），光标固定在起点，
        // 行高取占位符的文本度量，保证空输入框聚焦后也能看到插入符
        if (!m_textLayout)
        {
            m_caretPos = { 0.f, 0.f };
            m_caretHeight = 0.f;
            DWRITE_TEXT_METRICS metrics{};
            if (m_placeholderLayout && SUCCEEDED(m_placeholderLayout->GetMetrics(&metrics)))
            {
                m_caretHeight = metrics.height;
            }
            m_caretVisible = true;
            return;
        }
        FLOAT cx{ 0.f }, cy{ 0.f };
        DWRITE_HIT_TEST_METRICS hm{};
        // isTrailingHit 传 FALSE，取字符的前导边
        m_textLayout->HitTestTextPosition(textIndex, FALSE, &cx, &cy, &hm);
        m_caretPos.x = cx;
        m_caretPos.y = cy;
        m_caretHeight = hm.height;
        m_caretVisible = true;
    }

    int TextBox::HitTextIndex(Point pointInRoot) const
    {
        if (!m_textLayout) return 0;
        const auto origin = PointToRoot({ m_contentBounds.X, m_contentBounds.Y });
        const float ox = pointInRoot.X - origin.X;
        const float oy = pointInRoot.Y - origin.Y + m_scrollY - VCenterOffset();
        BOOL isTrailingHit{ FALSE }, isInside{ FALSE };
        DWRITE_HIT_TEST_METRICS hm{};
        m_textLayout->HitTestPoint(ox, oy, &isTrailingHit, &isInside, &hm);
        int index = static_cast<int>(hm.textPosition);
        if (isTrailingHit) index += static_cast<int>(hm.length);
        return std::clamp(index, 0, static_cast<int>(m_text.length()));
    }

    void TextBox::MoveCaret(int index, bool extendSel)
    {
        m_caretIndex = std::clamp(index, 0, static_cast<int>(m_text.length()));
        if (!extendSel) m_selAnchor = m_caretIndex;
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
    }

    int TextBox::SelStart() const { return std::min(m_selAnchor, m_caretIndex); }
    int TextBox::SelEnd() const { return std::max(m_selAnchor, m_caretIndex); }
    bool TextBox::HasSelection() const { return m_selAnchor != m_caretIndex; }

    bool TextBox::DelSelection()
    {
        if (!HasSelection()) return false;
        const int start = SelStart();
        m_text.erase(start, SelEnd() - start);
        SyncEditedText();
        m_caretIndex = start;
        m_selAnchor = start;
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
        m_textChanged();
        return true;
    }

    void TextBox::InsertText(const std::wstring& val)
    {
        if (val.empty()) return;
        const int start = SelStart();
        const int count = SelEnd() - start;
        const bool changed = m_text.compare(start, count, val) != 0;
        m_text.replace(start, count, val);
        SyncEditedText();
        m_caretIndex = start + static_cast<int>(val.length());
        m_selAnchor = m_caretIndex;
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
        if (changed) m_textChanged();
    }

    void TextBox::SelectAll()
    {
        m_selAnchor = 0;
        m_caretIndex = static_cast<int>(m_text.length());
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
    }

    //====================================================================
    // 滚动
    //====================================================================

    float TextBox::MaxScrollY() const
    {
        const float over = TextH() - ContentH();
        // 不到半像素的溢出不算溢出：文本度量是小数、控件宽高被吸附到整像素，
        // 两边差个零点几是常态，那点差别根本看不见，却足以让滚动条冒出来
        return over > ScrollEps ? over : 0.f;
    }

    bool TextBox::NeedScrollBar() const
    {
        return ContentH() > 0.f && MaxScrollY() > 0.f;
    }

    float TextBox::ThumbH() const
    {
        if (!NeedScrollBar()) return 0.f;
        return std::round(std::max(ScrollThumbMinH, ContentH() * ContentH() / TextH()));
    }

    float TextBox::ThumbY() const
    {
        const float maxScroll = MaxScrollY();
        if (maxScroll <= 0.f) return 0.f;
        return std::round((ContentH() - ThumbH()) * m_scrollY / maxScroll);
    }

    void TextBox::SetScrollY(float val)
    {
        // snap 到整像素：带小数的偏移会让文本在滚动时发糊
        const float next = std::round(std::clamp(val, 0.f, MaxScrollY()));
        if (next == m_scrollY) return;
        m_scrollY = next;
        InvalidateRender();
    }

    void TextBox::ScrollCaretIntoView()
    {
        const float visH = ContentH();
        if (visH <= 0.f) return;
        if (m_caretPos.y < m_scrollY)
        {
            SetScrollY(m_caretPos.y);
        }
        else if (m_caretPos.y + m_caretHeight > m_scrollY + visH)
        {
            SetScrollY(m_caretPos.y + m_caretHeight - visH);
        }
    }

    bool TextBox::IsPosInScrollBar(Point pointInRoot) const
    {
        if (!NeedScrollBar()) return false;
        const auto [left, top] = PointToRoot({ m_contentBounds.X, m_contentBounds.Y });
        const float right = left + ContentW();
        const float bottom = top + ContentH();
        return pointInRoot.X >= right - ScrollBarW && pointInRoot.X < right
            && pointInRoot.Y >= top && pointInRoot.Y < bottom;
    }

    bool TextBox::IsPosInThumb(Point pointInRoot) const
    {
        if (!IsPosInScrollBar(pointInRoot)) return false;
        const float top = PointToRoot({ m_contentBounds.X, m_contentBounds.Y + ThumbY() }).Y;
        return pointInRoot.Y >= top && pointInRoot.Y < top + ThumbH();
    }

    //====================================================================
    // 指针输入
    //====================================================================

    void TextBox::OnPointerPressed(PointerArgs &args)
    {
        // 点在控件外：失焦 —— 让宿主把键盘目标清掉
        if (!HitTest(args.PositionInRoot))
        {
            if (m_focused) Blur();
            args.Handled = true;
            return;
        }

        // 点滚动条：不动光标 / 不改焦点态
        if (IsPosInScrollBar(args.PositionInRoot))
        {
            Focus();
            m_scrollBarDragging = true;
            m_hoverScrollBar = true;
            const float trackFree = ContentH() - ThumbH();
            if (!IsPosInThumb(args.PositionInRoot) && trackFree > 0.f)
            {
                const float contentTop = PointToRoot({ m_contentBounds.X, m_contentBounds.Y }).Y;
                SetScrollY(std::round(args.PositionInRoot.Y - contentTop - ThumbH() * 0.5f));
            }
            m_dragStartY = args.PositionInRoot.Y;
            m_dragStartScrollY = m_scrollY;
            args.Handled = true;
            return;
        }

        // 聚焦
        Focus();
        m_dragging = true;
        const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        MoveCaret(HitTextIndex(args.PositionInRoot), shift);
        args.Handled = true;
    }

    void TextBox::OnPointerMoved(PointerArgs &args)
    {
        if (m_scrollBarDragging)
        {
            const float trackFree = ContentH() - ThumbH();
            if (trackFree > 0.f)
            {
                SetScrollY(m_dragStartScrollY
                         + (args.PositionInRoot.Y - m_dragStartY) / trackFree * MaxScrollY());
            }
            args.Handled = true;
            return;
        }

        if (m_dragging)
        {
            MoveCaret(HitTextIndex(args.PositionInRoot), true);
            args.Handled = true;
            return;
        }

        // 普通 hover 态：指针是否落在滚动条上 —— 用于光标形状切换与滚动条显隐
        m_hover = HitTest(args.PositionInRoot);
        // 悬停时底色 / 描边加深（样式层的 PointerOver 态）
        SetPseudoClass(PseudoClass::PointerOver, m_hover);
        const bool hoveringBar = m_hover && IsPosInScrollBar(args.PositionInRoot);
        if (hoveringBar != m_hoverScrollBar)
        {
            m_hoverScrollBar = hoveringBar;
            InvalidateRender();
        }
    }

    void TextBox::OnPointerExited()
    {
        Control::OnPointerExited();

        // 离开输入框：滚动条 hover 与悬停光标复位
        m_hover = false;
        if (m_hoverScrollBar)
        {
            m_hoverScrollBar = false;
            InvalidateRender();
        }
    }

    void TextBox::OnPointerReleased(PointerArgs &args)
    {
        if (m_scrollBarDragging)
        {
            m_scrollBarDragging = false;
            m_hover = HitTest(args.PositionInRoot);
            SetPseudoClass(PseudoClass::PointerOver, m_hover);
            const bool hoveringBar = m_hover && IsPosInScrollBar(args.PositionInRoot);
            if (hoveringBar != m_hoverScrollBar)
            {
                m_hoverScrollBar = hoveringBar;
                InvalidateRender();
            }
            args.Handled = true;
            return;
        }
        if (!m_dragging) return;
        m_dragging = false;
        m_caretVisible = true;
        args.Handled = true;
    }

    void TextBox::OnPointerWheel(PointerWheelArgs &args)
    {
        if (!HitTest(args.PositionInRoot)) return;
        if (MaxScrollY() <= 0.f) return;
        // args.Delta 是 WHEEL_DELTA 的倍数（正 = 向上），滚轮一格通常是 ±WHEEL_DELTA。
        // 按"每格 3 行"换算，行高取光标高度，避免原来固定 0.05 系数导致一格只滚 6px
        const float lineHeight = m_caretHeight > 0.0f ? m_caretHeight : 16.0f;
        const float deltaLines = static_cast<float>(args.Delta) / static_cast<float>(WHEEL_DELTA) * 3.0f;
        SetScrollY(m_scrollY - deltaLines * lineHeight);
        args.Handled = true;
    }

    //====================================================================
    // 键盘 / IME / 窗口焦点
    //====================================================================

    void TextBox::OnKeyDown(UINT vk)
    {
        if (!m_focused) return;

        const bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const int len = static_cast<int>(m_text.length());

        if (ctrl)
        {
            if (vk == 'A') { SelectAll(); return; }
            if (vk == 'C' || vk == 'X')
            {
                if (!HasSelection()) return;
                // 简化：直接 SetClipboardData
                const std::wstring sel = m_text.substr(SelStart(), SelEnd() - SelStart());
                if (::OpenClipboard(nullptr))
                {
                    ::EmptyClipboard();
                    const size_t bytes = (sel.size() + 1) * sizeof(wchar_t);
                    HGLOBAL h = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
                    if (h)
                    {
                        wchar_t *buf = static_cast<wchar_t *>(::GlobalLock(h));
                        if (buf)
                        {
                            std::memcpy(buf, sel.c_str(), bytes);
                            ::GlobalUnlock(h);
                            ::SetClipboardData(CF_UNICODETEXT, h);
                        }
                    }
                    ::CloseClipboard();
                }
                if (vk == 'X') DelSelection();
                return;
            }
            if (vk == 'V')
            {
                if (::OpenClipboard(nullptr))
                {
                    std::wstring pasted;
                    HANDLE h = ::GetClipboardData(CF_UNICODETEXT);
                    if (h)
                    {
                        wchar_t *buf = static_cast<wchar_t *>(::GlobalLock(h));
                        if (buf)
                        {
                            pasted = buf;
                            ::GlobalUnlock(h);
                        }
                    }
                    ::CloseClipboard();
                    // \r\n → \n 归一
                    std::wstring normalized;
                    normalized.reserve(pasted.size());
                    for (size_t i = 0; i < pasted.size(); ++i)
                    {
                        if (pasted[i] == L'\r')
                        {
                            if (i + 1 < pasted.size() && pasted[i + 1] == L'\n') continue;
                            normalized.push_back(L'\n');
                        }
                        else
                        {
                            normalized.push_back(pasted[i]);
                        }
                    }
                    InsertText(normalized);
                }
                return;
            }
            return;
        }

        if (vk == VK_RETURN) { InsertText(L"\n"); return; }
        if (vk == VK_TAB) { InsertText(std::wstring(TabSpaces, L' ')); return; }

        if (vk == VK_BACK)
        {
            if (DelSelection()) return;
            if (m_caretIndex == 0) return;
            int step = 1;
            if (m_caretIndex >= 2 && m_text[m_caretIndex - 1] == L'\n' && m_text[m_caretIndex - 2] == L'\r') step = 2;
            m_text.erase(m_caretIndex - step, step);
            SyncEditedText();
            m_caretIndex -= step;
            m_selAnchor = m_caretIndex;
            BuildLayout();
            ResetCaretPos(m_caretIndex);
            ScrollCaretIntoView();
            InvalidateRender();
            m_textChanged();
            return;
        }

        if (vk == VK_DELETE)
        {
            if (DelSelection()) return;
            if (m_caretIndex >= len) return;
            int step = 1;
            if (m_caretIndex + 1 < len && m_text[m_caretIndex] == L'\r' && m_text[m_caretIndex + 1] == L'\n') step = 2;
            m_text.erase(m_caretIndex, step);
            SyncEditedText();
            BuildLayout();
            ResetCaretPos(m_caretIndex);
            ScrollCaretIntoView();
            InvalidateRender();
            m_textChanged();
            return;
        }

        if (vk == VK_LEFT)
        {
            if (!shift && HasSelection()) MoveCaret(SelStart(), false);
            else MoveCaret(m_caretIndex - 1, shift);
            return;
        }

        if (vk == VK_RIGHT)
        {
            if (!shift && HasSelection()) MoveCaret(SelEnd(), false);
            else MoveCaret(m_caretIndex + 1, shift);
            return;
        }

        if (vk == VK_UP || vk == VK_DOWN)
        {
            if (!m_textLayout) return;
            const float targetY = (vk == VK_UP ? m_caretPos.y - m_caretHeight * 0.5f
                                               : m_caretPos.y + m_caretHeight * 1.5f);
            BOOL trailing{ FALSE }, inside{ FALSE };
            DWRITE_HIT_TEST_METRICS hm{};
            m_textLayout->HitTestPoint(m_caretPos.x, targetY, &trailing, &inside, &hm);
            int index = static_cast<int>(hm.textPosition);
            if (trailing) index += static_cast<int>(hm.length);
            MoveCaret(index, shift);
            return;
        }

        if (vk == VK_HOME)
        {
            if (!m_textLayout) return;
            BOOL trailing{ FALSE }, inside{ FALSE };
            DWRITE_HIT_TEST_METRICS hm{};
            m_textLayout->HitTestPoint(0.f, m_caretPos.y, &trailing, &inside, &hm);
            MoveCaret(static_cast<int>(hm.textPosition), shift);
            return;
        }

        if (vk == VK_END)
        {
            if (!m_textLayout) return;
            BOOL trailing{ FALSE }, inside{ FALSE };
            DWRITE_HIT_TEST_METRICS hm{};
            m_textLayout->HitTestPoint(FLT_MAX, m_caretPos.y, &trailing, &inside, &hm);
            int index = static_cast<int>(hm.textPosition);
            if (trailing) index += static_cast<int>(hm.length);
            MoveCaret(index, shift);
            return;
        }

        if (vk == VK_ESCAPE)
        {
            Blur();
            return;
        }
    }

    void TextBox::OnChar(UINT code)
    {
        if (!m_focused) return;
        // 控制字符与退格交给 OnKeyDown 处理
        if (code < 0x20 || code == 0x7F) return;

        wchar_t chars[2]{ static_cast<wchar_t>(code), 0 };
        int len = 1;
        if (code > 0xFFFF)
        {
            // 代理对
            chars[0] = static_cast<wchar_t>(0xD800 + (code >> 10) - (0x10000 >> 10));
            chars[1] = static_cast<wchar_t>(0xDC00 + (code & 0x3FF));
            len = 2;
        }
        InsertText(std::wstring(chars, len));
    }

    void TextBox::OnImeStart()
    {
        if (!m_focused || !IsAttached()) return;
        HWND hwnd = m_uiHost ? m_uiHost->HostHandle() : nullptr;
        if (!hwnd) return;

        HIMC himc = ::ImmGetContext(hwnd);
        if (!himc) return;

        const float scale = DpiScale();
        // ImmSet* 使用窗口客户区的物理像素坐标；控件布局与光标位置均为 DIP
        const auto origin = PointToRoot({ m_contentBounds.X, m_contentBounds.Y });
        const LONG ox = std::lround(origin.X * scale);
        const LONG oy = std::lround((origin.Y + m_caretPos.y - m_scrollY + VCenterOffset()) * scale);
        const LONG caretW = std::lround(CaretW * scale);
        const LONG caretH = std::lround(m_caretHeight * scale);

        COMPOSITIONFORM comp{};
        comp.dwStyle = CFS_FORCE_POSITION;
        comp.ptCurrentPos = { ox, oy };
        ::ImmSetCompositionWindow(himc, &comp);

        CANDIDATEFORM cand{};
        cand.dwStyle = CFS_EXCLUDE;
        cand.ptCurrentPos = { ox, oy + caretH };
        cand.rcArea = { ox, oy, ox + caretW, oy + caretH };
        ::ImmSetCandidateWindow(himc, &cand);
        ::ImmReleaseContext(hwnd, himc);
    }

    void TextBox::OnHostBlur()
    {
        // 宿主窗口失焦 → 控件一并失焦
        Blur();
    }

    //====================================================================
    // 绘制
    //====================================================================

    void TextBox::RenderOverride()
    {
        // 绘制坐标系就是内容区（contentVisual 已按 border + padding 内缩），
        // surface 尺寸必须按内容区分配：若按控件全尺寸分配，合成器会把位图
        // 拉伸进内容视觉，绘制位置与命中/点击坐标就不再一一对应
        const float cw = ContentW();
        const float ch = ContentH();
        if (cw <= 0.0f || ch <= 0.0f) return;

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, cw, ch, DpiScale());
        if (!draw) return;

        const float ox = 0.0f;
        const float oy = 0.0f;
        const float vcOff = VCenterOffset();

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
        // 禁用态文字用 Fluent 的禁用色，其余状态用控件前景色
        const Color textColor = IsEnabled() ? m_color : fluent::TextFillColorDisabled;
        draw->CreateSolidColorBrush(Colors::ToD2DColor(textColor), brush.GetAddressOf());

        // 裁剪到内容区，滚动时溢出的文本不会画到内边距上
        draw->PushAxisAlignedClip(D2D1::RectF(ox, oy, ox + cw, oy + ch), D2D1_ANTIALIAS_MODE_ALIASED);

        // 占位文本：与 WinUI 一致，文本为空时就显示（聚焦时空光标叠在上面）
        if (m_text.empty() && m_placeholderLayout)
        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> phBrush;
            const Color phColor = IsEnabled() ? m_placeholderColor : fluent::TextFillColorDisabled;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(phColor), phBrush.GetAddressOf());
            draw->DrawTextLayout({ ox, oy + vcOff }, m_placeholderLayout.Get(), phBrush.Get(),
                D2D1_DRAW_TEXT_OPTIONS_NONE);
        }
        else if (m_textLayout)
        {
            if (m_focused && HasSelection())
            {
                // 选区底色先画在文字底下。
                // 注意：不能用 SetTransform 重置变换 —— SurfaceDrawScope 的变换带着
                // surface 在图集里的像素偏移，覆盖掉会把文字画到 surface 之外（表现为选中后文字消失）。
                // 这里直接在绘制坐标上叠加文本原点。
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> selBrush;
                draw->CreateSolidColorBrush(Colors::ToD2DColor(m_selectionBgColor), selBrush.GetAddressOf());
                const float originX = ox;
                const float originY = oy + vcOff - m_scrollY;
                const int start = SelStart();
                const int end = SelEnd();
                UINT32 count = 0;
                m_textLayout->HitTestTextRange(start, end - start, 0.f, 0.f, nullptr, 0, &count);
                if (count > 0)
                {
                    std::vector<DWRITE_HIT_TEST_METRICS> metrics(count);
                    if (SUCCEEDED(m_textLayout->HitTestTextRange(start, end - start, 0.f, 0.f,
                        metrics.data(), count, &count)))
                    {
                        for (const auto &m : metrics)
                        {
                            draw->FillRectangle(D2D1::RectF(originX + m.left, originY + m.top,
                                                           originX + m.left + m.width,
                                                           originY + m.top + m.height),
                                selBrush.Get());
                        }
                    }
                }
            }

            draw->DrawTextLayout({ ox, oy + vcOff - m_scrollY }, m_textLayout.Get(), brush.Get(),
                D2D1_DRAW_TEXT_OPTIONS_NONE);
        }

        // 光标：文本为空、只画占位符时也必须画，否则点进空输入框看不到插入符
        if (m_focused && m_caretVisible)
        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> caretBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(m_caretColor), caretBrush.GetAddressOf());
            // 空文本取不到行高时按字号估算，避免画出零长度线段
            const float caretHeight = m_caretHeight > 0.0f ? m_caretHeight : m_fontSize * 1.4f;
            const float cx = ox + std::max(m_caretPos.x, CaretW * 0.5f);
            const float cy = oy + vcOff + m_caretPos.y - m_scrollY;
            draw->DrawLine({ cx, cy }, { cx, cy + caretHeight }, caretBrush.Get(), CaretW);
        }

        draw->PopAxisAlignedClip();

        // 滚动条：只在内容溢出时画。
        // 绘制坐标系是"内容区"（contentVisual 已被裁剪到 padding 之内），
        // 所以右缘要用内容宽 cw 而不是控件宽 w，否则滚动条会落在内容区之外被裁掉
        if (NeedScrollBar())
        {
            const float left = cw - ScrollBarW;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> sbBrush;
            const Color trackColor = m_hoverScrollBar ? fluent::TextBoxScrollBarTrack
                                                      : fluent::Transparent;
            const Color thumbColor = m_hoverScrollBar ? fluent::TextBoxScrollBarThumbPointerOver
                                                     : fluent::TextBoxScrollBarThumb;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(trackColor), sbBrush.GetAddressOf());
            if (m_hoverScrollBar)
            {
                draw->FillRectangle(D2D1::RectF(left, 0.f, cw, ch), sbBrush.Get());
            }
            sbBrush->SetColor(Colors::ToD2DColor(thumbColor));
            const float top = ThumbY();
            auto rc = D2D1::RoundedRect(D2D1::RectF(left, top, cw, top + ThumbH()),
                ScrollBarW * 0.5f, ScrollBarW * 0.5f);
            draw->FillRoundedRectangle(rc, sbBrush.Get());
        }
    }
} // namespace gui
