# 主题资源化方案：把通用视觉变量收敛到 Theme.xml 并支持明暗切换

> 本文件只做方案整理，不含代码改动。

## 1. 目标

- 通用视觉资源（颜色、尺寸、圆角、厚度、字号）从 C++ 编译期常量改为数据驱动的 XML 资源字典。
- 支持 `Light` / `Dark` 两套值，运行时切换，无需重启。
- 控件默认样式随主题变化；用户显式设置的属性不被主题覆盖。
- Markup（XML UI）里的 `{ThemeResource ...}` 引用在切换主题后同步更新。

## 2. 现状盘点

| 项 | 现状 |
| --- | --- |
| 主题模块 | `include/gui/Theme/Fluent.h`，665 行、275 个 `inline constexpr`，其中 122 个颜色 |
| 引用密度 | `src/Controls` 下 26 个实现、约 428 处 `fluent::` 引用 |
| 派生逻辑 | `SwitchTrackFill()`、`ButtonStyle()`、`TabView*` 等以 `constexpr` 函数表达「按状态/开关取色」 |
| Markup 资源 | `src/Markup/Markup.cpp` 里 `FluentResources()` 手工抄了 17 个颜色成 `ResourceMap` |
| 样式系统 | `PseudoStyle` 在控件构造时把默认值解析成具体 `Color`；`ApplyStyle()` 统一取色 |

关键结论：**颜色本身可以完全数据化，但「条件派生」不能进 XML**（XML 不适合表达 `if (hovered && !selected)` 这类规则）。因此方案必须是「值数据化 + 规则留在 C++」。

## 3. 设计原则

1. **三层令牌**
   - 基础值（XML 里存的字面量，如 `#B3FFFFFF`）
   - 语义令牌（代码里用的名字，如 `ControlFillColorDefault`）
   - 派生规则（C++ 函数，输入是语义令牌取到的值）
2. **XML 只存值，不存逻辑**。
3. **编译期常量保留为兜底**：没加载 Theme.xml 时行为与今天完全一致，便于渐进迁移与回归。
4. **名字只在启动时解析一次**：运行期走整数索引，避免每帧字符串查表。
5. **显式属性优先**：主题只影响「未显式设置」的属性，沿用现有样式优先级规则。

## 4. Theme.xml 结构（草案）

单文件、双字典，便于明暗对照维护：

```xml
<Theme xmlns="gui.theme">
  <!-- 两种主题共用的值：写在这里，ThemeDictionaries 里的同名项可覆盖 -->
  <Resources>
    <Resource Key="ControlCornerRadius" Type="Length">4</Resource>
    <Resource Key="ControlBorderThickness" Type="Length">1</Resource>
    <Resource Key="TextFillColorPrimary" Type="Color">#E4000000</Resource>
  </Resources>

  <ThemeDictionaries>
    <Dictionary Theme="Light"/>
    <Dictionary Theme="Dark">
      <Resource Key="TextFillColorPrimary">#FFFFFF</Resource>
      <Resource Key="ControlFillColorDefault">#0FFFFFFF</Resource>
      <Resource Key="CardBackgroundFillColorDefault">#0DFFFFFF</Resource>
    </Dictionary>
  </ThemeDictionaries>
</Theme>
```

- 支持类型：`Color`、`Length`（DIP 单值）、`Thickness`（4 值）。字号复用 `Length`。
- 键名沿用 WinUI 3 官方 token 名，方便与官方文档逐个对表。
- `Dark` 字典只写与 `Light` 不同的项，减少维护量。
- 文件位置建议 `res/Theme/Fluent.xml`，与现有 `res/` 资源一致；可再拆 `Fluent.xaml` 风格的分文件，但初期单文件更省事。

## 5. 运行时结构

```
include/gui/Theme/ThemeToken.h       // 令牌枚举（由字符串表生成/手写）
include/gui/Theme/ThemeResources.h   // 加载、查询、切换、(可选)热重载
src/Theme/ThemeResources.cpp
res/Theme/Fluent.xml
```

- `ThemeResources`（进程级单例）
  - `Load(path)`：解析 XML → 两套 `vector<Value>`（按枚举索引）
  - `Color(ThemeToken)` / `Length(ThemeToken)` / `Thickness(ThemeToken)`：`inline`、O(1)
  - `SetTheme(Theme)`：切换当前表 → 广播变更
  - `AddThemeChanged(handler)`：控件/窗口订阅
- 令牌枚举由 XML 键名表在启动时建立映射（`ControlFillColorDefault -> Token::ControlFillColorDefault`），未识别的键记警告并忽略。
- 与 `Fluent.h` 的关系（推荐）：`Fluent.h` 保留常量作为**默认值**，`fluent::X` 逐步改成 `Theme::Color(Token::X)`；若 XML 未加载，`Theme::Color` 直接返回编译期默认值。

## 6. 与控件样式系统的衔接

1. **PseudoStyle 默认值**：`Control` 构造时和收到 `ThemeChanged` 时，用「当前主题 + 控件类型默认值」重新解析一次。
2. **派生规则**：`ButtonStyle()`、`SwitchTrackFill()`、`CheckBox` 状态色等改成读取 `Theme::Color(...)` 后计算，规则本身不动。
3. **重绘/重排**：
   - 纯颜色变化 → 全树 `InvalidateRender`
   - 尺寸类令牌变化（高度、厚度、圆角、字号）→ `InvalidateMeasure` + `InvalidateRender`
4. **窗口层**：切换时同步 `DWM` 标题栏明暗、`DWMWA_CAPTION_COLOR`、窗口类背景刷（复用上次修白边用的 `SetBackgroundColor`）。
5. **Markup 的 `{ThemeResource}`**：`FluentResources()` 改为从 `ThemeResources` 取值；标记中已解析并缓存的值在主题切换后重新解析（需要记录「哪些属性来自资源引用」）。

## 7. 迁移路线（分阶段，每阶段可独立合入与回滚）

**Phase 0：骨架与测试**
- Theme.xml 解析器 + `ThemeResources` + 令牌枚举 + 单元测试（解析、类型校验、缺键兜底、明暗覆盖）
- 不改变任何控件行为

**Phase 1：颜色令牌（122 个）**
- 先做通用色板（Text/Control/Accent/Stroke/Subtle/Flyout/Divider 约 40 个），再做控件专属色
- `fluent::ColorX` 调用点替换为 `Theme::Color(Token::X)`（可先加一层同名 `inline` 函数减少 diff）
- 本阶段结束即可支持「颜色层面」的明暗切换

**Phase 2：尺寸与字号**
- `Length` 类令牌（高度 32、圆角 4/8、行高 32/40/48、字号 12/14 等）
- 这些值变化会引发布局，需正确触发 `InvalidateMeasure`
- 注意：少数被用于常量表达式的尺寸（数组大小、`static_assert`）必须保留 `constexpr`，不能数据化

**Phase 3：切换入口与生态**
- `ThemeManager::SetTheme(Light/Dark)` + 窗口标题栏联动
- Gallery 加「明暗切换」开关；`DebugWindow` 等内置窗口跟随
- Markup 的 `{ThemeResource}` 动态更新
- 可选：Theme.xml 热重载（复用现有 Markup 热重载管线，仅重解析资源并触发重绘）

## 8. 性能策略

- 启动时一次性加载与解析，运行期只做数组索引。
- 控件在 `ApplyStyle()` 里取色（本来就只在状态变化时跑），不做每帧查表。
- 主题切换是低频操作：直接全树标脏重绘一次，不做增量。
- 同主题重复设置时短路返回。
- 尺寸令牌若在 `MeasureOverride` 里被频繁读取，可缓存到成员（构造 + 主题变更时刷新）。

## 9. 风险与取舍

| 风险 | 说明 / 对策 |
| --- | --- |
| 派生规则无法进 XML | 规则留在 C++，XML 只提供它需要的语义色 |
| `constexpr` 依赖 | 颜色无风险；尺寸若有常量表达式用途必须保留常量（Phase 2 逐项确认） |
| 明暗取值正确性 | 122 个颜色需要人工校对，建议直接照抄 WinUI 3 官方 Light/Dark token 表 |
| 显式属性与主题冲突 | 保持「本地值 > 主题默认值」；用户设过的颜色不随主题变化 |
| 布局抖动 | 尺寸令牌变化才重排，颜色变化只重绘 |
| 切换后残留旧色 | 检查所有 `ApplyStyle`/`SyncVisual` 路径，确保主题变更后全部重跑 |
| 弹出层/浮层 | Popup、ContextMenu、ToolTip 各自是独立视觉层，需要订阅 `ThemeChanged` |
| 多窗口不同主题 | 若将来需要，`ThemeResources` 要按窗口持有；初期先做全局单例 |

## 10. 验收标准

- 未放置 Theme.xml 时，全部示例与测试行为与当前完全一致。
- Gallery 14 个页面在 Light/Dark 下都无残留异色元素（含 ToolTip、ContextMenu、DatePicker 浮层）。
- 切换主题后不需要重启，界面立即更新；滚动位置、焦点、展开状态不丢失。
- `ctest` 全绿（历史遗留的 `RenderLayoutDirty` 失败除外）。
- Theme.xml 缺键、类型错误、未知键都只告警不崩溃，回落到编译期默认值。

## 11. 待确认的决策

1. **默认值来源**：`Fluent.h` 保留为唯一默认来源、XML 只做覆盖（推荐，迁移风险最小）；还是 XML 成为唯一来源（Fluent.h 只留枚举）。
2. **本次范围**：只做颜色（Phase 1，能立刻看到明暗切换）还是颜色 + 尺寸一次做完。
3. **主题作用域**：全局单例（简单）还是每窗口独立（多窗口场景）。
4. **Theme.xml 热重载**：是否与现有 Markup 热重载一起打通。
