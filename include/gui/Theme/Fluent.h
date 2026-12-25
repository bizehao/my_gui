#pragma once

// Fluent 2（WinUI 3）的关键资源值。
//
// 数值与 WinUI / FUI（fredemmott/FUI）StaticTheme 使用的是同一套 Fluent 资源，
// 这里只抽成常量与纯函数，供 Button / TextBlock 等控件对齐外观，不依赖任何控件。
//
// 只收录当前控件用到的那部分；需要更多资源时按同样方式补。
//
// 颜色与尺寸的区别：
//   * 尺寸 / 圆角 / 厚度仍是编译期常量（constexpr），本阶段不数据化；
//   * 颜色是可变变量（inline Color）：初值是 Fluent 浅色主题的值，
//     运行期由 gui::ThemeResources 从 res/Theme/Fluent.xml 覆盖，
//     这样全库 fluent::Xxx 的调用点不需要改就能跟随主题（含明暗切换）。
//     任何把颜色放进常量表达式的位置（static_assert / 数组长度）都是错误的。

#include "gui/Core/Types.h"
#include "gui/Core/Style.h"
#include "gui/Util/Colors.h"

#include <span>

namespace gui::fluent
{
    //==================== 通用度量 ====================
    // 公共度量是可变变量：XML（res/Theme/Fluent.xml）可以覆盖，详见 FluentMetricTable。
    inline float ControlCornerRadius = 4.0f;
    inline float ControlBorderThickness = 1.0f;
    inline float ControlMinWidth = 32.0f;
    inline float ControlMinHeight = 32.0f;
    /// WinUI 默认按钮内边距（ButtonPadding）
    inline Thickness ButtonPadding{ 11.0f, 5.0f, 11.0f, 6.0f };

    //==================== 颜色令牌表 ====================
    // 全部颜色令牌只在这里登记一次：X(名字, A, R, G, B)，数值是 Fluent 浅色主题的初值。
    //   * 声明（本文件的 inline Color 变量）
    //   * 主题模块的「XML 键名 → 变量地址」映射（FluentColorTable）
    //   * ThemeResources::Apply() 的「重置为编译期初值」
    // 都由这张表展开，新增颜色只要加一行。
    //
    // 少数令牌在 Fluent 里本是别名（如 ToolTipBackground = FlyoutBackground），
    // 这里直接写数值：避免了 inline 变量之间的动态初始化顺序依赖，
    // 也让每个键都能在 Theme.xml 里被单独覆盖。
    #define GUI_FLUENT_COLOR_LIST(X) \
        /* ---- 透明 / 文本色 ---- */ \
        X(Transparent, 0x00, 0x00, 0x00, 0x00) \
        X(TextFillColorPrimary, 0xE4, 0x00, 0x00, 0x00) \
        X(TextFillColorSecondary, 0x9E, 0x00, 0x00, 0x00) \
        X(TextFillColorTertiary, 0x72, 0x00, 0x00, 0x00) \
        X(TextFillColorDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- 强调色（Accent） ---- */ \
        X(AccentFillColorDefault, 0xFF, 0x00, 0x5F, 0xB8) \
        X(AccentFillColorSecondary, 0xE6, 0x00, 0x5F, 0xB8) \
        X(AccentFillColorTertiary, 0xCC, 0x00, 0x5F, 0xB8) \
        X(AccentFillColorDisabled, 0x37, 0x00, 0x5F, 0xB8) \
        X(TextOnAccentFillColorPrimary, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(TextOnAccentFillColorSecondary, 0xB3, 0xFF, 0xFF, 0xFF) \
        X(TextOnAccentFillColorDisabled, 0x72, 0xFF, 0xFF, 0xFF) \
        /* 强调色文字（AccentTextFillColorPrimary）：深色下是浅蓝 #60CDFF */ \
        X(AccentTextFillColorPrimary, 0xFF, 0x00, 0x5F, 0xB8) \
        /* ---- 浮层通用（Flyout / ToolTip / ContextMenu） ---- */ \
        X(FlyoutBackground, 0xFF, 0xF9, 0xF9, 0xF9) \
        X(SurfaceStrokeColorFlyout, 0x0F, 0x00, 0x00, 0x00) \
        X(SubtleFillColorSecondary, 0x0A, 0x00, 0x00, 0x00) \
        X(SubtleFillColorTertiary, 0x0F, 0x00, 0x00, 0x00) \
        X(DividerStrokeColorDefault, 0x0F, 0x00, 0x00, 0x00) \
        /* ---- ToolTip（= FlyoutBackground / TextFillColorPrimary / SurfaceStrokeColorFlyout） ---- */ \
        X(ToolTipBackground, 0xFF, 0xF9, 0xF9, 0xF9) \
        X(ToolTipForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(ToolTipBorderColor, 0x0F, 0x00, 0x00, 0x00) \
        /* ---- 通用填充 / 描边（ControlFill / ControlStroke） ---- */ \
        X(ControlFillColorDefault, 0xB3, 0xFF, 0xFF, 0xFF) \
        X(ControlFillColorSecondary, 0x80, 0xF9, 0xF9, 0xF9) \
        X(ControlFillColorTertiary, 0x4D, 0xF9, 0xF9, 0xF9) \
        X(ControlFillColorDisabled, 0x4D, 0xF9, 0xF9, 0xF9) \
        X(ControlStrokeColorDefault, 0x0F, 0x00, 0x00, 0x00) \
        X(ControlStrokeColorSecondary, 0x29, 0x00, 0x00, 0x00) \
        X(ControlStrongStrokeColorDefault, 0x72, 0x00, 0x00, 0x00) \
        X(ControlStrongStrokeColorDisabled, 0x37, 0x00, 0x00, 0x00) \
        X(ControlStrongFillColorDefault, 0x72, 0x00, 0x00, 0x00) \
        X(ControlStrongFillColorDisabled, 0x37, 0x00, 0x00, 0x00) \
        /* ---- Card ---- */ \
        X(CardBackgroundFillColorDefault, 0xB3, 0xFF, 0xFF, 0xFF) \
        X(CardStrokeColorDefault, 0x0F, 0x00, 0x00, 0x00) \
        /* ---- 页面级表面 / 层（Gallery 这类宿主用的通用底色） ---- */ \
        X(SolidBackgroundFillColorBase, 0xFF, 0xF3, 0xF3, 0xF3) \
        X(SolidBackgroundFillColorSecondary, 0xFF, 0xEE, 0xEE, 0xEE) \
        X(LayerFillColorAlt, 0xFF, 0xFF, 0xFF, 0xFF) \
        /* ---- ScrollView 滚动条（= ControlStrongFillColorDefault） ---- */ \
        X(ScrollBarThumbFill, 0x72, 0x00, 0x00, 0x00) \
        /* ---- ContextMenu（= Flyout / Subtle / Divider 系列） ---- */ \
        X(ContextMenuBackground, 0xFF, 0xF9, 0xF9, 0xF9) \
        X(ContextMenuBorderColor, 0x0F, 0x00, 0x00, 0x00) \
        X(ContextMenuRowHoverFill, 0x0A, 0x00, 0x00, 0x00) \
        X(ContextMenuForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(ContextMenuForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(ContextMenuShortcutForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(ContextMenuSeparatorColor, 0x0F, 0x00, 0x00, 0x00) \
        /* ---- Slider ---- */ \
        X(SliderTrackFill, 0x72, 0x00, 0x00, 0x00) \
        X(SliderTrackFillDisabled, 0x37, 0x00, 0x00, 0x00) \
        X(SliderThumbFill, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(SliderThumbFillDisabled, 0xFF, 0xF3, 0xF3, 0xF3) \
        X(SliderThumbBorder, 0xFF, 0x00, 0x5F, 0xB8) \
        X(SliderThumbBorderDisabled, 0x37, 0x00, 0x00, 0x00) \
        /* ---- Stepper ---- */ \
        X(StepperButtonFillPointerOver, 0x80, 0xF9, 0xF9, 0xF9) \
        X(StepperButtonFillPressed, 0x4D, 0xF9, 0xF9, 0xF9) \
        X(StepperGlyphFill, 0x9E, 0x00, 0x00, 0x00) \
        X(StepperGlyphFillDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- ColorPicker ---- */ \
        X(ColorPickerBackground, 0xFF, 0xF9, 0xF9, 0xF9) \
        X(ColorPickerBorderColor, 0x0F, 0x00, 0x00, 0x00) \
        X(ColorPickerThumbOutline, 0xE6, 0x00, 0x00, 0x00) \
        X(ColorPickerBarThumbFill, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(ColorPickerBarThumbBorder, 0x0F, 0x00, 0x00, 0x00) \
        X(ColorPickerCheckerLight, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(ColorPickerCheckerDark, 0xFF, 0xCC, 0xCC, 0xCC) \
        X(ColorPickerDisabledOverlay, 0x66, 0xFF, 0xFF, 0xFF) \
        /* ---- Clock ---- */ \
        X(ClockDialFill, 0xB3, 0xFF, 0xFF, 0xFF) \
        X(ClockDialStroke, 0x0F, 0x00, 0x00, 0x00) \
        X(ClockTickFill, 0x72, 0x00, 0x00, 0x00) \
        X(ClockHandFill, 0xE4, 0x00, 0x00, 0x00) \
        X(ClockSecondHandFill, 0xFF, 0x00, 0x5F, 0xB8) \
        /* ---- CalendarView ---- */ \
        X(CalendarHeaderForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(CalendarHeaderForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(CalendarWeekdayForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(CalendarDayForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(CalendarDayForegroundOutside, 0x5C, 0x00, 0x00, 0x00) \
        X(CalendarDayForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(CalendarDayForegroundSelected, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(CalendarDayFillPointerOver, 0x0A, 0x00, 0x00, 0x00) \
        X(CalendarDayFillPressed, 0x4D, 0xF9, 0xF9, 0xF9) \
        X(CalendarDayFillSelected, 0xFF, 0x00, 0x5F, 0xB8) \
        X(CalendarDayFillSelectedDisabled, 0x37, 0x00, 0x5F, 0xB8) \
        X(CalendarTodayStroke, 0xFF, 0x00, 0x5F, 0xB8) \
        X(CalendarTodayStrokeDisabled, 0x37, 0x00, 0x5F, 0xB8) \
        X(CalendarNavForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(CalendarNavForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(CalendarNavFillPointerOver, 0x0A, 0x00, 0x00, 0x00) \
        X(CalendarNavFillPressed, 0x4D, 0xF9, 0xF9, 0xF9) \
        /* ---- DatePicker / TimePicker ---- */ \
        X(PickerFlyoutBackground, 0xFF, 0xF9, 0xF9, 0xF9) \
        X(PickerFlyoutBorderColor, 0x0F, 0x00, 0x00, 0x00) \
        X(PickerForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(PickerPlaceholderForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(PickerForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(PickerGlyphForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(PickerGlyphForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- TimePicker 浮层 ---- */ \
        X(TimeColumnItemFill, 0x80, 0xF9, 0xF9, 0xF9) \
        X(TimeColumnItemFillPointerOver, 0x0A, 0x00, 0x00, 0x00) \
        X(TimeColumnItemFillPressed, 0x4D, 0xF9, 0xF9, 0xF9) \
        X(TimeColumnForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(TimeColumnForegroundSecondary, 0x9E, 0x00, 0x00, 0x00) \
        X(TimeColumnForegroundTertiary, 0x72, 0x00, 0x00, 0x00) \
        X(TimeColumnForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- TreeView ---- */ \
        X(TreeViewRowFillPointerOver, 0x0A, 0x00, 0x00, 0x00) \
        X(TreeViewRowFillSelected, 0x0F, 0x00, 0x00, 0x00) \
        X(TreeViewForeground, 0xE4, 0x00, 0x00, 0x00) \
        X(TreeViewForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        X(TreeViewChevronForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(TreeViewChevronForegroundDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- VirtualListView ---- */ \
        X(VirtualListRowFillPointerOver, 0x0A, 0x00, 0x00, 0x00) \
        X(VirtualListSelectionPillFill, 0xFF, 0x00, 0x5F, 0xB8) \
        X(VirtualListRowSeparatorColor, 0x0F, 0x00, 0x00, 0x00) \
        /* ---- SplitContainer ---- */ \
        X(SplitterFill, 0x0F, 0x00, 0x00, 0x00) \
        X(SplitterFillPointerOver, 0x72, 0x00, 0x00, 0x00) \
        X(SplitterFillPressed, 0xFF, 0x00, 0x5F, 0xB8) \
        /* ---- Switch (ToggleSwitch) ---- */ \
        X(SwitchThumbFill, 0xFF, 0xFF, 0xFF, 0xFF) \
        X(SwitchThumbFillOff, 0x72, 0x00, 0x00, 0x00) \
        X(SwitchThumbFillDisabled, 0xFF, 0xF3, 0xF3, 0xF3) \
        X(SwitchThumbFillOffDisabled, 0x37, 0x00, 0x00, 0x00) \
        X(SwitchTextFill, 0xE4, 0x00, 0x00, 0x00) \
        X(SwitchTextFillDisabled, 0x5C, 0x00, 0x00, 0x00) \
        /* ---- CheckBox / RadioButton（ControlAltFill 系列） ---- */ \
        X(ControlAltFillColorSecondary, 0x06, 0x00, 0x00, 0x00) \
        X(ControlAltFillColorTertiary, 0x0F, 0x00, 0x00, 0x00) \
        X(ControlAltFillColorQuarternary, 0x18, 0x00, 0x00, 0x00) \
        /* ---- TextBox ---- */ \
        /* 选区底色在 Fluent 里是「强调色 + 0x66」，这里按浅色强调色展开； */ \
        /* 深色由 Theme.xml 覆盖（键 TextBoxSelectionBackground）。 */ \
        X(TextBoxSelectionBackground, 0x66, 0x00, 0x5F, 0xB8) \
        X(TextBoxPlaceholderForeground, 0x9E, 0x00, 0x00, 0x00) \
        X(TextBoxScrollBarTrack, 0x06, 0x00, 0x00, 0x00) \
        X(TextBoxScrollBarThumb, 0x72, 0x00, 0x00, 0x00) \
        X(TextBoxScrollBarThumbPointerOver, 0x9E, 0x00, 0x00, 0x00)

    // 展开为 inline Color 变量声明
    #define GUI_FLUENT_COLOR_DECLARE(name, a, r, g, b) \
        inline Color name = Colors::FromArgb(a, r, g, b);
    GUI_FLUENT_COLOR_LIST(GUI_FLUENT_COLOR_DECLARE)
    #undef GUI_FLUENT_COLOR_DECLARE

    /// 颜色令牌表中的一项：XML 键名 + 变量地址
    struct FluentColorEntry
    {
        const wchar_t *name;
        Color *value;
    };

    /// 全部颜色令牌（顺序与 GUI_FLUENT_COLOR_LIST 一致）。
    /// 主题模块用它建立「XML 键名 → 变量地址」映射；名字同时就是 Theme.xml 的键名。
    inline std::span<const FluentColorEntry> FluentColorTable()
    {
        static const FluentColorEntry table[] = {
    #define GUI_FLUENT_COLOR_ENTRY(name, a, r, g, b) { L## #name, &name },
            GUI_FLUENT_COLOR_LIST(GUI_FLUENT_COLOR_ENTRY)
    #undef GUI_FLUENT_COLOR_ENTRY
        };
        return table;
    }

    //==================== 浮层通用度量 ====================
    inline float FlyoutBorderThickness = ControlBorderThickness;
    inline float FlyoutCornerRadius = 8.0f;

    //==================== ToolTip 度量 ====================
    inline float ToolTipBorderThickness = FlyoutBorderThickness;
    inline float ToolTipCornerRadius = 4.0f;
    inline float ToolTipFontSize = 12.0f;
    /// 内边距比上多留一点：给折行文本留出下沿空间
    inline Thickness ToolTipPadding{ 9.0f, 5.0f, 9.0f, 8.0f };
    /// 最大宽度（DIP），超出后折行
    inline float ToolTipMaxWidth = 320.0f;

    //==================== Card ====================
    inline float CardCornerRadius = 8.0f;
    inline float CardBorderThickness = ControlBorderThickness;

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
    inline float ContextMenuCornerRadius = FlyoutCornerRadius;
    inline float ContextMenuBorderThickness = FlyoutBorderThickness;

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

    //==================== TextBlock ====================
    inline float TextBlockFontSize = 14.0f;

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
    /// 容器圆角（浮层卡片风格）与色域 / 滑条圆角
    inline float ColorPickerCornerRadius = FlyoutCornerRadius;
    inline float ColorPickerSpectrumCornerRadius = ControlCornerRadius;
    inline constexpr float ColorPickerBarCornerRadius = 2.0f;
    inline constexpr float ColorPickerPadding = 8.0f;
    inline constexpr float ColorPickerMinWidth = 120.0f;
    inline constexpr float ColorPickerMinHeight = 96.0f;
    /// 色域内圆形标记的外半径
    inline constexpr float ColorPickerThumbRadius = 7.0f;
    /// 滑条上横向标记的高度与描边线宽
    inline constexpr float ColorPickerBarThumbThickness = 4.0f;
    inline float ColorPickerBarThumbBorderThickness = ControlBorderThickness;
    /// 透明度滑条棋盘格边长
    inline constexpr float ColorPickerCheckerSize = 6.0f;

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
    inline float ClockDialStrokeThickness = ControlBorderThickness;

    //==================== CalendarView ====================
    /// 日期格尺寸（7 列 × 6 行）与悬停 / 按下的整格圆角
    inline constexpr float CalendarCellWidth = 40.0f;
    inline constexpr float CalendarCellHeight = 40.0f;
    inline float CalendarDayCornerRadius = ControlCornerRadius;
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
    inline float CalendarFlyoutCornerRadius = FlyoutCornerRadius;

    //==================== DatePicker / TimePicker ====================
    inline float PickerHeight = 32.0f;
    inline float PickerMinWidth = 150.0f;
    inline float PickerFontSize = 14.0f;
    /// 文本左内缩
    inline float PickerTextInset = 11.0f;
    /// 文字上下留白：高度 = max(PickerHeight, 文本高 + 2 × 该值)
    inline float PickerTextPaddingY = 6.0f;
    /// 右侧图标尺寸与图标与文本之间的最小间距
    inline float PickerGlyphSize = 16.0f;
    inline float PickerGlyphGap = 8.0f;
    /// 浮层与锚点之间的距离
    inline float PickerFlyoutGap = 4.0f;
    /// 浮层圆角与配色：沿用 Flyout 通用资源
    inline float PickerFlyoutCornerRadius = FlyoutCornerRadius;
    inline float PickerFlyoutBorderThickness = FlyoutBorderThickness;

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
    inline float TimeColumnItemCornerRadius = ControlCornerRadius;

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
    inline float TreeViewRowCornerRadius = ControlCornerRadius;
    inline constexpr float TreeViewFontSize = 14.0f;
    /// 折叠箭头：可点击区域宽度、与文字之间的间距、箭头外接尺寸与线宽
    inline constexpr float TreeViewExpanderBox = 20.0f;
    inline constexpr float TreeViewChevronSize = 8.0f;
    inline constexpr float TreeViewChevronStroke = 1.5f;
    inline constexpr float TreeViewLabelGap = 4.0f;
    /// 首层左边距 / 文字右侧留白
    inline constexpr float TreeViewLeftInset = 4.0f;
    inline constexpr float TreeViewTextRightInset = 16.0f;

    //==================== VirtualListView ====================
    inline float VirtualListRowCornerRadius = ControlCornerRadius;
    /// 选中行左侧的强调色胶囊（3 × 16、圆角 2，垂直居中贴左边）
    inline constexpr float VirtualListSelectionPillWidth = 3.0f;
    inline constexpr float VirtualListSelectionPillHeight = 16.0f;
    inline constexpr float VirtualListSelectionPillCornerRadius = 2.0f;
    inline constexpr float VirtualListSelectionPillInsetX = 0.0f;
    /// 行之间的 1px 分隔线
    inline float VirtualListRowSeparatorThickness = ControlBorderThickness;

    //==================== SplitContainer ====================
    /// 分隔条常态 1px 细线；悬停 / 拖动加粗到 2px
    inline constexpr float SplitterThickness = 1.0f;
    inline constexpr float SplitterThicknessPointerOver = 2.0f;
    inline constexpr float SplitterThicknessPressed = 2.0f;
    /// 命中区域的最小宽度（DIP）：细线也要留出足够抓取范围
    inline constexpr float SplitterHitSize = 8.0f;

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

    /// 轨道填充：关态是透明轨道（只留描边），开态用强调色，悬停 / 按下逐级加深
    inline Color SwitchTrackFill(bool on, bool enabled, bool pressed, bool hovered)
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
    inline Color SwitchTrackStroke(bool on, bool enabled)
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

    //==================== TextBox ====================
    inline constexpr float TextBoxFontSize = 14.0f;
    inline constexpr float TextBoxMinHeight = 32.0f;
    /// 内容内边距（对应 WinUI 的 TextBoxPadding）
    inline constexpr Thickness TextBoxPadding{ 10.0f, 5.0f, 10.0f, 5.0f };
    /// 聚焦时底部的强调色下划线厚度（其余三边仍是 1px 描边）
    inline constexpr float TextBoxFocusUnderlineHeight = 2.0f;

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

    // 颜色是可变变量，状态色不能像以前那样存成常量快照（否则主题切换后按钮
    // 会一直用旧主题的颜色）；这里改成按调用时刻现算。
    inline ButtonColors ButtonNormal()
    {
        return { ControlFillColorDefault, ControlStrokeColorDefault, TextFillColorPrimary };
    }

    inline ButtonColors ButtonPointerOver()
    {
        return { ControlFillColorSecondary, ControlStrokeColorDefault, TextFillColorPrimary };
    }

    inline ButtonColors ButtonPressed()
    {
        return { ControlFillColorTertiary, ControlStrokeColorDefault, TextFillColorPrimary };
    }

    inline ButtonColors ButtonDisabled()
    {
        return { ControlFillColorDisabled, ControlStrokeColorDefault, TextFillColorDisabled };
    }

    inline ButtonColors AccentButtonNormal()
    {
        return { AccentFillColorDefault, Transparent, TextOnAccentFillColorPrimary };
    }

    inline ButtonColors AccentButtonPointerOver()
    {
        return { AccentFillColorSecondary, Transparent, TextOnAccentFillColorSecondary };
    }

    inline ButtonColors AccentButtonPressed()
    {
        return { AccentFillColorTertiary, Transparent, TextOnAccentFillColorSecondary };
    }

    /// 禁用强调按钮：Fluent 的 AccentButtonBackgroundDisabled（浅色下与 ControlFillColorDisabled 同值）
    inline ButtonColors AccentButtonDisabled()
    {
        return { ControlFillColorDisabled, Transparent, TextFillColorDisabled };
    }

    /// 按状态取按钮配色（与 WinUI 的 ButtonBackground / PointerOver / Pressed / Disabled 对应）
    inline ButtonColors ButtonStateColors(
        bool accent, bool enabled, bool pressed, bool hovered)
    {
        if (!enabled) return accent ? AccentButtonDisabled() : ButtonDisabled();
        if (pressed) return accent ? AccentButtonPressed() : ButtonPressed();
        if (hovered) return accent ? AccentButtonPointerOver() : ButtonPointerOver();
        return accent ? AccentButtonNormal() : ButtonNormal();
    }

    /// 生成按钮的四态样式表：普通 / 悬停 / 按下 / 禁用，全部取自 Fluent 资源。
    /// 只包含合成层可表达的外观（背景 / 描边）；前景色属于文案自绘内容，
    /// 由 Button 自己按 ButtonStateColors() 的状态取色。
    inline ControlStyle ButtonStyle(bool accent)
    {
        const ButtonColors normal = accent ? AccentButtonNormal() : ButtonNormal();
        const ButtonColors hover = accent ? AccentButtonPointerOver() : ButtonPointerOver();
        const ButtonColors pressed = accent ? AccentButtonPressed() : ButtonPressed();
        const ButtonColors disabled = accent ? AccentButtonDisabled() : ButtonDisabled();

        ControlStyle style;

        style.normal
            .Background(normal.background)
            .BorderColor(normal.border);

        style.pointerOver
            .Background(hover.background)
            .BorderColor(hover.border);

        style.pressed
            .Background(pressed.background)
            .BorderColor(pressed.border);

        style.disabled
            .Background(disabled.background)
            .BorderColor(disabled.border);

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
    //==================== 尺寸 / 内边距令牌表 ====================
    // 公共度量（圆角、边框厚度、最小尺寸、内边距、字号）可由 res/Theme/Fluent.xml 覆盖：
    //   <Length Key="ControlCornerRadius">4</Length>
    //   <Thickness Key="ButtonPadding">11,5,11,6</Thickness>
    // 控件专属度量（滚动条、日历、色板等）仍是编译期常量，需要时再逐项纳管。

    /// 尺寸令牌的值类型
    enum class FluentMetricKind
    {
        Length,    ///< 单个 float
        Thickness, ///< 四边内边距（Left, Top, Right, Bottom）
    };

    /// 尺寸令牌表中的一项：XML 键名 + 类型 + 变量地址
    struct FluentMetricEntry
    {
        const wchar_t *name;
        FluentMetricKind kind;
        void *value;
    };

    /// 全部可配置的尺寸令牌
    inline std::span<const FluentMetricEntry> FluentMetricTable()
    {
        static const FluentMetricEntry table[] = {
    #define GUI_FLUENT_METRIC_ENTRY(name, kind) { L## #name, FluentMetricKind::kind, &name },
            GUI_FLUENT_METRIC_ENTRY(ControlCornerRadius, Length)
            GUI_FLUENT_METRIC_ENTRY(ControlBorderThickness, Length)
            GUI_FLUENT_METRIC_ENTRY(ControlMinWidth, Length)
            GUI_FLUENT_METRIC_ENTRY(ControlMinHeight, Length)
            GUI_FLUENT_METRIC_ENTRY(ButtonPadding, Thickness)
            GUI_FLUENT_METRIC_ENTRY(FlyoutBorderThickness, Length)
            GUI_FLUENT_METRIC_ENTRY(FlyoutCornerRadius, Length)
            GUI_FLUENT_METRIC_ENTRY(ToolTipCornerRadius, Length)
            GUI_FLUENT_METRIC_ENTRY(ToolTipFontSize, Length)
            GUI_FLUENT_METRIC_ENTRY(ToolTipPadding, Thickness)
            GUI_FLUENT_METRIC_ENTRY(ToolTipMaxWidth, Length)
            GUI_FLUENT_METRIC_ENTRY(CardCornerRadius, Length)
            GUI_FLUENT_METRIC_ENTRY(TextBlockFontSize, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerHeight, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerMinWidth, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerFontSize, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerTextInset, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerTextPaddingY, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerGlyphSize, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerGlyphGap, Length)
            GUI_FLUENT_METRIC_ENTRY(PickerFlyoutGap, Length)
    #undef GUI_FLUENT_METRIC_ENTRY
        };
        return table;
    }
} // namespace gui::fluent

