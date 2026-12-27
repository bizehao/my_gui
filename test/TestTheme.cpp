//====================================================================
//  主题资源（Theme.xml → fluent:: 颜色变量）验证：
//    * 4 种颜色写法（#RGB / #ARGB / #RRGGBB / #AARRGGBB）
//    * <Resources> 基线 + Light / Dark 字典的覆盖顺序
//    * 未登记键保留为 App 资源、非法文件不破坏当前值
//    * Apply(Dark) 改变颜色、切回 Light 恢复编译期初值
//    * 热重载：文件 mtime 变化后重新加载并应用
//  控制台断言程序，不开窗口。
//====================================================================

#include <gui/Theme/ThemeResources.h>
#include <gui/Theme/Fluent.h>
#include <gui/Controls/Button.h>
#include <gui/Util/Colors.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>

namespace
{
	int g_failed = 0;
	int g_total = 0;

	void Check(bool ok, const char *what)
	{
		++g_total;
		if (!ok)
		{
			++g_failed;
			std::printf("FAIL %s\n", what);
		}
	}

	/// 写一份 XML 到磁盘（UTF-8，无 BOM：Util::readFileText 会按 UTF-8 认）
	void WriteXml(const std::filesystem::path &path, const char *content)
	{
		std::ofstream file{ path, std::ios::binary | std::ios::trunc };
		file.write(content, static_cast<std::streamsize>(std::char_traits<char>::length(content)));
	}

	const char *kFourFormats = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Color Key="TextFillColorPrimary">#112233</Color>
    <Color Key="TextFillColorSecondary">#8ABC</Color>
    <Color Key="TextFillColorTertiary">#ABC</Color>
    <Color Key="ControlFillColorDefault">#80112233</Color>
    <Color Key="NotARegisteredToken">#FFFFFF</Color>
  </Resources>
</Theme>
)";

	const char *kDictionaries = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Color Key="TextFillColorPrimary">#112233</Color>
    <Color Key="DividerStrokeColorDefault">#01020304</Color>
  </Resources>
  <ThemeDictionaries>
    <Dictionary Theme="Light">
      <Color Key="TextFillColorPrimary">#AABBCCDD</Color>
      <Float Key="ControlCornerRadius">5</Float>
      <Thickness Key="ButtonPadding">10,4,10,5</Thickness>
    </Dictionary>
    <Dictionary Theme="Dark">
      <Color Key="TextFillColorPrimary">#445566</Color>
      <Color Key="AccentFillColorDefault">#FF60CDFF</Color>
      <Float Key="ControlCornerRadius">7</Float>
    </Dictionary>
  </ThemeDictionaries>
</Theme>
)";

	/// 任意主题名与 Default 回退字典
	const char *kNamedDictionaries = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources><Color Key="TextFillColorPrimary">#112233</Color></Resources>
  <ThemeDictionaries>
    <Dictionary Theme="Default">
      <Color Key="TextFillColorPrimary">#445566</Color>
      <Float Key="ControlCornerRadius">4</Float>
    </Dictionary>
    <Dictionary Theme="Light"><Color Key="TextFillColorPrimary">#AABBCC</Color></Dictionary>
    <Dictionary Theme="HighContrast">
      <Color Key="TextFillColorPrimary">#FFFFFF</Color>
      <Float Key="ControlCornerRadius">9</Float>
    </Dictionary>
  </ThemeDictionaries>
</Theme>
)";

	/// 只有 Dark 覆盖：Light 应当回落到编译期初值
	const char *kDarkOnly = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <ThemeDictionaries>
    <Dictionary Theme="Light"/>
    <Dictionary Theme="Dark">
      <Color Key="TextFillColorPrimary">#FFFFFF</Color>
    </Dictionary>
  </ThemeDictionaries>
</Theme>
)";

	/// 颜色值非法：整份文件按失败处理
	const char *kBadColor = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Color Key="TextFillColorPrimary">#ZZZZZZ</Color>
  </Resources>
</Theme>
)";

	/// 尺寸 / 内边距令牌：Length 单值、Thickness 多值、派生项联动
	const char *kMetrics = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Float Key="ControlCornerRadius">6</Float>
    <Float Key="ControlBorderThickness">2</Float>
    <Thickness Key="ButtonPadding">12,3</Thickness>
    <Float Key="TextBlockFontSize">15</Float>
  </Resources>
</Theme>
)";

	/// 尺寸令牌类型写错（Length 的位置给了 Thickness）：整份文件按失败处理
	const char *kBadMetric = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Thickness Key="ControlCornerRadius">1,2</Thickness>
  </Resources>
</Theme>
)";

	/// 不是合法 XML：同样按失败处理
	const char *kBrokenXml = R"(<Theme><Resources><Color Key="TextFillColorPrimary">#112233)";

	const char *kHotReloadV1 = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Color Key="TextFillColorTertiary">#010101</Color>
  </Resources>
</Theme>
)";

	const char *kHotReloadV2 = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme xmlns="gui.theme">
  <Resources>
    <Color Key="TextFillColorTertiary">#020202</Color>
  </Resources>
</Theme>
)";
} // namespace

int main()
{
	using namespace gui;

	// 断言默认只弹窗口：改成写 stderr，控制台里能看到
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	::SetConsoleOutputCP(CP_UTF8);

	ThemeResources &theme = ThemeResources::Instance();

	// 初始状态：编译期初值（Fluent 浅色）
	const Color defaultPrimary = fluent::TextFillColorPrimary;
	Check(theme.Current() == ThemeMode::Light, "initial mode is Light");
	Check(fluent::SameColor(defaultPrimary, Colors::FromArgb(0xE4, 0x00, 0x00, 0x00)),
		"initial TextFillColorPrimary is the compile-time default");
	Check(theme.LoadFromFile(L"definitely-missing-theme.xml") == false,
		"missing file returns false");

	// 主题变更事件：每次 Apply 广播一次（LoadFromFile 成功后也会 Apply 一次）
	int changedCount = 0;
	ThemeMode lastMode = ThemeMode::Light;
	const auto token = theme.ThemeChanged([&changedCount, &lastMode](ThemeMode mode)
	{
		++changedCount;
		lastMode = mode;
	});

	const std::filesystem::path dir =
		std::filesystem::temp_directory_path() / L"my_gui_theme_test";
	std::filesystem::create_directories(dir);
	const std::filesystem::path file = dir / L"Fluent.xml";

	// 1. 四种颜色写法
	{
		WriteXml(file, kFourFormats);
		Check(theme.LoadFromFile(file), "four color formats load ok");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0x11, 0x22, 0x33)),
			"#RRGGBB parsed");
		Check(fluent::SameColor(fluent::TextFillColorSecondary, Colors::FromArgb(0x88, 0xAA, 0xBB, 0xCC)),
			"#ARGB parsed");
		Check(fluent::SameColor(fluent::TextFillColorTertiary, Colors::FromRgb(0xAA, 0xBB, 0xCC)),
			"#RGB parsed");
		Check(fluent::SameColor(fluent::ControlFillColorDefault, Colors::FromArgb(0x80, 0x11, 0x22, 0x33)),
			"#AARRGGBB parsed");
		// 未登记键保留为 App 资源，但不写任何 fluent:: 变量
		Check(theme.StaticResources().find(L"NotARegisteredToken") != theme.StaticResources().end()
			&& fluent::SameColor(fluent::DividerStrokeColorDefault, Colors::FromArgb(0x0F, 0x00, 0x00, 0x00)),
			"unregistered key retained without changing fluent tokens");
	}

	// 1.5 尺寸 / 内边距令牌
	{
		WriteXml(file, kMetrics);
		Check(theme.LoadFromFile(file), "metrics load ok");
		Check(fluent::ControlCornerRadius == 6.0f, "Length token applied");
		Check(fluent::ButtonPadding.Left == 12.0f && fluent::ButtonPadding.Top == 3.0f &&
			  fluent::ButtonPadding.Right == 12.0f && fluent::ButtonPadding.Bottom == 3.0f,
			"Thickness 2-value parsed");
		Check(fluent::TextBlockFontSize == 15.0f, "font size token applied");
		// 派生项跟随主令牌
		Check(fluent::TreeViewRowCornerRadius == 6.0f, "derived corner radius follows main token");
		Check(fluent::CardBorderThickness == 2.0f, "derived border thickness follows main token");

		WriteXml(file, kBadMetric);
		Check(theme.LoadFromFile(file) == false, "metric type mismatch rejected");
		Check(fluent::ControlCornerRadius == 6.0f, "failed load keeps previous metrics");
	}

	// 1.6 标签与 C++ 类型一一对应：float 变量用 <Float>，四值变量用 <Thickness>；
	//     换成 <LengthValue> / <LengthThickness> 等其它类型按不匹配处理。
	{
		const char *kTypedTokens = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme>
  <Resources>
    <Float Key="ControlCornerRadius">7</Float>
    <Thickness Key="ButtonPadding">4,2</Thickness>
  </Resources>
</Theme>
)";
		WriteXml(file, kTypedTokens);
		Check(theme.LoadFromFile(file), "Float / Thickness accepted for fluent tokens");
		Check(fluent::ControlCornerRadius == 7.0f && fluent::ButtonPadding == (Thickness{ 4, 2 }),
			"Float / Thickness written to fluent tokens");

		const char *kLengthValueToken = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme>
  <Resources>
    <LengthValue Key="ControlCornerRadius">7</LengthValue>
  </Resources>
</Theme>
)";
		WriteXml(file, kLengthValueToken);
		Check(theme.LoadFromFile(file) == false, "LengthValue rejected for float token");
		Check(fluent::ControlCornerRadius == 7.0f, "rejected LengthValue keeps previous token");

		const char *kPercentToken = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme>
  <Resources>
    <Float Key="ControlCornerRadius">50%</Float>
  </Resources>
</Theme>
)";
		WriteXml(file, kPercentToken);
		Check(theme.LoadFromFile(file) == false, "percent rejected even on Float token");
		Check(fluent::ControlCornerRadius == 7.0f, "rejected percent keeps previous token");
	}

	// 2. Resources 基线 + Light / Dark 字典的覆盖顺序
	{
		WriteXml(file, kDictionaries);
		Check(theme.LoadFromFile(file), "dictionaries load ok");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromArgb(0xAA, 0xBB, 0xCC, 0xDD)),
			"Light dictionary overrides Resources");
		Check(fluent::SameColor(fluent::DividerStrokeColorDefault, Colors::FromArgb(0x01, 0x02, 0x03, 0x04)),
			"Resources baseline applied");
		Check(fluent::ControlCornerRadius == 5.0f, "Light metric override applied");
		Check(fluent::ButtonPadding.Left == 10.0f && fluent::ButtonPadding.Top == 4.0f,
			"Light thickness override applied");
		Check(fluent::TreeViewRowCornerRadius == 5.0f, "derived metric follows Light override");

		const int beforeDark = changedCount;
		theme.Apply(ThemeMode::Dark);
		Check(theme.Current() == ThemeMode::Dark, "Current() reports Dark");
		Check(changedCount == beforeDark + 1 && lastMode == ThemeMode::Dark,
			"ThemeChanged fired once with the new mode on Apply(Dark)");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0x44, 0x55, 0x66)),
			"Dark dictionary overrides Light");
		Check(fluent::SameColor(fluent::AccentFillColorDefault, Colors::FromArgb(0xFF, 0x60, 0xCD, 0xFF)),
			"Dark accent applied");
		Check(fluent::SameColor(fluent::DividerStrokeColorDefault, Colors::FromArgb(0x01, 0x02, 0x03, 0x04)),
			"Resources baseline still applied in Dark");
		Check(fluent::ControlCornerRadius == 7.0f, "Dark metric override applied");
		Check(fluent::ButtonPadding.Left == 11.0f,
			"metric uncovered by Dark falls back to compiled default");

		const int beforeLight = changedCount;
		theme.Apply(ThemeMode::Light);
		Check(changedCount == beforeLight + 1 && lastMode == ThemeMode::Light,
			"ThemeChanged fired once with the new mode on Apply(Light)");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromArgb(0xAA, 0xBB, 0xCC, 0xDD)),
			"switching back to Light restores Light values");
		Check(fluent::ControlCornerRadius == 5.0f, "switching back restores Light metric");
	}

	// 3. 只有 Dark 的覆盖：Light 回落到编译期初值
	{
		WriteXml(file, kDarkOnly);
		Check(theme.LoadFromFile(file), "dark-only file loads ok");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, defaultPrimary),
			"Light keeps the compile-time default when XML has no Light value");

		theme.Apply(ThemeMode::Dark);
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0xFF, 0xFF, 0xFF)),
			"Apply(Dark) changes TextFillColorPrimary");

		theme.Apply(ThemeMode::Light);
		Check(fluent::SameColor(fluent::TextFillColorPrimary, defaultPrimary),
			"Apply(Light) restores the compile-time default");
	}

	// 3.5 任意主题名 + Default 回退（颜色与尺寸遵循同一顺序）
	{
		WriteXml(file, kNamedDictionaries);
		theme.Apply(ThemeMode::Light);
		Check(theme.LoadFromFile(file), "named dictionaries load ok");
		Check(theme.CurrentThemeKey() == L"Light" &&
			fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0xAA, 0xBB, 0xCC)),
			"Light overrides Default");
		Check(fluent::ControlCornerRadius == 4.0f, "Default metric applies under Light");

		theme.Apply(L"HighContrast");
		Check(theme.CurrentThemeKey() == L"HighContrast", "custom theme name becomes current");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0xFF, 0xFF, 0xFF))
			&& fluent::ControlCornerRadius == 9.0f,
			"custom theme overrides Default color and metric");

		theme.Apply(L"Sepia");
		Check(theme.CurrentThemeKey() == L"Sepia" &&
			fluent::SameColor(fluent::TextFillColorPrimary, Colors::FromRgb(0x44, 0x55, 0x66))
			&& fluent::ControlCornerRadius == 4.0f,
			"unknown named theme falls back to Default");
		theme.Apply(ThemeMode::Light);
	}

	// 4. 非法文件：保持当前值不变
	{
		const Color before = fluent::TextFillColorPrimary;
		WriteXml(file, kBadColor);
		Check(theme.LoadFromFile(file) == false, "invalid color value rejected");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, before),
			"invalid color value keeps current colors");

		WriteXml(file, kBrokenXml);
		Check(theme.LoadFromFile(file) == false, "broken xml rejected");
		Check(fluent::SameColor(fluent::TextFillColorPrimary, before),
			"broken xml keeps current colors");
	}

	// 5. 热重载：mtime 变化 → 重新 Load + 以当前主题 Apply
	{
		WriteXml(file, kHotReloadV1);
		theme.EnableHotReload(file);
		Check(fluent::SameColor(fluent::TextFillColorTertiary, Colors::FromRgb(0x01, 0x01, 0x01)),
			"EnableHotReload applies the file immediately");

		// 节流是 300ms：等过了再改文件，确保 Poll 会去看 mtime
		std::this_thread::sleep_for(std::chrono::milliseconds(350));
		WriteXml(file, kHotReloadV2);
		std::this_thread::sleep_for(std::chrono::milliseconds(350));
		theme.Poll();
		Check(fluent::SameColor(fluent::TextFillColorTertiary, Colors::FromRgb(0x02, 0x02, 0x02)),
			"hot reload applies the changed file");

		// 改成非法内容再 Poll：解析失败保留旧值
		std::this_thread::sleep_for(std::chrono::milliseconds(350));
		WriteXml(file, kBadColor);
		std::this_thread::sleep_for(std::chrono::milliseconds(350));
		theme.Poll();
		Check(fluent::SameColor(fluent::TextFillColorTertiary, Colors::FromRgb(0x02, 0x02, 0x02)),
			"hot reload keeps old values when the new file is invalid");
	}

	// 6. 便捷入口
	{
		theme::SetDark(true);
		Check(theme::IsDark(), "theme::SetDark(true) / IsDark()");
		theme::SetDark(false);
		Check(!theme::IsDark(), "theme::SetDark(false)");
	}

	// 7. 四态样式：用户本地值优先，主题只改默认值层
	{
		Button button;
		const Color themeNormal = button.Background(PseudoClass::None);
		const Color themeHover = button.Background(PseudoClass::PointerOver);
		const Color red = Colors::FromHex(L"#FFFF0000");
		const Color green = Colors::FromHex(L"#FF00FF00");
		const Color blue = Colors::FromHex(L"#FF0000FF");

		// 只设悬停态：其它状态继续跟随主题
		button.Background(PseudoClass::PointerOver, red);
		Check(button.Background(PseudoClass::PointerOver) == red, "style: 单项本地值生效");
		Check(button.Background(PseudoClass::None) == themeNormal, "style: 其它状态仍走主题默认");

		// 模拟主题切换：只改默认值层
		button.SetDefaultValue(Control::BackgroundProperty(PseudoClass::None), std::optional<Color>{ blue });
		Check(button.Background(PseudoClass::None) == blue, "style: 主题默认值更新后 normal 跟随");
		Check(button.Background(PseudoClass::PointerOver) == red, "style: 主题切换不覆盖用户本地值");

		// 单项回退：清除本地值后回到该状态的主题默认值
		button.ClearBackground(PseudoClass::PointerOver);
		Check(button.Background(PseudoClass::PointerOver) == themeHover, "style: 清除本地值回退到主题 hover 色");

		// 主题没有给该状态设值时，解析回落到 normal
		Control bare;
		const Color bareNormal = Colors::FromHex(L"#FF102030");
		bare.Background(PseudoClass::None, bareNormal);
		Check(bare.Background(PseudoClass::Pressed) == bareNormal, "style: 未设置状态回落到 normal");

		// 单项设置互不影响：只改悬停态，normal 仍跟随主题
		button.Background(PseudoClass::PointerOver, green);
		Check(button.Background(PseudoClass::PointerOver) == green, "style: 单项覆盖只影响该状态");
		Check(button.Background(PseudoClass::None) == blue, "style: 其它状态不受影响");

		// Style() 批量入口：只写非空项
		ControlStyle bulk;
		bulk.pressed.Background(green);
		button.Style(bulk);
		Check(button.Background(PseudoClass::Pressed) == green, "style: Style() 写入非空项");
		Check(button.Background(PseudoClass::None) == blue, "style: Style() 保留未提供项");

		// 读取版 Style()：返回各状态自身的有效值
		const ControlStyle snapshot = button.Style();
		Check(snapshot.pressed.background && *snapshot.pressed.background == green,
			"style: Style() 快照读有效值");
	}

	// Fluent 文件与控件标记共用 StaticResource 标签。
	{
		const char *kStaticResourceTag = R"(<?xml version="1.0" encoding="utf-8"?>
<Theme>
  <Resources>
    <Color Key="TextFillColorPrimary">#FF345678</Color>
    <Thickness Key="ButtonPadding">2,4</Thickness>
  </Resources>
  <ThemeDictionaries>
    <Dictionary Theme="Light">
      <StaticResource Key="TextFillColorSecondary" ResourceKey="TextFillColorPrimary"/>
      <StaticResource ResourceKey="ButtonPadding"/>
    </Dictionary>
    <Dictionary Theme="Dark">
      <StaticResource Key="TextFillColorSecondary" ResourceKey="TextFillColorPrimary"/>
      <StaticResource ResourceKey="ButtonPadding"/>
    </Dictionary>
  </ThemeDictionaries>
</Theme>)";
		WriteXml(file, kStaticResourceTag);
		Check(theme.LoadFromFile(file), "xml: Fluent StaticResource 标签加载");
		theme.Apply(ThemeMode::Light);
		Check(fluent::TextFillColorSecondary == Colors::FromHex(L"#FF345678"),
			"xml: Fluent StaticResource 支持 Key 别名");
		theme.Apply(ThemeMode::Dark);
		Check(fluent::TextFillColorSecondary == Colors::FromHex(L"#FF345678")
			&& fluent::ButtonPadding == (Thickness{ 2, 4 }),
			"xml: Fluent Light 与 Dark 共用 Resources 值");
	}

	theme.ThemeChanged(token);
	std::error_code ec;
	std::filesystem::remove_all(dir, ec);

	std::printf("%d/%d checks passed\n", g_total - g_failed, g_total);
	return g_failed == 0 ? 0 : 1;
}
