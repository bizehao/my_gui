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

    TextBox::TextBox() = default;
    TextBox::~TextBox() = default;

    //====================================================================
    // 属性
    //====================================================================

    void TextBox::Text(const std::wstring& value)
    {
        if (m_text == value) return;
        m_text = value;
        BuildLayout();
        m_caretIndex = std::clamp(m_caretIndex, 0, static_cast<int>(m_text.length()));
        m_selAnchor = m_caretIndex;
        ResetCaretPos(m_caretIndex);
        SetScrollY(m_scrollY);
        InvalidateMeasure();
        InvalidateRender();
    }

    const std::wstring& TextBox::Text() const noexcept { return m_text; }

    void TextBox::FontSize(float val)
    {
        if (m_fontSize == val) return;
        m_fontSize = val;
        if (m_textLayout) m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        if (m_placeholderLayout) m_placeholderLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
        ResetCaretPos(m_caretIndex);
        InvalidateMeasure();
        InvalidateRender();
    }

    float TextBox::FontSize() const noexcept { return m_fontSize; }

    void TextBox::FontWeight(gui::FontWeight value)
    {
        if (m_fontWeight == value) return;
        m_fontWeight = value;
        if (m_textLayout) m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(value), { 0, INT_MAX });
        if (m_placeholderLayout) m_placeholderLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(value), { 0, INT_MAX });
        ResetCaretPos(m_caretIndex);
        InvalidateMeasure();
        InvalidateRender();
    }

    gui::FontWeight TextBox::FontWeight() const noexcept { return m_fontWeight; }

    void TextBox::FontFamily(const std::wstring& val)
    {
        if (m_fontFamily == val) return;
        m_fontFamily = val;
        // 换族名可能意味着换字体集合（图标字体自成一个集合），只改 layout 上的族名不够，
        // 那样在系统集合里找不到图标字体，会退回默认字体显示成方块
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        InvalidateMeasure();
        InvalidateRender();
    }

    const std::wstring& TextBox::FontFamily() const noexcept { return m_fontFamily; }

    void TextBox::Foreground(Color color)
    {
        m_color = color;
        InvalidateRender();
    }

    Color TextBox::Foreground() const noexcept { return m_color; }

    void TextBox::Placeholder(const std::wstring& value)
    {
        m_placeholder = value;
        BuildLayout();
        InvalidateRender();
    }

    const std::wstring& TextBox::Placeholder() const noexcept { return m_placeholder; }

    void TextBox::PlaceholderColor(Color color) { m_placeholderColor = color; InvalidateRender(); }
    Color TextBox::PlaceholderColor() const noexcept { return m_placeholderColor; }

    void TextBox::CaretColor(Color color) { m_caretColor = color; InvalidateRender(); }
    Color TextBox::CaretColor() const noexcept { return m_caretColor; }

    void TextBox::SelectionBgColor(Color color) { m_selectionBgColor = color; InvalidateRender(); }
    Color TextBox::SelectionBgColor() const noexcept { return m_selectionBgColor; }

    //====================================================================
    // 挂载 / 卸载
    //====================================================================

    void TextBox::OnAttached()
    {
        // 宿主已就绪，初次构建文本布局。测量会在后续的 measure 里完成（依赖内容区宽度）。
        BuildLayout();
        ResetCaretPos(m_caretIndex);
    }

    void TextBox::OnDetached()
    {
        // 卸载控件时关闭焦点，释放键盘目标 / 定时器
        Blur();
    }

    //====================================================================
    // 焦点
    //====================================================================

    void TextBox::Focus()
    {
        if (!IsAttached()) return;

        // 即使 m_focused 已经是 true 也要确保本控件是宿主的键盘目标：
        // 点击别的输入控件或 CheckBox 会把键盘目标抢走，此时本控件的 m_focused 可能仍是 true。
        // 若只按 m_focused 早退，点回来后就再也不会被登记，表现为“无法继续输入”。
        if (m_uiHost)
        {
            m_uiHost->SetKeyboardTarget(this);
        }
        if (m_focused) return;

        m_focused = true;
        m_caretVisible = true;

        // 窗口有焦点；让宿主把键盘输入派发给本控件
        if (m_uiHost)
        {
            if (m_uiHost->HostHandle())
            {
                ::SetFocus(m_uiHost->HostHandle());
            }
            // 光标闪烁：用宿主的注册定时器，同窗口多个 TextBox 各开各的
            if (m_caretTimer == 0)
            {
                m_caretTimer = m_uiHost->RegisterTimer(CaretBlinkMs, [this]()
                {
                    // 拖选过程中让光标保持常亮，闪烁会干扰视觉
                    if (m_dragging) return;
                    m_caretVisible = !m_caretVisible;
                    InvalidateRender();
                });
            }
        }

        InvalidateRender();
    }

    void TextBox::Blur()
    {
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
            if (m_caretTimer != 0)
            {
                m_uiHost->UnregisterTimer(m_caretTimer);
                m_caretTimer = 0;
            }
        }
        InvalidateRender();
    }

    //====================================================================
    // 文本布局
    //====================================================================

    float TextBox::ContentW() const
    {
        if (!IsAttached()) return 0.f;
        auto pad = Padding();
        const float border2 = BorderThickness() * 2.0f;
        const float totalW = static_cast<float>(ActualWidth());
        return std::max(0.f, totalW - border2 - (pad.Left + pad.Right));
    }

    float TextBox::ContentH() const
    {
        if (!IsAttached()) return 0.f;
        auto pad = Padding();
        const float border2 = BorderThickness() * 2.0f;
        const float totalH = static_cast<float>(ActualHeight());
        return std::max(0.f, totalH - border2 - (pad.Top + pad.Bottom));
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
        return 0.f;   // 默认不做垂直居中（内容按顶对齐），留作后续可选项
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

    Size TextBox::MeasureOverride(Size availableSize)
    {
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

    //====================================================================
    // 光标 / 选区
    //====================================================================

    void TextBox::ResetCaretPos(int textIndex)
    {
        if (!m_textLayout) return;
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
        auto pad = Padding();
		auto rootOrigin = PointToRoot(Point{});
        // pointInRoot 是根坐标（客户区坐标）；内容区原点是 控件原点 + border + padding
        const float border = BorderThickness();
        const float ox = pointInRoot.X - rootOrigin.X - border - pad.Left;
        const float oy = pointInRoot.Y - rootOrigin.Y - border - pad.Top + m_scrollY - VCenterOffset();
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
        m_caretIndex = start;
        m_selAnchor = start;
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
        return true;
    }

    void TextBox::InsertText(const std::wstring& val)
    {
        if (val.empty()) return;
        DelSelection();
        m_text.insert(m_caretIndex, val);
        m_caretIndex += static_cast<int>(val.length());
        m_selAnchor = m_caretIndex;
        BuildLayout();
        ResetCaretPos(m_caretIndex);
        ScrollCaretIntoView();
        InvalidateRender();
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
        auto rootOrigin = PointToRoot(Point{});
        const auto pad = Padding();
        const float border = BorderThickness();
        // 绘制与命中统一使用内容区坐标：滚动条位于内容区右缘，
        // 视觉位置与命中区域严格一致
        const float left = rootOrigin.X + border + pad.Left;
        const float top = rootOrigin.Y + border + pad.Top;
        const float right = left + ContentW();
        const float bottom = top + ContentH();
        return pointInRoot.X >= right - ScrollBarW && pointInRoot.X < right
            && pointInRoot.Y >= top && pointInRoot.Y < bottom;
    }

    bool TextBox::IsPosInThumb(Point pointInRoot) const
    {
        if (!IsPosInScrollBar(pointInRoot)) return false;
        auto rootOrigin = PointToRoot(Point{});
        const auto pad = Padding();
        const float border = BorderThickness();
        // ThumbY 是相对内容区的偏移，需补上内容区原点（边框 + 内边距）
        const float top = rootOrigin.Y + border + pad.Top + ThumbY();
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
                auto rootOrigin = PointToRoot(Point{});
                const auto pad = Padding();
                const float border = BorderThickness();
                const float contentTop = rootOrigin.Y + border + pad.Top;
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
        const bool hoveringBar = m_hover && IsPosInScrollBar(args.PositionInRoot);
        if (hoveringBar != m_hoverScrollBar)
        {
            m_hoverScrollBar = hoveringBar;
            InvalidateRender();
        }
    }

    void TextBox::OnPointerReleased(PointerArgs &args)
    {
        if (m_scrollBarDragging)
        {
            m_scrollBarDragging = false;
            m_hover = HitTest(args.PositionInRoot);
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
            m_caretIndex -= step;
            m_selAnchor = m_caretIndex;
            BuildLayout();
            ResetCaretPos(m_caretIndex);
            ScrollCaretIntoView();
            InvalidateRender();
            return;
        }

        if (vk == VK_DELETE)
        {
            if (DelSelection()) return;
            if (m_caretIndex >= len) return;
            int step = 1;
            if (m_caretIndex + 1 < len && m_text[m_caretIndex] == L'\r' && m_text[m_caretIndex + 1] == L'\n') step = 2;
            m_text.erase(m_caretIndex, step);
            BuildLayout();
            ResetCaretPos(m_caretIndex);
            InvalidateRender();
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

        auto pad = Padding();
        const float scale = DpiScale();
        // ImmSet* 使用窗口客户区的物理像素坐标；控件布局与光标位置均为 DIP
        auto rootOrigin = PointToRoot(Point{});
        const float border = BorderThickness();
        const LONG ox = std::lround((rootOrigin.X + border + pad.Left) * scale);
        const LONG oy = std::lround((rootOrigin.Y + border + pad.Top + m_caretPos.y - m_scrollY + VCenterOffset()) * scale);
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
        draw->CreateSolidColorBrush(Colors::ToD2DColor(m_color), brush.GetAddressOf());

        // 裁剪到内容区，滚动时溢出的文本不会画到内边距上
        draw->PushAxisAlignedClip(D2D1::RectF(ox, oy, ox + cw, oy + ch), D2D1_ANTIALIAS_MODE_ALIASED);

        if (m_text.empty() && m_placeholderLayout && !m_focused)
        {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> phBrush;
            draw->CreateSolidColorBrush(Colors::ToD2DColor(m_placeholderColor), phBrush.GetAddressOf());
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

            // 光标
            if (m_focused && m_caretVisible)
            {
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> caretBrush;
                draw->CreateSolidColorBrush(Colors::ToD2DColor(m_caretColor), caretBrush.GetAddressOf());
                const float cx = ox + std::max(m_caretPos.x, CaretW * 0.5f);
                const float cy = oy + vcOff + m_caretPos.y - m_scrollY;
                draw->DrawLine({ cx, cy }, { cx, cy + m_caretHeight }, caretBrush.Get(), CaretW);
            }
        }

        draw->PopAxisAlignedClip();

        // 滚动条：只在内容溢出时画。
        // 绘制坐标系是"内容区"（contentVisual 已被裁剪到 padding 之内），
        // 所以右缘要用内容宽 cw 而不是控件宽 w，否则滚动条会落在内容区之外被裁掉
        if (NeedScrollBar())
        {
            const float left = cw - ScrollBarW;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> sbBrush;
            const Color trackColor = m_hoverScrollBar ? Color{ 0x88, 0x88, 0x88, 0x33 }
                                                      : Color{ 0x88, 0x88, 0x88, 0x00 };
            const Color thumbColor = m_hoverScrollBar ? Color{ 0x88, 0x88, 0x88, 0x88 }
                                                     : Color{ 0x88, 0x88, 0x88, 0x66 };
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
