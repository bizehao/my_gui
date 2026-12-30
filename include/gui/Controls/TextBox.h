#pragma once

#include "gui/Core/Control.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/DispatcherTimer.h"
#include <dwrite_3.h>
#include <wrl.h>
#include <winrt/base.h>
#include <string>
#include <vector>

namespace gui
{
    // 多行文本输入控件。
    //
    // 布局：尺寸由外部布局（Flex / Yoga）决定，高度固定不随内容增长；
    //       内容超出可视高度时可滚轮滚动，光标移动时自动滚入可视区。
    //       文本按内容区宽度自动换行（DWrite 负责折行），所以没有横向滚动。
    //
    // 外观：背景 / 边框 / 圆角直接用 Node 现成的 Background / Border / BorderRadius；
    //       内边距用 Control::Padding，文本区域即 padding 以内的部分。
    //
    // 焦点：控件自己维护焦点态 —— 点在自己身上聚焦，点在别处或宿主窗口失焦时失焦。
    //       只有聚焦时才画光标、才响应键盘。同一窗口内可以放多个 TextBox；
    //       宿主窗口失焦时由 UiHost 统一给当前键盘目标发 OnHostBlur。
    class TextBox : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型。
        RTTR_ENABLE(Control)

    public:
        TextBox();
        ~TextBox() override;

        TextBox(const TextBox&) = delete;
        TextBox& operator=(const TextBox&) = delete;

        //==================== 文案 ====================

        static const DependencyProperty &TextProperty();
        void Text(const std::wstring& value);
        const std::wstring& Text() const noexcept;

        /// 文本改变后触发，替换选区只触发一次。回调中可通过 Text() 读取新值。
        winrt::event_token TextChanged(winrt::delegate<> handler);
        void TextChanged(winrt::event_token token);

        static const DependencyProperty &FontSizeProperty();
        void FontSize(float val);
        float FontSize() const noexcept;

        static const DependencyProperty &FontFamilyProperty();
        void FontFamily(const std::wstring& val);
        const std::wstring& FontFamily() const noexcept;

        static const DependencyProperty &FontWeightProperty();
        void FontWeight(gui::FontWeight value);
        gui::FontWeight FontWeight() const noexcept;

        static const DependencyProperty &ForegroundProperty();
        void Foreground(Color color);
        Color Foreground() const noexcept;

        static const DependencyProperty &PlaceholderProperty();
        void Placeholder(const std::wstring& value);
        const std::wstring& Placeholder() const noexcept;

        static const DependencyProperty &PlaceholderColorProperty();
        void PlaceholderColor(Color color);
        Color PlaceholderColor() const noexcept;

        static const DependencyProperty &CaretColorProperty();
        void CaretColor(Color color);
        Color CaretColor() const noexcept;

        static const DependencyProperty &SelectionBgColorProperty();
        void SelectionBgColor(Color color);
        Color SelectionBgColor() const noexcept;

        /// 聚焦时底部下划线的颜色，默认 Fluent 强调色（AccentFillColorDefault）
        static const DependencyProperty &FocusUnderlineColorProperty();
        void FocusUnderlineColor(Color color);
        Color FocusUnderlineColor() const noexcept;

        void SelectAll();
        bool IsFocused() const noexcept { return m_focused; }

        void Focus();
        void Blur();

    protected:
        // 内容自绘：屏蔽对子元素 / 普通样式布局的依赖（同 TextBlock / Slider）
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void OnContentSizeChanged(Size contentSize) override;
        void OnVisualSizeChanged() override;
        void RenderOverride() override;

        void OnAttached() override;
        void OnDetached() override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        // 鼠标驱动的焦点与拖选
        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerExited() override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        // 键盘 / IME / 窗口焦点 —— 仅当控件是 UiHost 的键盘目标时才会收到
        void OnKeyDown(UINT vk) override;
        void OnChar(UINT code) override;
        void OnImeStart() override;
        void OnHostBlur() override;

    private:
        // ---- 文本 ---- //
        /// 内部编辑（输入 / 删除 / 替换）写回文本：同步依赖属性，
        /// 但跳过回调里的重排与 TextChanged —— 编辑路径自己负责光标与事件。
        void SyncEditedText();

        // ---- 文本布局 ----
        // 按当前折行宽度重建 textLayout。
        void BuildLayout();
        // 折行宽度：autoSize 时不折行，否则按内容区宽度。布局还没跑过（宽度为 0）时也不折行，
        // 等 layout() 拿到真实宽度再重建。
        float WrapWidth() const;
        // 垂直居中偏移量：文本未溢出时返回居中偏移，溢出后为 0（顶对齐 + 滚动）。
        float VCenterOffset() const;
        // 内容区（padding 以内）的宽高，布局单位。
        float ContentW() const;
        float ContentH() const;
        // textLayout 的总高度，布局单位。
        float TextH() const;

        // ---- 光标与选区 ----
        void ResetCaretPos(int textIndex);
        // 鼠标根坐标（客户区坐标）→ 文本位置。
        int HitTextIndex(Point pointInRoot) const;
        void MoveCaret(int index, bool extendSel);
        int SelStart() const;
        int SelEnd() const;
        bool HasSelection() const;
        bool DelSelection();
        void InsertText(const std::wstring& val);

        // ---- 滚动 ----
        float MaxScrollY() const;
        void SetScrollY(float val);
        void ScrollCaretIntoView();
        bool NeedScrollBar() const;
        bool IsPosInScrollBar(Point pointInRoot) const;
        bool IsPosInThumb(Point pointInRoot) const;
        float ThumbH() const;
        float ThumbY() const;

        // ---- 光标闪烁 ----
        static constexpr UINT32 CaretBlinkMs = 500;
        static constexpr float CaretW = 1.0f;
        static constexpr float ScrollBarW = 6.0f;
        static constexpr float ScrollThumbMinH = 20.0f;
        static constexpr float ScrollEps = 0.5f;
        static constexpr int TabSpaces = 4;

        // ---- 聚焦指示 ----
        // 底部 2px 强调色线画在内容区之外（内边距 / 边框里），
        // D2D surface 只覆盖内容区，所以用一层合成视觉来承载。
        void SyncFocusUnderline();

        void ApplyThemeDefaults() override;

    private:
        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::Windows::UI::Composition::SpriteVisual m_underlineVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionColorBrush m_underlineBrush{ nullptr };

        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> m_placeholderLayout;
        std::wstring m_text;
        /// 内部编辑正在同步依赖属性：回调只更新缓冲，不再重排 / 触发 TextChanged
        bool m_editingText = false;
        winrt::event<winrt::delegate<>> m_textChanged;
        std::wstring m_placeholder;
        std::wstring m_fontFamily;
        float m_fontSize{ fluent::TextBoxFontSize };
        gui::FontWeight m_fontWeight{ gui::FontWeight::Normal };

        Color m_color{ fluent::TextFillColorPrimary };
        Color m_caretColor{ fluent::TextFillColorPrimary };
        Color m_selectionBgColor{ fluent::TextBoxSelectionBackground };
        Color m_placeholderColor{ fluent::TextBoxPlaceholderForeground };
        Color m_focusUnderlineColor{ fluent::AccentFillColorDefault };

        int m_caretIndex{ 0 };
        int m_selAnchor{ 0 };
        D2D1_POINT_2F m_caretPos{ 0.f, 0.f };
        float m_caretHeight{ 0.f };
        bool m_caretVisible{ false };

        float m_scrollY{ 0.f };
        float m_lastLayoutW{ -1.f };

        bool m_focused{ false };
        bool m_hover{ false };
        bool m_dragging{ false };
        bool m_hoverScrollBar{ false };
        bool m_scrollBarDragging{ false };
        float m_dragStartY{ 0.f };
        float m_dragStartScrollY{ 0.f };

        DispatcherTimer m_caretTimer;
    };
} // namespace gui
