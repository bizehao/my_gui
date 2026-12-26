//====================================================================
//  Markup 阶段 1 验证：解析 / 实例化 / 属性写入 / 资源引用 / Find / 报错
//  控制台断言程序，不开窗口（inflate 不需要宿主）。
//====================================================================

#include <gui/Markup/Markup.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Control.h>
#include <gui/Controls/Button.h>
#include <gui/Controls/Card.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/TextBox.h>
#include <gui/Theme/Fluent.h>
#include <gui/Theme/ThemeResources.h>
#include <gui/Rendering/D2D.h>

#include <winrt/base.h>

#include <cstdio>
#include <crtdbg.h>
#include <fstream>
#include <string>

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

	bool Contains(const gui::markup::MarkupError &e, const wchar_t *keyword)
	{
		return e.Message().find(keyword) != std::wstring::npos;
	}

	/// 宽字符 → UTF-8（控制台按 UTF-8 输出，避免中文变成 '?'）
	std::string Narrow(const std::wstring &text)
	{
		if (text.empty()) return {};
		const int size = ::WideCharToMultiByte(CP_UTF8, 0, text.data(),
											   static_cast<int>(text.size()),
											   nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<size_t>(size), '\0');
		::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
							  out.data(), size, nullptr, nullptr);
		return out;
	}

	/// 测试 exe 所在目录（.xml 资源被 CMake 拷到这里，与当前工作目录无关）
	std::wstring ExeDir()
	{
		wchar_t buffer[MAX_PATH]{};
		::GetModuleFileNameW(nullptr, buffer, MAX_PATH);
		std::wstring path = buffer;
		const size_t slash = path.find_last_of(L"\\/");
		return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
	}
} // namespace

int main()
{
	// 断言默认只弹窗口/写调试器，控制台里看不到；改为写 stderr
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
	::SetConsoleOutputCP(CP_UTF8);

	using namespace gui;
	namespace mu = gui::markup;
	const auto stage = [](const char *s)
	{ std::fprintf(stderr, "[stage] %s\n", s); std::fflush(stderr); };

	try
	{
	stage("t1 begin");

	// TextBlock::Text 会建 D2D/DWrite 的 TextLayout，控制台里先把设备拉起来
	winrt::init_apartment(winrt::apartment_type::single_threaded);
	gui::D2D::Init();

	// 0. 属性表：Control 上声明的属性在派生元素上照样可写（rttr 继承属性表）
	{
		auto doc = mu::Load(L"<TextBlock Width=\"120\" MaxWidth=\"50%\" Visibility=\"Collapsed\"/>",
							L"inherit");
		auto *block = static_cast<TextBlock *>(doc.root.get());
		Check(block != nullptr, "inherited props: root is TextBlock");
		if (block)
		{
			Check(block->Width().Value() == 120.f, "inherited props: Width");
			Check(block->MaxWidth().IsPercent() && block->MaxWidth().Value() == 50.f,
				  "inherited props: MaxWidth 50%");
			Check(block->Visibility() == gui::Visibility::Collapsed, "inherited props: Visibility enum");
		}
	}

	//============================================================
	// 1. 基本树：DP 属性（布局 / 容器 / 颜色 / 枚举 / DimensionValue）
	//============================================================
	{
		const std::wstring xml =
			L"<Panel Name=\"Root\" FlexDirection=\"Column\" RowGap=\"8\" ColumnGap=\"8\""
			L" Padding=\"10,5\" CornerRadius=\"12\" Background=\"#FFE5E7EB\""
			L" AlignItems=\"Center\" Width=\"auto\" MaxWidth=\"50%\""
			L" JustifyContent=\"SpaceBetween\" Overflow=\"Hidden\">"
			L"</Panel>";
		auto doc = mu::Load(xml, L"test1");
		stage("load done");
		auto *panel = static_cast<Panel *>(doc.root.get());
		Check(panel != nullptr, "root is Panel");
		if (!panel) return 1;

		Check(panel->Name() == L"Root", "Name sets Control::Name");
		Check(panel->FlexDirection() == FlexDirection::Column, "FlexDirection enum");
		Check(panel->RowGap() == 8.f && panel->ColumnGap() == 8.f, "Gap float");
		const auto padding = panel->Padding();
		Check(padding[gui::Edge::Left].Value() == 10.f && padding[gui::Edge::Top].Value() == 5.f
				  && padding[gui::Edge::Right].Value() == 10.f && padding[gui::Edge::Bottom].Value() == 5.f,
			  "Padding \"10,5\"");
		Check(panel->CornerRadius() == 12.f, "CornerRadius");
		Check(panel->Background(gui::PseudoClass::None) == Colors::FromHex(L"#FFE5E7EB"), "Background hex");
		Check(panel->AlignItems() == FlexAlign::Center, "AlignItems enum");
		Check(panel->Width().IsAuto(), "Width auto");
		Check(panel->MaxWidth().IsPercent() && panel->MaxWidth().Value() == 50.f, "MaxWidth 50%");
		Check(panel->JustifyContent() == FlexJustify::SpaceBetween, "JustifyContent enum");
		Check(panel->Overflow() == gui::Overflow::Hidden, "Overflow enum");
		Check(doc.Find(L"Root") == panel, "Find by name");
	}

	//============================================================
	// 2. 嵌套 + Name + rttr property（TextBlock / TextBox / Button）
	//============================================================
	stage("t1 ok, t2 begin");
	{
		const std::wstring xml =
			L"<Panel FlexDirection=\"Column\" RowGap=\"6\" ColumnGap=\"6\">"
			L"  <TextBlock Name=\"Title\" FontSize=\"14\" FontWeight=\"SemiBold\""
			L"    Foreground=\"{ThemeResource TextFillColorPrimary}\">音乐库</TextBlock>"
			L"  <TextBox Name=\"SearchBox\" FontSize=\"13\" Placeholder=\"搜索歌曲或文件夹  Ctrl+F\""
			L"    CaretColor=\"#C0ACFF\" PlaceholderColor=\"{ThemeResource TextFillColorSecondary}\"/>"
			L"  <Button Name=\"Ok\">确定</Button>"
			L"</Panel>";
		auto doc = mu::Load(xml, L"test2");
		auto *panel = static_cast<Panel *>(doc.root.get());
		Check(panel && panel->Children().size() == 3, "panel has 3 children");

		auto &title = doc.Find<TextBlock>(L"Title");
		Check(title.Text() == L"音乐库", "TextBlock text content");
		Check(title.FontSize() == 14.f, "TextBlock FontSize");
		Check(title.FontWeight() == FontWeight::SemiBold, "TextBlock FontWeight enum");
		Check(title.Foreground() == fluent::TextFillColorPrimary, "ThemeResource foreground");

		auto &search = doc.Find<TextBox>(L"SearchBox");
		Check(search.Placeholder() == L"搜索歌曲或文件夹  Ctrl+F", "TextBox Placeholder");
		Check(search.FontSize() == 13.f, "TextBox FontSize");
		Check(search.CaretColor() == Colors::FromHex(L"#C0ACFF"), "TextBox CaretColor");
		Check(search.PlaceholderColor() == fluent::TextFillColorSecondary, "TextBox PlaceholderColor resource");
		Check(search.Text().empty(), "TextBox default text");

		auto &ok = doc.Find<Button>(L"Ok");
		Check(ok.Text() == L"确定", "Button text content (DP path)");
	}

	//============================================================
	// 3. Margin / Thickness / Card 单内容 / bool / Visibility
	//============================================================
	stage("t2 ok, t3 begin");
	{
		const std::wstring xml =
			L"<Panel Margin=\"10,5\" IsHitTestVisible=\"false\" Visibility=\"Visible\">"
			L"  <Card Name=\"C\" CornerRadius=\"12\">"
			L"    <TextBlock Name=\"Inner\">内容</TextBlock>"
			L"  </Card>"
			L"</Panel>";
		auto doc = mu::Load(xml, L"test3");
		auto *panel = static_cast<Panel *>(doc.root.get());
		const auto margin = panel->Margin();
		Check(margin[gui::Edge::Left].Value() == 10.f && margin[gui::Edge::Top].Value() == 5.f
				  && margin[gui::Edge::Right].Value() == 10.f && margin[gui::Edge::Bottom].Value() == 5.f,
			  "Margin \"10,5\"");
		Check(panel->IsHitTestVisible() == false, "bool false");
		Check(panel->Visibility() == gui::Visibility::Visible, "Visibility enum");

		auto &card = doc.Find<Card>(L"C");
		auto &inner = doc.Find<TextBlock>(L"Inner");
		Check(card.Content() == &inner, "Card single content");
		Check(inner.Text() == L"内容", "Card inner text");
	}

	//============================================================
	// 4. StaticResource / 局部资源覆盖
	//============================================================
	stage("t3 ok, t4 begin");
	{
		const std::wstring xml =
			L"<Panel Background=\"{StaticResource Brand}\"></Panel>";
		mu::ResourceMap extra;
		extra[L"Brand"] = mu::ResourceValue{ std::in_place_type<Color>, Colors::FromRgb(0x33, 0x44, 0x55) };
		auto doc = mu::Load(xml, L"test4", extra);
		auto *panel = static_cast<Panel *>(doc.root.get());
		Check(panel->Background(gui::PseudoClass::None) == Colors::FromRgb(0x33, 0x44, 0x55), "StaticResource lookup");
	}

	//============================================================
	// 5. 报错路径：未知元素 / 未知属性 / 非法枚举 / 资源不存在 / 多内容
	//============================================================
	stage("t4 ok, t5 begin");
	{
		auto expect = [](const char *what, std::wstring xml, const wchar_t *keyword)
		{
			try
			{
				(void)mu::Load(xml, L"err");
				Check(false, what);
			}
			catch (const mu::MarkupError &e)
			{
				Check(Contains(e, keyword) && Contains(e, L"err:1"), what);
			}
		};
		expect("unknown element", L"<Foo/>", L"未知元素");
		expect("unknown attribute", L"<Panel Foo=\"1\"/>", L"不支持属性");
		expect("bad enum value", L"<Panel AlignItems=\"Foo\"/>", L"不能转换");
		expect("missing resource", L"<Panel Background=\"{ThemeResource Nope}\"/>", L"不存在");
		expect("card multi content",
			   L"<Card><TextBlock>a</TextBlock><TextBlock>b</TextBlock></Card>", L"一个内容子元素");
		{
			// 行号：错误发生在第 3 行
			try
			{
				(void)mu::Load(
					L"<Panel>\n"
					L"  <TextBlock>a</TextBlock>\n"
					L"  <Foo/>\n"
					L"</Panel>", L"line");
				Check(false, "line number reported");
			}
			catch (const mu::MarkupError &e)
			{
				Check(Contains(e, L"line:3"), "line number reported");
			}
		}

		// Find 类型不符
		try
		{
			auto doc = mu::Load(L"<Panel Name=\"P\"/>", L"t");
			(void)doc.Find<Button>(L"P");
			Check(false, "Find type mismatch throws");
		}
		catch (const mu::MarkupError &)
		{
			Check(true, "Find type mismatch throws");
		}

		// Find 不存在
		try
		{
			auto doc = mu::Load(L"<Panel/>", L"t");
			(void)doc.Find<Button>(L"Nope");
			Check(false, "Find missing throws");
		}
		catch (const mu::MarkupError &)
		{
			Check(true, "Find missing throws");
		}
	}

	//============================================================
	// 6. 真实界面文件：LoadFile（磁盘加载 / 编码识别 / 路径报错）
	//============================================================
	stage("t5 ok, t6 begin");
	{
		const std::wstring path = ExeDir() + L"\\MarkupSample.xml";
		auto doc = mu::LoadFile(path);

		auto *panel = static_cast<Panel *>(doc.root.get());
		Check(panel != nullptr, "xaml: root is Panel");
		if (!panel) return 1;
		Check(panel->Name() == L"Root", "xaml: Name");
		Check(panel->FlexDirection() == FlexDirection::Column, "xaml: FlexDirection");
		Check(panel->RowGap() == 12.f && panel->ColumnGap() == 12.f, "xaml: gaps");
		Check(panel->CornerRadius() == 12.f, "xaml: CornerRadius");
		Check(panel->Background(gui::PseudoClass::None) == fluent::ControlFillColorDefault,
			  "xaml: ThemeResource background");

		auto &title = doc.Find<TextBlock>(L"Title");
		Check(title.Text() == L"音乐库", "xaml: TextBlock text");
		Check(title.FontSize() == 20.f, "xaml: FontSize");
		Check(title.FontWeight() == FontWeight::SemiBold, "xaml: FontWeight enum");
		Check(title.Foreground() == fluent::TextFillColorPrimary, "xaml: Foreground resource");

		auto &search = doc.Find<TextBox>(L"SearchBox");
		Check(search.Placeholder() == L"搜索歌曲或文件夹  Ctrl+F", "xaml: Placeholder");
		Check(search.FontSize() == 13.f, "xaml: TextBox FontSize");
		Check(search.CaretColor() == Colors::FromHex(L"#C0ACFF"), "xaml: CaretColor hex");

		auto &card = doc.Find<Card>(L"ResultCard");
		auto &list = doc.Find<Panel>(L"ResultList");
		Check(card.Content() == &list, "xaml: Card single content");
		Check(list.ChildCount() == 2, "xaml: nested Panel children");

		auto &button = doc.Find<Button>(L"Reload");
		Check(button.Text() == L"重新扫描", "xaml: Button text");

		// 文件不存在：报错带 "无法打开文件" 和路径
		try
		{
			(void)mu::LoadFile(path + L".missing");
			Check(false, "xaml: missing file throws");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"无法打开文件"), "xaml: missing file throws");
		}
	}

	//============================================================
	// 文件内 <Resources>：声明业务资源名，布局里用 StaticResource 引用
	//============================================================
	{
		const std::wstring xml = LR"(
<Page>
  <Resources>
    <Color Key="HintColor">#FF336699</Color>
    <Double Key="HintSize">18</Double>
  </Resources>
  <TextBlock Name="Hint" FontSize="{StaticResource HintSize}"
             Foreground="{StaticResource HintColor}">提示</TextBlock>
</Page>
)";
		auto doc = mu::Load(xml, L"inline-resources");
		auto &hint = doc.Find<TextBlock>(L"Hint");
		Check(hint.Foreground() == Colors::FromHex(L"#FF336699"), "resources: Color 资源");
		Check(hint.FontSize() == 18.f, "resources: Double 资源");

		// 缺 Key：报错
		try
		{
			(void)mu::Load(LR"(
<Page>
  <Resources><Color>#FF000000</Color></Resources>
  <TextBlock Name="X">x</TextBlock>
</Page>
)", L"inline-bad-key");
			Check(false, "resources: 缺少 Key 报错");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"缺少 Key"), "resources: 缺少 Key 报错");
		}

		// <Page> 里两个布局根：报错
		try
		{
			(void)mu::Load(LR"(
<Page>
  <TextBlock Name="A">a</TextBlock>
  <TextBlock Name="B">b</TextBlock>
</Page>
)", L"inline-multi-layout");
			Check(false, "resources: 多个布局根报错");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"只能有一个布局根元素"), "resources: 多个布局根报错");
		}

		// 多个根元素：不是合法 XML 文档结构，明确报错并提示用 <Page>
		try
		{
			(void)mu::Load(LR"(
<Resources><Color Key="C">#FF000000</Color></Resources>
<TextBlock Name="X">x</TextBlock>
)", L"inline-multi-root");
			Check(false, "resources: 多根文档报错");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"只能有一个根元素"), "resources: 多根文档报错");
		}
	}

	//============================================================
	// 主题字典资源：按当前主题解析，切换主题自动刷新已加载界面
	//============================================================
	{
		const std::wstring path = ExeDir() + L"\\ThemeSample.xml";
		const auto writeFile = [&path](const std::wstring &xml)
		{
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			const std::string bytes = Narrow(xml);
			out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		};

		writeFile(LR"(<Page>
  <Resources><Color Key="CardBg">#FF101010</Color></Resources>
  <ThemeDictionaries>
    <Dictionary Theme="Light"><Color Key="CardBg">#FFFFFFFF</Color></Dictionary>
    <Dictionary Theme="Dark"><Color Key="CardBg">#FF202020</Color></Dictionary>
  </ThemeDictionaries>
  <TextBlock Name="T" Foreground="{ThemeResource CardBg}">主题</TextBlock>
</Page>)");

		auto &theme = ThemeResources::Instance();
		theme.Apply(ThemeMode::Light);
		auto doc = mu::LoadFile(path);
		auto *block = dynamic_cast<TextBlock *>(doc.Find(L"T"));
		Check(block && block->Foreground() == Colors::FromHex(L"#FFFFFFFF"),
			"theme resources: Light value");

		theme.Apply(ThemeMode::Dark);
		Check(block && block->Foreground() == Colors::FromHex(L"#FF202020"),
			"theme resources: Dark value after switch");
		Check(doc.Find(L"T") == block, "theme resources: control identity kept");

		theme.Apply(ThemeMode::Light);
		Check(block && block->Foreground() == Colors::FromHex(L"#FFFFFFFF"),
			"theme resources: Light value restored");

		// 主题字典里的资源只能用 {ThemeResource} 引用
		try
		{
			(void)mu::Load(LR"(<Page>
  <ThemeDictionaries>
    <Dictionary Theme="Light"><Color Key="OnlyThemed">#FF000000</Color></Dictionary>
  </ThemeDictionaries>
  <TextBlock Foreground="{StaticResource OnlyThemed}">x</TextBlock>
</Page>)", L"inline-static-of-themed");
			Check(false, "resources: StaticResource 不能引用主题字典");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"StaticResource"), "resources: StaticResource 不能引用主题字典");
		}

		// <Resources> 里的自定义资源不能用 {ThemeResource} 引用
		try
		{
			(void)mu::Load(LR"(<Page>
  <Resources><Color Key="OnlyStatic">#FF000000</Color></Resources>
  <TextBlock Foreground="{ThemeResource OnlyStatic}">x</TextBlock>
</Page>)", L"inline-themed-of-static");
			Check(false, "resources: ThemeResource 不能引用 Resources 自定义资源");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"ThemeResource"), "resources: ThemeResource 不能引用 Resources 自定义资源");
		}
	}

	//============================================================
	// 控件级资源：内存 Load、父链查找、Default 回退与任意命名主题
	//============================================================
	{
		auto &theme = ThemeResources::Instance();
		theme.Apply(ThemeMode::Light);
		auto doc = mu::Load(LR"(<Panel Name="Root" Background="{StaticResource RootBg}">
  <Resources>
    <Color Key="RootBg">#FF010203</Color>
    <Color Key="Shared">#FF0A0B0C</Color>
  </Resources>
  <ThemeDictionaries>
    <Dictionary Theme="Default">
      <Color Key="Shared">#FF101010</Color>
      <Double Key="ThemeSize">10</Double>
    </Dictionary>
    <Dictionary Theme="Light"><Color Key="Shared">#FFFFFFFF</Color></Dictionary>
    <Dictionary Theme="Dark"><Color Key="Shared">#FF202020</Color></Dictionary>
    <Dictionary Theme="HighContrast"><Color Key="Shared">#FF000000</Color></Dictionary>
  </ThemeDictionaries>
  <TextBlock Name="ParentScope" Foreground="{ThemeResource Shared}"
             FontSize="{ThemeResource ThemeSize}">父级资源</TextBlock>
  <TextBlock Name="StaticScope" Foreground="{StaticResource Shared}">静态资源</TextBlock>
  <TextBlock Name="OwnStatic" Foreground="{StaticResource Own}">
    <Resources><Color Key="Own">#FFABCDEF</Color></Resources>
  </TextBlock>
  <Panel Name="LocalScope">
    <ThemeDictionaries>
      <Dictionary Theme="Default"><Color Key="Shared">#FF404040</Color></Dictionary>
      <Dictionary Theme="Dark"><Color Key="Shared">#FF606060</Color></Dictionary>
    </ThemeDictionaries>
    <TextBlock Name="Local" Foreground="{ThemeResource Shared}">局部资源</TextBlock>
  </Panel>
</Panel>)", L"control-resources");

		auto &root = doc.Find<Panel>(L"Root");
		auto &parentScope = doc.Find<TextBlock>(L"ParentScope");
		auto &staticScope = doc.Find<TextBlock>(L"StaticScope");
		auto &ownStatic = doc.Find<TextBlock>(L"OwnStatic");
		auto &local = doc.Find<TextBlock>(L"Local");
		Check(root.Background(PseudoClass::None) == Colors::FromHex(L"#FF010203"),
			"control resources: 控件引用自己的 Resources");
		Check(root.Children().size() == 4, "control resources: 资源节点不算布局子项");
		Check(parentScope.Parent() == &root && local.Parent() && local.Parent()->Parent() == &root,
			"control resources: 未挂载树已建立 Parent 链");
		Check(parentScope.Foreground() == Colors::FromHex(L"#FFFFFFFF")
			&& parentScope.FontSize() == 10.f,
			"control resources: 子控件继承父级主题资源");
		Check(local.Foreground() == Colors::FromHex(L"#FF404040"),
			"control resources: 当前主题缺失时本级 Default 优先于父级字典");
		Check(staticScope.Foreground() == Colors::FromHex(L"#FF0A0B0C")
			&& ownStatic.Foreground() == Colors::FromHex(L"#FFABCDEF"),
			"control resources: 父级与自身 StaticResource");

		theme.Apply(ThemeMode::Dark);
		Check(parentScope.Foreground() == Colors::FromHex(L"#FF202020")
			&& local.Foreground() == Colors::FromHex(L"#FF606060"),
			"control resources: Dark 按各自作用域刷新");
		Check(staticScope.Foreground() == Colors::FromHex(L"#FF0A0B0C"),
			"control resources: StaticResource 不随主题刷新");

		theme.Apply(L"HighContrast");
		Check(theme.CurrentThemeKey() == L"HighContrast"
			&& parentScope.Foreground() == Colors::FromHex(L"#FF000000"),
			"control resources: 第三套命名主题");
		Check(local.Foreground() == Colors::FromHex(L"#FF404040"),
			"control resources: 第三套主题仍走局部 Default");

		theme.Apply(L"Sepia");
		Check(parentScope.Foreground() == Colors::FromHex(L"#FF101010")
			&& local.Foreground() == Colors::FromHex(L"#FF404040"),
			"control resources: 未声明主题回退 Default");
		theme.Apply(ThemeMode::Light);
		Check(parentScope.Foreground() == Colors::FromHex(L"#FFFFFFFF"),
			"control resources: 内存 Load 切回 Light");

		try
		{
			(void)mu::Load(LR"(<Panel><ThemeDictionaries>
  <Dictionary Theme=""><Color Key="X">#FF000000</Color></Dictionary>
</ThemeDictionaries></Panel>)", L"empty-theme-name");
			Check(false, "control resources: 空主题名报错");
		}
		catch (const mu::MarkupError &e)
		{
			Check(Contains(e, L"非空主题名"), "control resources: 空主题名报错");
		}
	}

	//============================================================
	// 7. 热重载：重新解析文件，属性就地刷新（控件身份不变）
	//============================================================
	stage("t6 ok, t7 begin");
	{
		const std::wstring path = ExeDir() + L"\\ReloadSample.xml";
		const auto writeFile = [&path](const std::wstring &xml)
		{
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			const std::string bytes = Narrow(xml);
			out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
		};

		writeFile(L"<Panel Name=\"Hot\" RowGap=\"4\">"
				  L"<TextBlock Name=\"T\" FontSize=\"12\">第一版</TextBlock>"
				  L"<Button Name=\"B\">确定</Button>"
				  L"</Panel>");
		auto doc = mu::LoadFile(path); // LoadFile 自动登记来源，之后可直接 ReloadAll
		auto *panel = static_cast<Panel *>(doc.root.get());
		Control *title = doc.Find(L"T");
		Check(panel && panel->RowGap() == 4.f, "reload: initial RowGap");
		Check(panel && panel->Children().size() == 2, "reload: initial children");

		// 改文件：改值 + 改文本 + 新加属性 + 去掉 FontSize（属性删除要恢复默认）+ 新增一个元素
		writeFile(L"<Panel Name=\"Hot\" RowGap=\"9\" CornerRadius=\"6\">"
				  L"<TextBlock Name=\"T\">第二版</TextBlock>"
				  L"<Button Name=\"B\">确定</Button>"
				  L"<TextBlock Name=\"Extra\">新增</TextBlock>"
				  L"</Panel>");
		const auto report = mu::ReloadAll();
		Check(report.error.empty(), "reload: no error");
		Check(report.documents == 1, "reload: one document reloaded");
		Check(report.skipped == 1, "reload: new element skipped");
		Check(doc.Find(L"T") == title, "reload: control identity kept");
		if (auto *block = dynamic_cast<TextBlock *>(title))
		{
			Check(block->Text() == L"第二版", "reload: text refreshed");
			Check(block->FontSize() == 14.f, "reload: removed attribute back to default");
		}
		Check(panel && panel->RowGap() == 9.f, "reload: RowGap refreshed");
		Check(panel && panel->CornerRadius() == 6.f, "reload: new attribute applied");
		Check(panel && panel->Children().size() == 2, "reload: no element appended");

		// 写坏文件：报错，但现有界面保持原样
		writeFile(L"<Panel><Foo/></Panel>");
		const auto failed = mu::ReloadAll();
		Check(!failed.error.empty(), "reload: unknown element reported");
		Check(panel && panel->RowGap() == 9.f && panel->Children().size() == 2,
			  "reload: live tree untouched on error");
		Check(!mu::Reload(nullptr).error.empty(), "reload: unregistered root reported");

		::DeleteFileW(path.c_str());
	}

	stage("t7 ok, done");
	std::printf("TestMarkup: %d/%d passed\n", g_total - g_failed, g_total);
	std::fflush(stdout);
	return g_failed == 0 ? 0 : 1;
	}
	catch (const mu::MarkupError &e)
	{
		std::fprintf(stderr, "[MarkupError] %s\n", Narrow(e.Message()).c_str());
		std::fflush(stderr);
		return 2;
	}
	catch (const std::exception &e)
	{
		std::fprintf(stderr, "[exception] %s\n", e.what());
		std::fflush(stderr);
		return 2;
	}
}
