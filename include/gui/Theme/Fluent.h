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
    /// 完全透明：用于「不画底色」的状态（透明底不能被当作颜色缺失）
    inline constexpr Color Transparent = Colors::FromArgb(0x00, 0x00, 0x00, 0x00);

    //==================== 文本色 ====================
    inline constexpr Color TextFillColorPrimary = Colors::FromArgb(0xE4, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorSecondary = Colors::FromArgb(0x9E, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorTertiary = Colors::FromArgb(0x72, 0x00, 0x00, 0x00);
    inline constexpr Color TextFillColorDisabled = Colors::FromArgb(0x5C, 0x00, 0x00, 0x00);

    //==================== 强调色（Accent） ====================
    // 放在前面：TabView / CalendarView 等控件的小节会引用这些值
    inline constexpr Color AccentFillColorDefault = Colors::FromArgb(0xFF, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorSecondary = Colors::FromArgb(0xE6, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorTertiary = Colors::FromArgb(0xCC, 0x00, 0x5F, 0xB8);
    inline constexpr Color AccentFillColorDisabled = Colors::FromArgb(0x37, 0x00, 0x5F, 0xB8);
    inline constexpr Color TextOnAccentFillColorPrimary = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color TextOnAccentFillColorSecondary = Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF);
    inline constexpr Color TextOnAccentFillColorDisabled = Colors::FromArgb(0x72, 0xFF, 0xFF, 0xFF);

    //==================== 浮层通用（Flyout / ToolTip / ContextMenu）====================
    /// 浮层容器底色（Fluent 的 FlyoutBackground / ToolTipFillColor 同值）
    inline constexpr Color FlyoutBackground = Colors::FromArgb(0xFF, 0xF9, 0xF9, 0xF9);
    /// 浮层一像素描边（SurfaceStrokeColorFlyout）
    inline constexpr Color SurfaceStrokeColorFlyout = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    inline constexpr float FlyoutBorderThickness = ControlBorderThickness;
    inline constexpr float FlyoutCornerRadius = 8.0f;
    /// 列表行 / 菜单项的轻量悬停底色（SubtleFillColorSecondary）
    inline constexpr Color SubtleFillColorSecondary = Colors::FromArgb(0x0A, 0x00, 0x00, 0x00);
    /// 选中行底色（SubtleFillColorTertiary）：比悬停再深一档
    inline constexpr Color SubtleFillColorTertiary = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    /// 浮层内分隔线（DividerStrokeColorDefault）
    inline constexpr Color DividerStrokeColorDefault = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);

    //==================== ToolTip ====================
    /// WinUI 3 浅色 tooltip：浅色浮层 + 正文色文字
    inline constexpr Color ToolTipBackground = FlyoutBackground;
    inline constexpr Color ToolTipForeground = TextFillColorPrimary;
    inline constexpr Color ToolTipBorderColor = SurfaceStrokeColorFlyout;
    inline constexpr float ToolTipBorderThickness = FlyoutBorderThickness;
    inline constexpr float ToolTipCornerRadius = 4.0f;
    inline constexpr float ToolTipFontSize = 12.0f;
    /// 内边距比上多留一点：给折行文本留出下沿空间
    inline constexpr Thickness ToolTipPadding{ 9.0f, 5.0f, 9.0f, 8.0f };
    /// 最大宽度（DIP），超出后折行
    inline constexpr float ToolTipMaxWidth = 320.0f;

    //==================== 通用填充 / 描边 ====================
    // 取自 Fluent 的 ControlFill / ControlStroke 资源，输入类控件共用
    inline constexpr Color ControlFillColorDefault = Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF);
    inline constexpr Color ControlFillColorSecondary = Colors::FromArgb(0x80, 0xF9, 0xF9, 0xF9);
    inline constexpr Color ControlFillColorTertiary = Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9);
    inline constexpr Color ControlFillColorDisabled = Colors::FromArgb(0x4D, 0xF9, 0xF9, 0xF9);
    inline constexpr Color ControlStrokeColorDefault = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrokeColorSecondary = Colors::FromArgb(0x29, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrongStrokeColorDefault = Colors::FromArgb(0x72, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrongStrokeColorDisabled = Colors::FromArgb(0x37, 0x00, 0x00, 0x00);
    /// 较强的中性填充（滑条未填充轨道等）
    inline constexpr Color ControlStrongFillColorDefault = Colors::FromArgb(0x72, 0x00, 0x00, 0x00);
    inline constexpr Color ControlStrongFillColorDisabled = Colors::FromArgb(0x37, 0x00, 0x00, 0x00);

    //==================== Card ====================
    /// 卡片底色 / 描边：Fluent 的 CardBackgroundFillColorDefault / CardStrokeColorDefault。
    /// 卡片是静态的「面」，没有交互态，投影也只在显式设置时才出现。
    inline constexpr Color CardBackgroundFillColorDefault = Colors::FromArgb(0xB3, 0xFF, 0xFF, 0xFF);
    inline constexpr Color CardStrokeColorDefault = Colors::FromArgb(0x0F, 0x00, 0x00, 0x00);
    inline constexpr float CardCornerRadius = 8.0f;
    inline constexpr float CardBorderThickness = ControlBorderThickness;

    /// 卡片默认外观：半透明白底 + 1px 细描边，内边距留给内容自行决定
    inline ControlStyle CardStyle()
    {
        ControlStyle style;

        style.normal
            .Background(CardBackgroundFillColorDefault)
            .BorderColor(CardStrokeColorDefault);

        return style;
    }

    //==================== ScrollView 滚动条 ====================
    // WinUI 3 是覆盖式窄条：不占布局宽度，常态细条、悬停 / 拖动变粗；
    // 轨道透明，只画滑块。
    inline constexpr float ScrollBarThumbThickness = 2.0f;
    inline constexpr float ScrollBarThumbThicknessPointerOver = 6.0f;
    /// 悬停 / 拖动时的滑块圆角（常态细条按半径 1 收成圆角细条）
    inline constexpr float ScrollBarThumbCornerRadius = 4.0f;
    inline constexpr float ScrollBarThumbCornerRadiusThin = 1.0f;
    /// 滑块与视口右 / 下边缘的间距
    inline constexpr float ScrollBarEdgeMargin = 2.0f;
    /// 可抓取宽度（比视觉更宽，便于操作；仍是覆盖式，不进布局）
    inline constexpr float ScrollBarHitWidth = 14.0f;
    inline constexpr float ScrollBarMinThumbLength = 24.0f;
    /// 一格滚轮滚动的像素
    inline constexpr float ScrollViewWheelStep = 48.0f;
    /// 滑块填充（ControlStrongFillColorDefault），各状态同色
    inline constexpr Color ScrollBarThumbFill = ControlStrongFillColorDefault;

    //==================== ContextMenu ====================
    /// 菜单项行高与左右内边距
    inline constexpr float ContextMenuRowHeight = 32.0f;
    inline constexpr float ContextMenuRowPaddingX = 11.0f;
    /// 菜单容器四周内边距
    inline constexpr float ContextMenuPadding = 4.0f;
    inline constexpr float ContextMenuFontSize = 14.0f;
    inline constexpr float ContextMenuShortcutFontSize = 12.0f;
    /// 文字与快捷键之间的最小间距
    inline constexpr float ContextMenuShortcutGap = 12.0f;
    inline constexpr float ContextMenuSeparatorThickness = 1.0f;
    /// 分隔线上下留白
    inline constexpr float ContextMenuSeparatorMarginY = 4.0f;
    inline constexpr float ContextMenuMinWidth = 160.0f;
    inline constexpr float ContextMenuDefaultMinWidth = 180.0f;
    inline constexpr float ContextMenuMaxWidth = 320.0f;
    inline constexpr float ContextMenuCornerRadius = FlyoutCornerRadius;
    inline constexpr float ContextMenuBorderThickness = FlyoutBorderThickness;

    /// 菜单容器底板：Flyout 浅色 + 浮层描边；行悬停用二级轻量填充
    inline constexpr Color ContextMenuBackground = FlyoutBackground;
    inline constexpr Color ContextMenuBorderColor = SurfaceStrokeColorFlyout;
    inline constexpr Color ContextMenuRowHoverFill = SubtleFillColorSecondary;
    inline constexpr Color ContextMenuForeground = TextFillColorPrimary;
    inline constexpr Color ContextMenuForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color ContextMenuShortcutForeground = TextFillColorSecondary;
    inline constexpr Color ContextMenuSeparatorColor = DividerStrokeColorDefault;

    //==================== Slider ====================
    inline constexpr float SliderTrackThickness = 4.0f;
    inline constexpr float SliderTrackCornerRadius = 2.0f;
    /// 滑块半径（直径 20）
    inline constexpr float SliderThumbRadius = 8.0f;
    /// 悬停时的滑块半径：WinUI 的滑块悬停不再放大，保留常量供其它自绘滑条做内缩
    inline constexpr float SliderThumbRadiusActive = 8.0f;
    /// 按下时滑块相对正常半径的缩放
    inline constexpr float SliderThumbPressedScale = 0.9f;
    inline constexpr float SliderThumbBorderThickness = 4.0f;
    inline constexpr float SliderMinWidth = 120.0f;
    inline constexpr float SliderHeight = 32.0f;

    /// 未填充轨道
    inline constexpr Color SliderTrackFill = ControlStrongFillColorDefault;
    inline constexpr Color SliderTrackFillDisabled = ControlStrongFillColorDisabled;
    inline constexpr Color SliderThumbFill = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color SliderThumbFillDisabled = Colors::FromArgb(0xFF, 0xF3, 0xF3, 0xF3);
    inline constexpr Color SliderThumbBorder = AccentFillColorDefault;
    inline constexpr Color SliderThumbBorderDisabled = ControlStrongStrokeColorDisabled;

    //==================== TextBlock ====================
    inline constexpr float TextBlockFontSize = 14.0f;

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

    /// 左右按钮：常态透明（露出控件自身的底色），悬停 / 按下逐级加深
    inline constexpr Color StepperButtonFillPointerOver = ControlFillColorSecondary;
    inline constexpr Color StepperButtonFillPressed = ControlFillColorTertiary;
    /// 加减号图标与数值文本
    inline constexpr Color StepperGlyphFill = TextFillColorSecondary;
    inline constexpr Color StepperGlyphFillDisabled = TextFillColorDisabled;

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
    /// 容器圆角（浮层卡片风格）与色域 / 滑条圆角
    inline constexpr float ColorPickerCornerRadius = FlyoutCornerRadius;
    inline constexpr float ColorPickerSpectrumCornerRadius = ControlCornerRadius;
    inline constexpr float ColorPickerBarCornerRadius = 2.0f;
    inline constexpr float ColorPickerPadding = 8.0f;
    inline constexpr float ColorPickerMinWidth = 120.0f;
    inline constexpr float ColorPickerMinHeight = 96.0f;
    /// 色域内圆形标记的外半径
    inline constexpr float ColorPickerThumbRadius = 7.0f;
    /// 滑条上横向标记的高度与描边线宽
    inline constexpr float ColorPickerBarThumbThickness = 4.0f;
    inline constexpr float ColorPickerBarThumbBorderThickness = ControlBorderThickness;
    /// 透明度滑条棋盘格边长
    inline constexpr float ColorPickerCheckerSize = 6.0f;

    /// 容器底色 / 描边：浮层卡片风格（FlyoutBackground + SurfaceStrokeColorFlyout）
    inline constexpr Color ColorPickerBackground = FlyoutBackground;
    inline constexpr Color ColorPickerBorderColor = SurfaceStrokeColorFlyout;
    inline constexpr Color ColorPickerThumbOutline = Colors::FromArgb(0xE6, 0x00, 0x00, 0x00);
    inline constexpr Color ColorPickerBarThumbFill = Colors::FromRgb(0xFF, 0xFF, 0xFF);
    inline constexpr Color ColorPickerBarThumbBorder = ControlStrokeColorDefault;
    inline constexpr Color ColorPickerCheckerLight = Colors::FromRgb(0xFF, 0xFF, 0xFF);
    inline constexpr Color ColorPickerCheckerDark = Colors::FromRgb(0xCC, 0xCC, 0xCC);
    /// 禁用时盖在内容上的半透明白
    inline constexpr Color ColorPickerDisabledOverlay = Colors::FromArgb(0x66, 0xFF, 0xFF, 0xFF);

    /// ColorPicker 外框：浮层卡片风格，切换伪类时不改变底色
    inline ControlStyle ColorPickerStyle()
    {
        ControlStyle style;

        style.normal
            .Background(ColorPickerBackground)
            .BorderColor(ColorPickerBorderColor);

        style.disabled
            .Background(ColorPickerBackground)
            .BorderColor(ColorPickerBorderColor);

        return style;
    }

    //==================== Clock ====================
    /// 默认表盘直径与表盘到控件边界留给外圈的间距
    inline constexpr float ClockDefaultSize = 180.0f;
    inline constexpr float ClockDialInset = 2.0f;
    inline constexpr float ClockDialStrokeThickness = ControlBorderThickness;

    inline constexpr Color ClockDialFill = CardBackgroundFillColorDefault;
    inline constexpr Color ClockDialStroke = CardStrokeColorDefault;
    inline constexpr Color ClockTickFill = ControlStrongStrokeColorDefault;
    inline constexpr Color ClockHandFill = TextFillColorPrimary;
    inline constexpr Color ClockSecondHandFill = AccentFillColorDefault;

    //==================== CalendarView ====================
    /// 日期格尺寸（7 列 × 6 行）与悬停 / 按下的整格圆角
    inline constexpr float CalendarCellWidth = 40.0f;
    inline constexpr float CalendarCellHeight = 40.0f;
    inline constexpr float CalendarDayCornerRadius = ControlCornerRadius;
    /// 今日描边圆 / 选中实心圆的直径
    inline constexpr float CalendarDayCircleDiameter = 24.0f;
    inline constexpr float CalendarTodayStrokeThickness = 1.0f;
    /// 年月标题行高度
    inline constexpr float CalendarHeaderHeight = 40.0f;
    /// 星期表头行高度
    inline constexpr float CalendarWeekdayHeight = 24.0f;
    /// 四周留白
    inline constexpr float CalendarPadding = 8.0f;
    /// 左右翻月按钮的边长（圆形）与箭头线宽
    inline constexpr float CalendarNavButtonSize = 32.0f;
    inline constexpr float CalendarNavGlyphStroke = 1.4f;
    inline constexpr float CalendarFontSize = 12.0f;
    inline constexpr float CalendarHeaderFontSize = 14.0f;
    inline constexpr float CalendarFlyoutCornerRadius = FlyoutCornerRadius;

    inline constexpr Color CalendarHeaderForeground = TextFillColorPrimary;
    inline constexpr Color CalendarHeaderForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color CalendarWeekdayForeground = TextFillColorSecondary;
    inline constexpr Color CalendarDayForeground = TextFillColorPrimary;
    /// 相邻月份补位日期 / 超出可选范围 / 禁用态
    inline constexpr Color CalendarDayForegroundOutside = TextFillColorDisabled;
    inline constexpr Color CalendarDayForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color CalendarDayForegroundSelected = TextOnAccentFillColorPrimary;
    inline constexpr Color CalendarDayFillPointerOver = SubtleFillColorSecondary;
    inline constexpr Color CalendarDayFillPressed = ControlFillColorTertiary;
    inline constexpr Color CalendarDayFillSelected = AccentFillColorDefault;
    inline constexpr Color CalendarDayFillSelectedDisabled = AccentFillColorDisabled;
    inline constexpr Color CalendarTodayStroke = AccentFillColorDefault;
    inline constexpr Color CalendarTodayStrokeDisabled = AccentFillColorDisabled;
    inline constexpr Color CalendarNavForeground = TextFillColorPrimary;
    inline constexpr Color CalendarNavForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color CalendarNavFillPointerOver = SubtleFillColorSecondary;
    inline constexpr Color CalendarNavFillPressed = ControlFillColorTertiary;

    //==================== DatePicker / TimePicker ====================
    inline constexpr float PickerHeight = 32.0f;
    inline constexpr float PickerMinWidth = 150.0f;
    inline constexpr float PickerFontSize = 14.0f;
    /// 文本左内缩
    inline constexpr float PickerTextInset = 11.0f;
    /// 文字上下留白：高度 = max(PickerHeight, 文本高 + 2 × 该值)
    inline constexpr float PickerTextPaddingY = 6.0f;
    /// 右侧图标尺寸与图标与文本之间的最小间距
    inline constexpr float PickerGlyphSize = 16.0f;
    inline constexpr float PickerGlyphGap = 8.0f;
    /// 浮层与锚点之间的距离
    inline constexpr float PickerFlyoutGap = 4.0f;
    /// 浮层圆角与配色：沿用 Flyout 通用资源
    inline constexpr float PickerFlyoutCornerRadius = FlyoutCornerRadius;
    inline constexpr float PickerFlyoutBorderThickness = FlyoutBorderThickness;
    inline constexpr Color PickerFlyoutBackground = FlyoutBackground;
    inline constexpr Color PickerFlyoutBorderColor = SurfaceStrokeColorFlyout;
    /// 文字 / 占位符 / 禁用态
    inline constexpr Color PickerForeground = TextFillColorPrimary;
    inline constexpr Color PickerPlaceholderForeground = TextFillColorSecondary;
    inline constexpr Color PickerForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color PickerGlyphForeground = TextFillColorSecondary;
    inline constexpr Color PickerGlyphForegroundDisabled = TextFillColorDisabled;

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
            .Background(ControlFillColorTertiary)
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
    /// 当前值 / 悬停 / 按下的行底色与圆角
    inline constexpr float TimeColumnItemCornerRadius = ControlCornerRadius;
    inline constexpr Color TimeColumnItemFill = ControlFillColorSecondary;
    inline constexpr Color TimeColumnItemFillPointerOver = SubtleFillColorSecondary;
    inline constexpr Color TimeColumnItemFillPressed = ControlFillColorTertiary;
    inline constexpr Color TimeColumnForeground = TextFillColorPrimary;
    inline constexpr Color TimeColumnForegroundSecondary = TextFillColorSecondary;
    inline constexpr Color TimeColumnForegroundTertiary = TextFillColorTertiary;
    inline constexpr Color TimeColumnForegroundDisabled = TextFillColorDisabled;

    //==================== TabView ====================
    /// 标签条高度
    inline constexpr float TabViewHeaderHeight = 40.0f;
    /// 单个标签的最小宽度、左右内边距
    inline constexpr float TabViewTabMinWidth = 80.0f;
    inline constexpr float TabViewTabPadding = 12.0f;
    inline constexpr float TabViewFontSize = 14.0f;
    /// 标签上方两角圆角（标签贴着标签条底部，下方保持直角）
    inline constexpr float TabViewTabCornerRadius = 8.0f;
    /// 选中标签底部的强调色横条高度
    inline constexpr float TabViewIndicatorHeight = 2.0f;
    inline constexpr float TabViewMinWidth = 280.0f;
    inline constexpr float TabViewMinHeight = 160.0f;

    //==================== TreeView ====================
    /// 行高与每层缩进
    inline constexpr float TreeViewRowHeight = 32.0f;
    inline constexpr float TreeViewIndent = 16.0f;
    /// 行悬停底色的圆角（整行）
    inline constexpr float TreeViewRowCornerRadius = ControlCornerRadius;
    inline constexpr float TreeViewFontSize = 14.0f;
    /// 折叠箭头：可点击区域宽度、与文字之间的间距、箭头外接尺寸与线宽
    inline constexpr float TreeViewExpanderBox = 20.0f;
    inline constexpr float TreeViewChevronSize = 8.0f;
    inline constexpr float TreeViewChevronStroke = 1.5f;
    inline constexpr float TreeViewLabelGap = 4.0f;
    /// 首层左边距 / 文字右侧留白
    inline constexpr float TreeViewLeftInset = 4.0f;
    inline constexpr float TreeViewTextRightInset = 16.0f;

    inline constexpr Color TreeViewRowFillPointerOver = SubtleFillColorSecondary;
    inline constexpr Color TreeViewRowFillSelected = SubtleFillColorTertiary;
    inline constexpr Color TreeViewForeground = TextFillColorPrimary;
    inline constexpr Color TreeViewForegroundDisabled = TextFillColorDisabled;
    inline constexpr Color TreeViewChevronForeground = TextFillColorSecondary;
    inline constexpr Color TreeViewChevronForegroundDisabled = TextFillColorDisabled;

    //==================== VirtualListView ====================
    /// 行悬停底色与圆角
    inline constexpr Color VirtualListRowFillPointerOver = SubtleFillColorSecondary;
    inline constexpr float VirtualListRowCornerRadius = ControlCornerRadius;
    /// 选中行左侧的强调色胶囊（3 × 16、圆角 2，垂直居中贴左边）
    inline constexpr float VirtualListSelectionPillWidth = 3.0f;
    inline constexpr float VirtualListSelectionPillHeight = 16.0f;
    inline constexpr float VirtualListSelectionPillCornerRadius = 2.0f;
    inline constexpr float VirtualListSelectionPillInsetX = 0.0f;
    inline constexpr Color VirtualListSelectionPillFill = AccentFillColorDefault;
    /// 行之间的 1px 分隔线
    inline constexpr float VirtualListRowSeparatorThickness = ControlBorderThickness;
    inline constexpr Color VirtualListRowSeparatorColor = DividerStrokeColorDefault;

    //==================== SplitContainer ====================
    /// 分隔条常态 1px 细线；悬停 / 拖动加粗到 2px
    inline constexpr float SplitterThickness = 1.0f;
    inline constexpr float SplitterThicknessPointerOver = 2.0f;
    inline constexpr float SplitterThicknessPressed = 2.0f;
    /// 命中区域的最小宽度（DIP）：细线也要留出足够抓取范围
    inline constexpr float SplitterHitSize = 8.0f;
    /// 常态描边色 / 悬停较强描边色 / 拖动强调色
    inline constexpr Color SplitterFill = ControlStrokeColorDefault;
    inline constexpr Color SplitterFillPointerOver = ControlStrongStrokeColorDefault;
    inline constexpr Color SplitterFillPressed = AccentFillColorDefault;

    //==================== Switch (ToggleSwitch) ====================
    inline constexpr float SwitchTrackWidth = 40.0f;
    inline constexpr float SwitchTrackHeight = 20.0f;
    inline constexpr float SwitchTrackCornerRadius = 10.0f;
    /// 关态滑块直径
    inline constexpr float SwitchThumbDiameterOff = 12.0f;
    /// 开态滑块直径（略大一圈，贴右侧）
    inline constexpr float SwitchThumbDiameterOn = 14.0f;
    /// 滑块与轨道边缘的间距
    inline constexpr float SwitchThumbInset = 4.0f;
    /// 轨道与文案之间的间距
    inline constexpr float SwitchLabelGap = 10.0f;
    inline constexpr float SwitchFontSize = 14.0f;
    inline constexpr float SwitchMinHeight = 32.0f;

    /// 开态滑块为白色，关态滑块取强描边色（深灰小圆点，WinUI 3 ToggleSwitch 关态）
    inline constexpr Color SwitchThumbFill = Colors::FromArgb(0xFF, 0xFF, 0xFF, 0xFF);
    inline constexpr Color SwitchThumbFillOff = ControlStrongStrokeColorDefault;
    inline constexpr Color SwitchThumbFillDisabled = Colors::FromArgb(0xFF, 0xF3, 0xF3, 0xF3);
    inline constexpr Color SwitchThumbFillOffDisabled = ControlStrongStrokeColorDisabled;
    inline constexpr Color SwitchTextFill = TextFillColorPrimary;
    inline constexpr Color SwitchTextFillDisabled = TextFillColorDisabled;

    /// 轨道填充：关态是透明轨道（只留描边），开态用强调色，悬停 / 按下逐级加深
    inline constexpr Color SwitchTrackFill(bool on, bool enabled, bool pressed, bool hovered)
    {
        if (!enabled)
        {
            return on ? AccentFillColorDisabled : Transparent;
        }
        if (on)
        {
            return pressed ? AccentFillColorTertiary
                : hovered ? AccentFillColorSecondary
                : AccentFillColorDefault;
        }
        // 关态常态不填充，悬停 / 按下才叠一层浅填充
        return pressed ? ControlFillColorTertiary
            : hovered ? ControlFillColorSecondary
            : Transparent;
    }

    /// 轨道描边：开态不再额外描边（由填充色勾边），关态用较强的中性描边
    inline constexpr Color SwitchTrackStroke(bool on, bool enabled)
    {
        if (on)
        {
            return Color{ 0x00, 0x00, 0x00, 0x00 };
        }
        return enabled ? ControlStrongStrokeColorDefault : ControlStrongStrokeColorDisabled;
    }

    //==================== CheckBox / RadioButton ====================
    /// 选择标记（方框 / 圆圈）的边长
    inline constexpr float CheckGlyphSize = 20.0f;
    /// 复选框圆角
    inline constexpr float CheckGlyphCornerRadius = 4.0f;
    /// 标记与文案之间的间距
    inline constexpr float CheckLabelGap = 8.0f;
    /// 整行最小高度（文案 14 + 上下留白）
    inline constexpr float CheckControlMinHeight = 32.0f;
    /// 单选框选中时的中心实心圆直径
    inline constexpr float RadioGlyphDotSize = 10.0f;
    /// 标记描边厚度
    inline constexpr float CheckGlyphStrokeThickness = 1.0f;

    // 以下取自 Fluent 的 ControlAltFill 资源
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

    inline constexpr ButtonColors ButtonNormal{
        ControlFillColorDefault, ControlStrokeColorDefault, TextFillColorPrimary };
    inline constexpr ButtonColors ButtonPointerOver{
        ControlFillColorSecondary, ControlStrokeColorDefault, TextFillColorPrimary };
    inline constexpr ButtonColors ButtonPressed{
        ControlFillColorTertiary, ControlStrokeColorDefault, TextFillColorPrimary };
    inline constexpr ButtonColors ButtonDisabled{
        ControlFillColorDisabled, ControlStrokeColorDefault, TextFillColorDisabled };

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
