#pragma once

// Fluent 2（WinUI 3 浅色主题）的关键资源值。
//
// 数值与 WinUI / FUI（fredemmott/FUI）StaticTheme 使用的是同一套 Fluent 资源，
// 这里只抽成常量与纯函数，供 Button / TextBlock 等控件对齐外观，不依赖任何控件。
//
// 只收录当前控件用到的那部分；需要更多资源时按同样方式补。

#include "gui/Core/Types.h"
#include "gui/Core/Style.h"
#include "gui/Util/Colors.h"

namespace gui::fluent
{
    //==================== 通用度量 ====================
    inline constexpr float ControlCornerRadius = 4.0f;
    inline constexpr float ControlBorderThickness = 1.0f;
    inline constexpr float ControlMinWidth = 32.0f;
    inline constexpr float ControlMinHeight = 32.0f;
    /// WinUI 默认按钮内边距（ButtonPadding）
    inline constexpr Thickness ButtonPadding{ 11.0f, 5.0f, 11.0f, 6.0f };

    //==================== ToolTip ====================
    /// Fluent 默认 tooltip 是深色浮层 + 白字
    inline constexpr Color ToolTipBackground = Colors::FromArgb(0xF0, 0x1F, 0x1F, 0x1F);
    inline constexpr Color ToolTipForeground = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color ToolTipBorderColor = Colors::FromArgb(0x26, 0xFF, 0xFF, 0xFF);
    inline constexpr float ToolTipBorderThickness = 1.0f;
    inline constexpr float ToolTipCornerRadius = 4.0f;
    inline constexpr float ToolTipFontSize = 12.0f;
    inline constexpr Thickness ToolTipPadding{ 8.0f, 4.0f, 8.0f, 4.0f };

    //==================== 文本色 ====================
    inline constexpr Color TextFillColorPrimary = Colors::FromArgb(0xE4, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorSecondary = Colors::FromArgb(0x9E, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorTertiary = Colors::FromArgb(0x72, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorDisabled = Colors::FromArgb(0x5C, 0x00, 0x00, 0x00);

    //==================== Slider ====================
    inline constexpr float SliderTrackThickness = 4.0f;
    inline constexpr float SliderThumbRadius = 9.0f;
    inline constexpr float SliderThumbRadiusActive = 10.0f;
    inline constexpr float SliderMinWidth = 120.0f;
    inline constexpr float SliderHeight = 32.0f;

    inline constexpr Color SliderTrackFill = Colors::FromArgb(0x66, 0x00, 0x00, 0x00);
    inline constexpr Color SliderTrackFillDisabled = Colors::FromArgb(0x33, 0x00, 0x00, 0x00);
    inline constexpr Color SliderThumbFill = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color SliderThumbFillDisabled = Colors::FromArgb(0xFF, 0xF3, 0xF3, 0xF3);
    inline constexpr Color SliderThumbBorder = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color SliderThumbBorderDisabled = Colors::FromArgb(0x66, 0x00, 0x00, 0x00);

    //==================== 通用填充 / 描边 ====================
    // 取自 Fluent 的 ControlFill / ControlStroke 资源，输入类控件共用
    inline constexpr Color ControlFillColorDefault = Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF);
    inline constexpr Color ControlFillColorSecondary = Colors::FromArgb(0x80, 0xF9, 0xF9, 0xF9);
    inline constexpr Color ControlFillColorDisabled = Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9);
    inline constexpr Color ControlStrokeColorDefault = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrokeColorSecondary = Colors::FromArgb(0x29, 0x00, 0x00, 0x00);

    //==================== Stepper ====================
    inline constexpr float StepperHeight = 32.0f;
    inline constexpr float StepperMinWidth = 96.0f;
    /// 左右步进按钮的宽度上限（实际取内容区高度与宽度的较小值）
    inline constexpr float StepperButtonWidth = 32.0f;
    /// 加减号单边长度
    inline constexpr float StepperGlyphLength = 10.0f;
    inline constexpr float StepperGlyphStroke = 1.0f;
    inline constexpr float StepperFontSize = 14.0f;
    /// 数值文本与按钮之间的最小留白
    inline constexpr float StepperTextInset = 8.0f;

    /// 步进器四态样式：外形与 NumberBox 一致（浅色填充 + 细描边）。
    /// 按钮自身的按下反馈由控件自绘，所以整体按下态与悬停态同色，避免按下时底色回跳。
    inline ControlStyle StepperStyle()
    {
        ControlStyle style;

        style.normal
            .Background(ControlFillColorDefault)
            .BorderColor(ControlStrokeColorDefault);

        style.pointerOver
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.pressed
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.disabled
            .Background(ControlFillColorDisabled)
            .BorderColor(ControlStrokeColorDefault);

        return style;
    }

    //==================== ColorPicker ====================
    /// 色域方块的默认边长；整机默认尺寸由它加上右侧滑条宽度推导
    inline constexpr float ColorPickerSpectrumSize = 160.0f;
    /// 色相 / 透明度滑条宽度
    inline constexpr float ColorPickerBarWidth = 14.0f;
    /// 色域与滑条、滑条与滑条之间的间距
    inline constexpr float ColorPickerBarGap = 10.0f;
    inline constexpr float ColorPickerCornerRadius = 4.0f;
    inline constexpr float ColorPickerPadding = 8.0f;
    inline constexpr float ColorPickerMinWidth = 120.0f;
    inline constexpr float ColorPickerMinHeight = 96.0f;
    /// 色域内圆形标记的外半径
    inline constexpr float ColorPickerThumbRadius = 7.0f;
    /// 滑条上横向标记的高度
    inline constexpr float ColorPickerBarThumbThickness = 4.0f;
    /// 透明度滑条棋盘格边长
    inline constexpr float ColorPickerCheckerSize = 6.0f;

    inline constexpr Color ColorPickerBorderColor = Colors::FromArgb(0x33, 0x00, 0x00, 0x00);
    inline constexpr Color ColorPickerThumbOutline = Colors::FromArgb(0xE6, 0x00, 0x00, 0x00);
    inline constexpr Color ColorPickerCheckerLight = Colors::FromRgb(0xFF, 0xFF, 0xFF);
    inline constexpr Color ColorPickerCheckerDark = Colors::FromRgb(0xCC, 0xCC, 0xCC);

    /// ColorPicker 外框：与输入类控件一致的浅色填充 + 细描边，切换伪类时不改变底色
    inline ControlStyle ColorPickerStyle()
    {
        ControlStyle style;

        style.normal
            .Background(ControlFillColorDefault)
            .BorderColor(ControlStrokeColorDefault);

        style.disabled
            .Background(ControlFillColorDisabled)
            .BorderColor(ControlStrokeColorDefault);

        return style;
    }

    //==================== CalendarView ====================
    /// 日期格尺寸（7 列 × 6 行）
    inline constexpr float CalendarCellWidth = 40.0f;
    inline constexpr float CalendarCellHeight = 40.0f;
    /// 年月标题行高度
    inline constexpr float CalendarHeaderHeight = 40.0f;
    /// 星期表头行高度
    inline constexpr float CalendarWeekdayHeight = 24.0f;
    /// 四周留白
    inline constexpr float CalendarPadding = 8.0f;
    /// 左右翻月按钮的边长（圆形）
    inline constexpr float CalendarNavButtonSize = 32.0f;
    inline constexpr float CalendarFontSize = 12.0f;
    inline constexpr float CalendarHeaderFontSize = 14.0f;
    inline constexpr float CalendarFlyoutCornerRadius = 8.0f;

    //==================== DatePicker / TimePicker ====================
    inline constexpr float PickerHeight = 32.0f;
    inline constexpr float PickerMinWidth = 150.0f;
    inline constexpr float PickerFontSize = 14.0f;
    /// 文本左内缩
    inline constexpr float PickerTextInset = 11.0f;
    /// 右侧图标尺寸与图标与文本之间的最小间距
    inline constexpr float PickerGlyphSize = 16.0f;
    inline constexpr float PickerGlyphGap = 8.0f;
    /// 浮层圆角与配色
    inline constexpr float PickerFlyoutCornerRadius = 8.0f;
    inline constexpr Color PickerFlyoutBackground = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color PickerFlyoutBorderColor = ControlStrokeColorDefault;

    /// DatePicker / TimePicker 输入框：沿用输入类控件的浅色填充 + 细描边，悬停 / 按下时加深
    inline ControlStyle PickerStyle()
    {
        ControlStyle style;

        style.normal
            .Background(ControlFillColorDefault)
            .BorderColor(ControlStrokeColorDefault);

        style.pointerOver
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.pressed
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.disabled
            .Background(ControlFillColorDisabled)
            .BorderColor(ControlStrokeColorDefault);

        return style;
    }

    //==================== TimePicker 浮层 ====================
    /// 单列宽度、列间距
    inline constexpr float TimeColumnWidth = 56.0f;
    inline constexpr float TimeColumnGap = 4.0f;
    /// 每项高度与可见项数（奇数，当前值在正中间）
    inline constexpr float TimeColumnItemHeight = 32.0f;
    inline constexpr int TimeColumnVisibleItems = 5;

    //==================== TabView ====================
    inline constexpr float TabViewHeaderHeight = 40.0f;
    /// 单个标签的最小宽度与左右内边距
    inline constexpr float TabViewTabMinWidth = 80.0f;
    inline constexpr float TabViewTabPadding = 12.0f;
    inline constexpr float TabViewFontSize = 14.0f;
    /// 选中标签底部的强调色横条厚度
    inline constexpr float TabViewIndicatorHeight = 2.0f;
    /// 标签顶部圆角
    inline constexpr float TabViewTabCornerRadius = 8.0f;
    inline constexpr float TabViewMinWidth = 280.0f;
    inline constexpr float TabViewMinHeight = 160.0f;

    //==================== 强调色（Accent） ====================
    inline constexpr Color AccentFillColorDefault = Colors::FromArgb(0xFF, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorSecondary = Colors::FromArgb(0xE6, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorTertiary = Colors::FromArgb(0xCC, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorDisabled = Colors::FromArgb(0x37, 0x00, 0x5F, 0xB8);
    inline constexpr Color TextOnAccentFillColorPrimary = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color TextOnAccentFillColorSecondary = Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF);

    //==================== CheckBox / RadioButton ====================
    /// 选择标记（方框 / 圆圈）的边长
    inline constexpr float CheckGlyphSize = 20.0f;
    /// 复选框圆角
    inline constexpr float CheckGlyphCornerRadius = 4.0f;
    /// 标记与文案之间的间距
    inline constexpr float CheckLabelGap = 8.0f;

    // 以下取自 Fluent 的 ControlStroke / ControlAltFill 资源
    inline constexpr Color ControlStrongStrokeColorDefault = Colors::FromArgb(0x72, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrongStrokeColorDisabled = Colors::FromArgb(0x37, 0x00, 0x00, 0x00);
    inline constexpr Color ControlAltFillColorSecondary = Colors::FromArgb(0x06, 0x00, 0x00, 0x00);
    inline constexpr Color ControlAltFillColorTertiary = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    inline constexpr Color ControlAltFillColorQuarternary = Colors::FromArgb(0x18, 0x00, 0x00, 0x00);

    //==================== TextBox ====================
    inline constexpr float TextBoxFontSize = 14.0f;
    inline constexpr float TextBoxMinHeight = 32.0f;
    /// 内容内边距（对应 WinUI 的 TextBoxPadding）
    inline constexpr Thickness TextBoxPadding{ 10.0f, 5.0f, 10.0f, 5.0f };
    /// 聚焦时底部的强调色下划线厚度（其余三边仍是 1px 描边）
    inline constexpr float TextBoxFocusUnderlineHeight = 2.0f;
    /// 选区底色：强调色加透明度（对应 WinUI 的 TextControlSelectionHighlightColor）
    inline constexpr Color TextBoxSelectionBackground = Colors::FromArgb(0x66,
        AccentFillColorDefault.R, AccentFillColorDefault.G, AccentFillColorDefault.B);
    /// 占位文本色
    inline constexpr Color TextBoxPlaceholderForeground = TextFillColorSecondary;
    /// 覆层滚动条：轨道、滑块、悬停滑块
    inline constexpr Color TextBoxScrollBarTrack = ControlAltFillColorSecondary;
    inline constexpr Color TextBoxScrollBarThumb = ControlStrongStrokeColorDefault;
    inline constexpr Color TextBoxScrollBarThumbPointerOver = TextFillColorSecondary;

    /// 输入框四态样式：浅色填充 + 细描边，悬停时底色与描边加深；
    /// 聚焦态没有对应伪类，底部 2px 强调色线由 TextBox 自己画。
    inline ControlStyle TextBoxStyle()
    {
        ControlStyle style;

        style.normal
            .Background(ControlFillColorDefault)
            .BorderColor(ControlStrokeColorDefault);

        style.pointerOver
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.pressed
            .Background(ControlFillColorSecondary)
            .BorderColor(ControlStrokeColorSecondary);

        style.disabled
            .Background(ControlFillColorDisabled)
            .BorderColor(ControlStrokeColorDefault);

        return style;
    }

    //==================== Button ====================

    /// 某个状态下的三件套：背景 / 描边 / 前景
    struct ButtonColors
    {
        Color background;
        Color border;
        Color foreground;
    };

    inline constexpr Color Transparent = Colors::FromArgb(0x00, 0x00, 0x00, 0x00);

    inline constexpr ButtonColors ButtonNormal{
        Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF),
        Colors::FromArgb(0x0F, 0x00, 0x00, 0x00),
        TextFillColorPrimary };
    inline constexpr ButtonColors ButtonPointerOver{
        Colors::FromArgb(0x80, 0xF9, 0xF9, 0xF9),
        Colors::FromArgb(0x0F, 0x00, 0x00, 0x00),
        TextFillColorPrimary };
    inline constexpr ButtonColors ButtonPressed{
        Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9),
        Colors::FromArgb(0x0F, 0x00, 0x00, 0x00),
        TextFillColorSecondary };
    inline constexpr ButtonColors ButtonDisabled{
        Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9),
        Colors::FromArgb(0x0F, 0x00, 0x00, 0x00),
        TextFillColorDisabled };

    inline constexpr ButtonColors AccentButtonNormal{
        AccentFillColorDefault, Transparent, TextOnAccentFillColorPrimary };
    inline constexpr ButtonColors AccentButtonPointerOver{
        AccentFillColorSecondary, Transparent, TextOnAccentFillColorSecondary };
    inline constexpr ButtonColors AccentButtonPressed{
        AccentFillColorTertiary, Transparent, TextOnAccentFillColorSecondary };
    inline constexpr ButtonColors AccentButtonDisabled{
        Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9),
        Transparent,
        TextFillColorDisabled };

    /// 按状态取按钮配色（与 WinUI 的 ButtonBackground / PointerOver / Pressed / Disabled 对应）
    inline constexpr const ButtonColors &ButtonStateColors(
        bool accent, bool enabled, bool pressed, bool hovered)
    {
        if (!enabled) return accent ? AccentButtonDisabled : ButtonDisabled;
        if (pressed) return accent ? AccentButtonPressed : ButtonPressed;
        if (hovered) return accent ? AccentButtonPointerOver : ButtonPointerOver;
        return accent ? AccentButtonNormal : ButtonNormal;
    }

    /// 生成按钮的四态样式表：普通 / 悬停 / 按下 / 禁用，全部取自 Fluent 资源。
    /// 只包含合成层可表达的外观（背景 / 描边）；前景色属于文案自绘内容，
    /// 由 Button 自己按 ButtonStateColors() 的状态取色。
    inline ControlStyle ButtonStyle(bool accent)
    {
        ControlStyle style;

        style.normal
            .Background(accent ? AccentButtonNormal.background : ButtonNormal.background)
            .BorderColor(accent ? AccentButtonNormal.border : ButtonNormal.border);

        style.pointerOver
            .Background(accent ? AccentButtonPointerOver.background : ButtonPointerOver.background)
            .BorderColor(accent ? AccentButtonPointerOver.border : ButtonPointerOver.border);

        style.pressed
            .Background(accent ? AccentButtonPressed.background : ButtonPressed.background)
            .BorderColor(accent ? AccentButtonPressed.border : ButtonPressed.border);

        style.disabled
            .Background(accent ? AccentButtonDisabled.background : ButtonDisabled.background)
            .BorderColor(accent ? AccentButtonDisabled.border : ButtonDisabled.border);

        return style;
    }

    /// winrt::Windows::UI::Color 没有 constexpr 的相等比较，这里自己写一个
    inline constexpr bool SameColor(Color a, Color b) noexcept
    {
        return a.A == b.A && a.R == b.R && a.G == b.G && a.B == b.B;
    }

    //==================== 文本样式档位 ====================
    // 对应 WinUI 的 CaptionTextBlockStyle / BodyTextBlockStyle / ... / DisplayTextBlockStyle
    enum class TextStyle
    {
        Caption,
        Body,
        BodyStrong,
        Subtitle,
        Title,
        TitleLarge,
        Display,
    };

    struct TextStyleSpec
    {
        float fontSize;
        FontWeight fontWeight;
    };

    inline constexpr TextStyleSpec TextStyleSpecOf(TextStyle style)
    {
        switch (style)
        {
        case TextStyle::Caption:     return { 12.0f, FontWeight::Normal };
        case TextStyle::Body:        return { 14.0f, FontWeight::Normal };
        case TextStyle::BodyStrong:  return { 14.0f, FontWeight::SemiBold };
        case TextStyle::Subtitle:    return { 20.0f, FontWeight::SemiBold };
        case TextStyle::Title:       return { 28.0f, FontWeight::SemiBold };
        case TextStyle::TitleLarge:  return { 40.0f, FontWeight::SemiBold };
        case TextStyle::Display:     return { 68.0f, FontWeight::SemiBold };
        }
        return { 14.0f, FontWeight::Normal };
    }
} // namespace gui::fluent
