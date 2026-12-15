// Yoga Playground：仿 https://www.yogalayout.dev/playground 的交互式布局练习场。
//
//   * 左侧属性面板：flexDirection / justifyContent / alignItems / alignSelf /
//     wrap / alignContent，以及宽度、高度、flexBasis、flexShrink、flexGrow、
//     aspectRatio、min/max 宽高、padding、margin、gap 滑块；
//   * 中间预览区用真实的 Yoga 布局渲染嵌套方块，点击方块即可选中节点；
//   * 右侧代码面板：UI 改动实时生成 <Layout>/<Node> JSX，也可粘贴 JSX 后
//     点击"从代码渲染"反向构建布局；
//   * 选中节点可继续添加子节点或删除整棵子树，属性修改会立即触发布局；
//   * 底部状态栏实时显示选中节点的计算后位置与尺寸。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <gui/Util/Colors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
	using namespace gui::ui;

	using gui::FlexAlign;
	using gui::FlexDirection;
	using gui::FlexJustify;
	using gui::FlexWrap;

	constexpr double kAutoSize = std::numeric_limits<double>::quiet_NaN();
	constexpr UINT_PTR kStatusTimerId = 1;

	//====================================================================
	// JSX 子集解析：<Layout config={{...}}> 下嵌套 <Node style={{...}}>
	// 只解析布局相关的 style 键，未知键（position/top/zIndex 等）忽略
	//====================================================================
	struct StyleDecl
	{
		std::wstring key;
		std::wstring value;
	};

	struct ParsedNode
	{
		std::vector<StyleDecl> style;
		std::vector<ParsedNode> children;
	};

	inline bool IsJsxSpace(wchar_t c) noexcept
	{
		return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
	}

	class JsxParser
	{
	public:
		explicit JsxParser(const std::wstring& text) : m_text(text) {}

		/// 解析整段代码，取出 <Layout> 的第一个子 <Node> 作为根节点
		bool ParseLayout(ParsedNode& outRoot)
		{
			ParsedNode layout;
			if (!ParseElement(layout) || layout.children.empty())
			{
				return false;
			}
			outRoot = std::move(layout.children.front());
			return true;
		}

	private:
		bool ParseElement(ParsedNode& node)
		{
			SkipIgnorable();
			if (!Consume(L'<') || Peek() == L'/')
			{
				return false;
			}
			ReadUntil({ L' ', L'\t', L'\r', L'\n', L'>', L'/' });

			// 属性：只关心 style={{...}}，其余属性（如 config）整体跳过
			while (true)
			{
				SkipIgnorable();
				if (m_pos >= m_text.size())
				{
					return false;
				}

				const wchar_t c = Peek();
				if (c == L'/')
				{
					++m_pos;
					return Consume(L'>');
				}
				if (c == L'>')
				{
					++m_pos;
					break;
				}

				const std::wstring name = ReadUntil({ L'=', L' ', L'\t', L'\r', L'\n', L'/', L'>' });
				if (name.empty())
				{
					++m_pos;
					continue;
				}

				SkipSpaces();
				if (Peek() != L'=')
				{
					continue;
				}
				++m_pos;
				SkipSpaces();

				if (Peek() == L'{')
				{
					if (name == L"style")
					{
						if (!ParseStyleBlock(node.style))
						{
							return false;
						}
					}
					else if (!SkipBraced())
					{
						return false;
					}
				}
				else if ((Peek() == L'\'' || Peek() == L'"') && !SkipQuoted())
				{
					return false;
				}
			}

			// 子节点，直到匹配的闭合标签
			while (true)
			{
				SkipIgnorable();
				if (m_pos >= m_text.size())
				{
					return false;
				}
				if (Peek() == L'<' && m_pos + 1 < m_text.size() && m_text[m_pos + 1] == L'/')
				{
					m_pos += 2;
					ReadUntil({ L'>' });
					return Consume(L'>');
				}

				ParsedNode child;
				if (!ParseElement(child))
				{
					return false;
				}
				node.children.push_back(std::move(child));
			}
		}

		bool ParseStyleBlock(std::vector<StyleDecl>& style)
		{
			if (!Consume(L'{') || !Consume(L'{'))
			{
				return false;
			}

			while (true)
			{
				SkipSpaces();
				if (m_pos >= m_text.size())
				{
					return false;
				}
				if (Peek() == L'}')
				{
					++m_pos;
					return Consume(L'}');
				}

				std::wstring key = ReadUntil({ L':' });
				if (key.empty() || !Consume(L':'))
				{
					return false;
				}
				key = LowerTrim(std::move(key));

				SkipSpaces();
				std::wstring value;
				if (Peek() == L'\'' || Peek() == L'"')
				{
					const wchar_t quote = m_text[m_pos++];
					const std::size_t end = m_text.find(quote, m_pos);
					if (end == std::wstring::npos)
					{
						return false;
					}
					value = m_text.substr(m_pos, end - m_pos);
					m_pos = end + 1;
				}
				else
				{
					value = Trim(ReadUntil({ L',', L'}' }));
				}

				if (!key.empty() && !value.empty())
				{
					style.push_back({ std::move(key), std::move(value) });
				}

				SkipSpaces();
				if (Peek() == L',')
				{
					++m_pos;
					continue;
				}
				if (Peek() == L'}')
				{
					++m_pos;
					return Consume(L'}');
				}
				return false;
			}
		}

		void SkipIgnorable()
		{
			while (m_pos < m_text.size())
			{
				if (IsJsxSpace(m_text[m_pos]))
				{
					++m_pos;
					continue;
				}
				// JSX 注释 {/* ... */}
				if (m_text[m_pos] == L'{' && m_pos + 1 < m_text.size() && m_text[m_pos + 1] == L'/')
				{
					const std::size_t end = m_text.find(L"*/}", m_pos);
					m_pos = (end == std::wstring::npos) ? m_text.size() : end + 3;
					continue;
				}
				break;
			}
		}

		void SkipSpaces()
		{
			while (m_pos < m_text.size() && IsJsxSpace(m_text[m_pos]))
			{
				++m_pos;
			}
		}

		bool SkipBraced()
		{
			if (!Consume(L'{'))
			{
				return false;
			}
			int depth = 1;
			while (m_pos < m_text.size())
			{
				const wchar_t c = m_text[m_pos++];
				if (c == L'{')
				{
					++depth;
				}
				else if (c == L'}' && --depth == 0)
				{
					return true;
				}
			}
			return false;
		}

		bool SkipQuoted()
		{
			const wchar_t quote = m_text[m_pos++];
			const std::size_t end = m_text.find(quote, m_pos);
			if (end == std::wstring::npos)
			{
				return false;
			}
			m_pos = end + 1;
			return true;
		}

		std::wstring ReadUntil(std::initializer_list<wchar_t> stops)
		{
			const std::size_t start = m_pos;
			while (m_pos < m_text.size())
			{
				const wchar_t c = m_text[m_pos];
				bool stop = false;
				for (const wchar_t s : stops)
				{
					if (c == s)
					{
						stop = true;
						break;
					}
				}
				if (stop)
				{
					break;
				}
				++m_pos;
			}
			return m_text.substr(start, m_pos - start);
		}

		bool Consume(wchar_t c)
		{
			if (m_pos < m_text.size() && m_text[m_pos] == c)
			{
				++m_pos;
				return true;
			}
			return false;
		}

		wchar_t Peek() const noexcept
		{
			return m_pos < m_text.size() ? m_text[m_pos] : L'\0';
		}

		static std::wstring Trim(std::wstring value)
		{
			while (!value.empty() && IsJsxSpace(value.front()))
			{
				value.erase(value.begin());
			}
			while (!value.empty() && IsJsxSpace(value.back()))
			{
				value.pop_back();
			}
			return value;
		}

		static std::wstring LowerTrim(std::wstring value)
		{
			value = Trim(std::move(value));
			for (wchar_t& c : value)
			{
				c = static_cast<wchar_t>(std::towlower(c));
			}
			return value;
		}

		const std::wstring& m_text;
		std::size_t m_pos = 0;
	};

	inline bool ParseNumberValue(const std::wstring& text, double& out)
	{
		wchar_t* end = nullptr;
		const double value = std::wcstod(text.c_str(), &end);
		if (end == text.c_str())
		{
			return false;
		}
		while (*end != L'\0' && IsJsxSpace(*end))
		{
			++end;
		}
		if (*end != L'\0')
		{
			return false;
		}
		out = value;
		return true;
	}

	inline bool ParsePercentValue(const std::wstring& text, double& out)
	{
		if (text.empty() || text.back() != L'%')
		{
			return false;
		}
		return ParseNumberValue(text.substr(0, text.size() - 1), out);
	}

	/// '#rgb' / '#rrggbb' / '#rrggbbaa' → 供 Colors::FromHex 用的 #AARRGGBB 与规范化的 #rrggbb
	inline bool ParseHexColor(const std::wstring& text, std::wstring& argb, std::wstring& rgb)
	{
		if (text.empty() || text.front() != L'#')
		{
			return false;
		}

		std::wstring hex = text.substr(1);
		for (wchar_t& c : hex)
		{
			c = static_cast<wchar_t>(std::towupper(c));
			if (!std::iswxdigit(c))
			{
				return false;
			}
		}

		if (hex.size() == 3)
		{
			hex = { hex[0], hex[0], hex[1], hex[1], hex[2], hex[2] };
		}
		if (hex.size() == 6)
		{
			argb = L"#FF" + hex;
		}
		else if (hex.size() == 8)
		{
			argb = L"#" + hex.substr(6, 2) + hex.substr(0, 6);
			hex = hex.substr(0, 6);
		}
		else
		{
			return false;
		}

		rgb = L"#" + hex;
		for (wchar_t& c : rgb)
		{
			c = static_cast<wchar_t>(std::towlower(c));
		}
		return true;
	}

	//====================================================================
	// 节点模型：每个节点对应一个可继续容纳子元素的 Panel
	//====================================================================
	class Playground
	{
	public:
		void Build(gui::Window& wnd)
		{
			m_wnd = &wnd;
			BuildChrome();
			BuildSidebar();
			BuildPreview();
			BuildDemoTree();

			Select(m_root);
			Refresh();

			wnd.MouseDown([this](POINT pt, bool right)
			{
				if (!right)
				{
					SelectAt(pt);
				}
			});

			wnd.Timer([this](UINT id)
			{
				if (id == kStatusTimerId)
				{
					UpdateStatus();
				}
			});
			::SetTimer(wnd.Handle(), kStatusTimerId, 120, nullptr);
		}

	private:
		struct Node
		{
			PanelNode ui;
			gui::Panel* panel = nullptr;
			Node* parent = nullptr;
			std::vector<Node*> children;
			std::wstring name;
			std::wstring background; // 规范化 '#rrggbb'，用于代码生成
			std::wstring borderColor; // 规范化 '#rrggbb'，空表示未设置
			int depth = 0;
		};

		//================================================================
		// 界面骨架
		//================================================================
		void BuildChrome()
		{
			auto root = Panel_().Grow(1).Basis(0);
			root->FlexDirection(FlexDirection::Row);
			root.Background("#FFF1F5F9");
			m_wnd->RootPanel()->AddChild(root);

			auto sidebar = Panel_();
			sidebar->FlexDirection(FlexDirection::Column);
			sidebar->Width(gui::DimensionValue::Point(340));
			sidebar->FlexShrink(0);
			sidebar.Background("#FFFFFFFF");
			root->AddChild(sidebar);

			// 属性区可滚动，底部状态栏固定
			auto scroller = std::make_shared<gui::ScrollView>();
			scroller->FlexGrow(1);
			scroller->FlexShrink(1);
			/*auto ss = scroller->Style();
			ss.normal.Background(gui::Colors::FromHex(L"#96F124FF"));
			scroller->Style(ss);*/
		
			sidebar->AddChild(scroller);

			auto content = Panel_();
			content->FlexDirection(FlexDirection::Column);
			content->Padding(gui::LengthThickness::All(gui::LengthValue::Point(16)));
			content->RowGap(10);
			content->ColumnGap(10);
			m_content = content.self.get();
			scroller->Content(content);

			auto statusBar = Panel_();
			statusBar->Padding(gui::LengthThickness::All(gui::LengthValue::Point(12)));
			statusBar.Background("#FFF8FAFC");
			sidebar->AddChild(statusBar);

			auto status = Text_(L"").FontSize(11).Foreground("#FF475569");
			m_status = status.self.get();
			statusBar->AddChild(status);

			auto preview = Panel_();
			preview->FlexDirection(FlexDirection::Column);
			preview->FlexGrow(1);
			preview->FlexShrink(1);
			preview.Background("#FFE7ECF5");
			preview->ClipToBounds(true);
			root->AddChild(preview);

			// 中间预览可纵横双向滚动：内容超出视口时出现对应滚动条
			auto previewScroll = std::make_shared<gui::ScrollView>();
			m_previewScroll = previewScroll;
			previewScroll->FlexGrow(1);
			previewScroll->FlexShrink(1);
			previewScroll->HorizontalScrollMode(gui::ScrollMode::Enabled);
			previewScroll->VerticalScrollMode(gui::ScrollMode::Enabled);
			previewScroll->HorizontalScrollBarVisibility(gui::ScrollBarVisibility::Visible);
			previewScroll->VerticalScrollBarVisibility(gui::ScrollBarVisibility::Visible);
			preview->AddChild(previewScroll);

			auto previewContent = Panel_();
			previewContent->FlexDirection(FlexDirection::Column);
			previewContent->Padding(gui::LengthThickness::All(gui::LengthValue::Point(24)));
			// 至少铺满视口，内容更宽 / 更长时自然撑开并触发滚动
			previewContent->MinWidth(gui::DimensionValue::Percent(100));
			previewContent->MinHeight(gui::DimensionValue::Percent(100));
			m_preview = previewContent.self;
			previewScroll->Content(previewContent);

			BuildCodePanel(*root.self);
		}

		//================================================================
		// 右侧代码面板：实时生成 / 反向渲染
		//================================================================
		void BuildCodePanel(gui::Panel& root)
		{
			auto panel = Panel_();
			panel->FlexDirection(FlexDirection::Column);
			panel->Width(gui::DimensionValue::Point(440));
			panel->FlexShrink(0);
			panel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(12)));
			panel->RowGap(8);
			panel.Background("#FFFFFFFF");
			root.AddChild(panel);

			panel->AddChild(Text_(L"Layout 代码（JSX）").FontSize(15).Foreground("#FF0F172A"));
			panel->AddChild(Text_(L"界面改动会实时生成代码；修改代码后点击下方按钮渲染")
				.FontSize(11)
				.Foreground("#FF64748B"));

			auto applyBtn = Button_(L"从代码渲染").Height(30).Corner(6).FontSize(12);
			applyBtn.OnClick([this] { ApplyCode(); });
			panel->AddChild(applyBtn);

			auto code = TextBox_();
			code->FlexGrow(1);
			code->FlexShrink(1);
			code->FontFamily(L"Consolas");
			code->FontSize(11);
			code->Padding(gui::LengthThickness::All(gui::LengthValue::Point(8.0f)));
			panel->AddChild(code);
			m_codeBox = code.self.get();

			auto hint = Text_(L"").FontSize(11).Foreground("#FF16A34A");
			m_codeHint = hint.self.get();
			panel->AddChild(hint);
		}

		//================================================================
		// 左侧属性面板
		//================================================================
		void BuildSidebar()
		{
			AddText(L"Yoga Playground", 22, L"#FF0F172A");
			AddText(L"点击右侧方块选中节点，修改属性即时生效", 12, L"#FF64748B");

			auto selection = Text_(L"").FontSize(13).Foreground("#FF2563EB");
			m_selectionText = selection.self.get();
			m_content->AddChild(selection);

			// ---- 操作按钮 ----
			auto actions = Panel_();
			actions->FlexDirection(FlexDirection::Row);
			actions->RowGap(8);
			actions->ColumnGap(8);
			m_content->AddChild(actions);

			auto addBtn = Button_(L"+ 子节点").Height(30).Corner(6).FontSize(12);
			addBtn.OnClick([this] { AddChildToSelected(); });
			actions->AddChild(addBtn);

			auto delBtn = Button_(L"删除节点").Height(30).Corner(6).FontSize(12);
			delBtn.OnClick([this] { DeleteSelected(); });
			actions->AddChild(delBtn);

			auto resetBtn = Button_(L"重置").Height(30).Corner(6).FontSize(12);
			resetBtn.OnClick([this] { ResetTree(); });
			actions->AddChild(resetBtn);

			auto printBtn = Button_(L"打印尺寸").Height(30).Corner(6).FontSize(12);
			printBtn.OnClick([this] { PrintLayoutSizes(); });
			actions->AddChild(printBtn);

			// ---- flexDirection ----
			AddSectionLabel(L"flexDirection");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexDirection> options[] = {
					{ L"Row", FlexDirection::Row },
					{ L"Column", FlexDirection::Column },
					{ L"Row ↺", FlexDirection::RowReverse },
					{ L"Column ↺", FlexDirection::ColumnReverse },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->FlexDirection(value);
							Refresh();
						}
					});
					m_directionButtons.push_back({ button, value });
				}
			}

			// ---- justifyContent ----
			AddSectionLabel(L"justifyContent");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexJustify> options[] = {
					{ L"Start", FlexJustify::Start },
					{ L"Center", FlexJustify::Center },
					{ L"End", FlexJustify::End },
					{ L"Between", FlexJustify::SpaceBetween },
					{ L"Around", FlexJustify::SpaceAround },
					{ L"Evenly", FlexJustify::SpaceEvenly },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->JustifyContent(value);
							Refresh();
						}
					});
					m_justifyButtons.push_back({ button, value });
				}
			}

			// ---- alignItems ----
			AddSectionLabel(L"alignItems");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexAlign> options[] = {
					{ L"Start", FlexAlign::Start },
					{ L"Center", FlexAlign::Center },
					{ L"End", FlexAlign::End },
					{ L"Stretch", FlexAlign::Stretch },
					{ L"Baseline", FlexAlign::Baseline },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->AlignItems(value);
							Refresh();
						}
					});
					m_alignButtons.push_back({ button, value });
				}
			}

			// ---- alignSelf（子元素自身交叉轴对齐，Auto 时沿用容器 alignItems）----
			AddSectionLabel(L"alignSelf");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexAlign> options[] = {
					{ L"Auto", FlexAlign::Auto },
					{ L"Start", FlexAlign::Start },
					{ L"Center", FlexAlign::Center },
					{ L"End", FlexAlign::End },
					{ L"Stretch", FlexAlign::Stretch },
					{ L"Baseline", FlexAlign::Baseline },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->AlignSelf(value);
							Refresh();
						}
					});
					m_alignSelfButtons.push_back({ button, value });
				}
			}

			// ---- wrap ----
			AddSectionLabel(L"flexWrap");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexWrap> options[] = {
					{ L"NoWrap", FlexWrap::NoWrap },
					{ L"Wrap", FlexWrap::Wrap },
					{ L"Wrap ↺", FlexWrap::WrapReverse },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->Wrap(value);
							Refresh();
						}
					});
					m_wrapButtons.push_back({ button, value });
				}
			}

			// ---- alignContent（多行时行与行之间的对齐，需开启 Wrap 才生效）----
			AddSectionLabel(L"alignContent（多行生效）");
			{
				auto row = AddOptionRow();
				const std::pair<const wchar_t*, FlexAlign> options[] = {
					{ L"Start", FlexAlign::Start },
					{ L"Center", FlexAlign::Center },
					{ L"End", FlexAlign::End },
					{ L"Stretch", FlexAlign::Stretch },
					{ L"Between", FlexAlign::SpaceBetween },
					{ L"Around", FlexAlign::SpaceAround },
				};
				for (const auto& [label, value] : options)
				{
					auto button = MakeOptionButton(row, label);
					button.OnClick([this, value]
					{
						if (m_selected)
						{
							m_selected->panel->AlignContent(value);
							Refresh();
						}
					});
					m_alignContentButtons.push_back({ button, value });
				}
			}

			// ---- 数值滑块 ----
			AddSlider(L"宽度（0 = 自动）", 0.0, 400.0, 10.0, SliderKind::Width);
			AddSlider(L"高度（0 = 自动）", 0.0, 400.0, 10.0, SliderKind::Height);
			AddSlider(L"flexBasis（0 = 自动）", 0.0, 400.0, 10.0, SliderKind::FlexBasis);
			AddSlider(L"flexShrink", 0.0, 4.0, 0.5, SliderKind::FlexShrink);
			AddSlider(L"flexGrow", 0.0, 4.0, 0.5, SliderKind::Grow);
			AddSlider(L"aspectRatio（0 = 关闭）", 0.0, 3.0, 0.1, SliderKind::AspectRatio);
			AddSlider(L"minWidth（0 = 无）", 0.0, 400.0, 10.0, SliderKind::MinWidth);
			AddSlider(L"minHeight（0 = 无）", 0.0, 400.0, 10.0, SliderKind::MinHeight);
			AddSlider(L"maxWidth（0 = 无限制）", 0.0, 400.0, 10.0, SliderKind::MaxWidth);
			AddSlider(L"maxHeight（0 = 无限制）", 0.0, 400.0, 10.0, SliderKind::MaxHeight);
			AddSlider(L"padding", 0.0, 48.0, 4.0, SliderKind::Padding);
			AddSlider(L"margin", 0.0, 48.0, 4.0, SliderKind::Margin);
			AddSlider(L"gap", 0.0, 48.0, 4.0, SliderKind::Gap);
		}

		void AddText(const wchar_t* text, float size, const wchar_t* color)
		{
			auto block = Text_(text).FontSize(size).Foreground(color);
			m_content->AddChild(block);
		}

		void AddSectionLabel(const wchar_t* text)
		{
			auto label = Text_(text).FontSize(12).Foreground("#FF0F172A");
			m_content->AddChild(label);
		}

		PanelNode AddOptionRow()
		{
			auto row = Panel_();
			row->FlexDirection(FlexDirection::Row);
			row->Wrap(FlexWrap::Wrap);
			row->RowGap(6);
			row->ColumnGap(6);
			m_content->AddChild(row);
			return row;
		}

		ButtonNode MakeOptionButton(PanelNode& row, const wchar_t* label)
		{
			auto button = Button_(label).Height(28).Corner(6).FontSize(11);
			StyleOptionButton(button, false);
			row->AddChild(button);
			return button;
		}

		/// 选项按钮的四种状态配色：主题默认的悬停 / 按下是近白色，
		/// 会在自定义底色上把白色文字"吃掉"，这里显式指定与底色同色系的派生色
		static void StyleOptionButton(ButtonNode& button, bool active)
		{
			if (active)
			{
				button.Background("#FF2563EB");
				button.Background("#FF3B77F1", gui::PseudoClass::PointerOver);
				button.Background("#FF1E55C8", gui::PseudoClass::Pressed);
				button.Foreground("#FFFFFFFF");
			}
			else
			{
				button.Background("#FFE2E8F0");
				button.Background("#FFEAF0F7", gui::PseudoClass::PointerOver);
				button.Background("#FFD3DCE8", gui::PseudoClass::Pressed);
				button.Foreground("#FF334155");
			}
		}

		enum class SliderKind
		{
			Width,
			Height,
			FlexBasis,
			FlexShrink,
			Grow,
			AspectRatio,
			MinWidth,
			MinHeight,
			MaxWidth,
			MaxHeight,
			Padding,
			Margin,
			Gap,
		};

		/// 需要用一位小数显示的滑块（比例类属性）
		static bool IsFractionalSlider(SliderKind kind) noexcept
		{
			return kind == SliderKind::Grow || kind == SliderKind::FlexShrink ||
				kind == SliderKind::AspectRatio;
		}

		struct SliderEntry
		{
			SliderKind kind;
			gui::Slider* slider = nullptr;
			gui::TextBlock* value = nullptr;
		};

		void AddSlider(const wchar_t* title, double minimum, double maximum, double step, SliderKind kind)
		{
			auto header = Panel_();
			header->FlexDirection(FlexDirection::Row);
			header->JustifyContent(FlexJustify::SpaceBetween);
			header->RowGap(8);

			auto name = Text_(title).FontSize(12).Foreground("#FF475569");
			auto value = Text_(L"0").FontSize(12).Foreground("#FF2563EB");
			header->AddChild(name);
			header->AddChild(value);
			m_content->AddChild(header);

			auto slider = Slider_()
				.Minimum(minimum)
				.Maximum(maximum)
				.StepFrequency(step)
				.Value(minimum);
			m_content->AddChild(slider);

			m_sliders.push_back(SliderEntry{ kind, slider.self.get(), value.self.get() });

			TextBlockNode valueNode = value;
			slider.OnValueChanged([this, kind, valueNode](double v)
			{
				// 代码同步选中节点数值时会再次触发 ValueChanged，此处忽略
				if (m_refreshing || !m_selected)
				{
					return;
				}

				ApplySliderValue(kind, v);

				wchar_t buffer[32];
				swprintf_s(buffer, IsFractionalSlider(kind) ? L"%.1f" : L"%.0f", v);
				valueNode.self->Text(buffer);
			});
		}

		//================================================================
		// 预览区与示例树
		//================================================================
		void BuildPreview()
		{
			PanelNode rootBox;
			rootBox->FlexDirection(FlexDirection::Row);
			rootBox->Wrap(FlexWrap::Wrap);
			rootBox->AlignItems(FlexAlign::Stretch);
			rootBox->RowGap(8);
			rootBox->ColumnGap(8);
			rootBox->FlexGrow(1);
			rootBox->FlexShrink(1);
			// 不使用 Border：边框是真实布局属性（会扣减内容尺寸），
			// 会与官方 playground 的 Yoga 结果产生 1px 偏差
			rootBox.Background("#FFFFFFFF");
			rootBox->CornerRadius(4);

			m_preview->AddChild(rootBox);
			m_root = CreateNode(nullptr, std::move(rootBox));
			m_root->name = L"Root";
			m_root->background = L"#ffffff";
		}

		void BuildDemoTree()
		{
			auto* container = AppendChild(m_root);
			container->panel->Width(gui::DimensionValue::Point(140));
			container->panel->Height(gui::DimensionValue::Point(110));
			container->panel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(8.0f)));
			container->panel->RowGap(6);
			container->panel->ColumnGap(6);
			container->panel->AlignItems(FlexAlign::Center);
			container->ui.Background("#FFD9E2FC");
			container->background = L"#d9e2fc";

			auto* first = AppendChild(container);
			first->panel->Width(gui::DimensionValue::Point(44));
			first->panel->Height(gui::DimensionValue::Point(44));

			auto* second = AppendChild(container);
			second->panel->Width(gui::DimensionValue::Point(44));
			second->panel->Height(gui::DimensionValue::Point(44));

			auto* b = AppendChild(m_root);
			b->panel->Width(gui::DimensionValue::Point(64));
			b->panel->Height(gui::DimensionValue::Point(64));

			auto* c = AppendChild(m_root);
			c->panel->Width(gui::DimensionValue::Point(64));
			c->panel->Height(gui::DimensionValue::Point(64));
		}

		Node* CreateNode(Node* parent, PanelNode ui)
		{
			auto node = std::make_unique<Node>();
			node->panel = ui.self.get();
			node->ui = std::move(ui);
			node->parent = parent;
			node->depth = parent ? parent->depth + 1 : 0;
			node->name = parent ? L"Node " + std::to_wstring(m_nextId++) : L"Root";

			Node* raw = node.get();
			m_nodes.push_back(std::move(node));
			if (parent)
			{
				parent->children.push_back(raw);
			}
			return raw;
		}

		Node* AppendChild(Node* parent)
		{
			PanelNode box;
			box->FlexDirection(FlexDirection::Column);
			box->Width(gui::DimensionValue::Point(56));
			box->Height(gui::DimensionValue::Point(56));
			box->CornerRadius(4);
			const int paletteIndex = parent->depth % kPaletteCount;
			box.Background(kPalette[paletteIndex]);
			box.Border(1, "#FF94A3B8");

			parent->panel->AddChild(box);
			Node* node = CreateNode(parent, std::move(box));
			node->background = kPaletteRgb[paletteIndex];
			return node;
		}

		//================================================================
		// 从代码重建：解析结果 → 覆盖根节点属性并递归创建子节点
		//================================================================
		void ApplyCode()
		{
			if (!m_codeBox || !m_codeHint)
			{
				return;
			}

			ParsedNode parsed;
			JsxParser parser(m_codeBox->Text());
			if (!parser.ParseLayout(parsed))
			{
				m_codeHint->Foreground(gui::Colors::FromHex(L"#FFDC2626"));
				m_codeHint->Text(L"解析失败：请检查 <Layout> / <Node> 结构");
				return;
			}

			m_applyingCode = true;

			for (Node* child : std::vector<Node*>(m_root->children))
			{
				RemoveSubtree(child);
			}

			ResetRootForParsed();
			ApplyParsedStyle(m_root, parsed.style);
			for (const ParsedNode& child : parsed.children)
			{
				BuildParsedChild(m_root, child);
			}

			// 根节点是滚动容器时，滚动交给预览区外层 ScrollView 处理：
			// 根自身不再裁剪，否则超出根高度的内容在预览里永远看不到
			if (m_root->panel->Overflow() == gui::Overflow::Scroll)
			{
				m_root->panel->ClipToBounds(false);
			}

			m_selected = m_root;
			Select(m_root);
			m_applyingCode = false;
			Refresh();

			m_codeHint->Foreground(gui::Colors::FromHex(L"#FF16A34A"));
			m_codeHint->Text(L"已按代码重新渲染");
		}

		void ResetRootForParsed()
		{
			auto* panel = m_root->panel;
			panel->FlexDirection(FlexDirection::Column);
			panel->Wrap(FlexWrap::NoWrap);
			panel->JustifyContent(FlexJustify::Start);
			panel->AlignItems(FlexAlign::Stretch);
			panel->AlignContent(FlexAlign::Start);
			panel->AlignSelf(FlexAlign::Auto);
			panel->FlexGrow(0.0f);
			panel->FlexShrink(0.0f);
			panel->FlexBasis(gui::DimensionValue::Auto());
			panel->AspectRatio(kAutoSize);
			panel->Width(gui::DimensionValue::Auto());
			panel->Height(gui::DimensionValue::Auto());
			panel->MinWidth(gui::DimensionValue::Auto());
			panel->MinHeight(gui::DimensionValue::Auto());
			panel->MaxWidth(gui::DimensionValue::Auto());
			panel->MaxHeight(gui::DimensionValue::Auto());
			panel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(0.0f)));
			{
				const auto zero = gui::DimensionValue::Point(0.0f);
				panel->Margin(gui::DimensionThickness{ zero, zero, zero, zero });
			}
			panel->RowGap(0.0f);
			panel->ColumnGap(0.0f);
			panel->Position(gui::PositionType::Relative);
			panel->Inset(gui::Edge::Top, gui::DimensionValue::Auto());
			panel->Inset(gui::Edge::Right, gui::DimensionValue::Auto());
			panel->Inset(gui::Edge::Bottom, gui::DimensionValue::Auto());
			panel->Inset(gui::Edge::Left, gui::DimensionValue::Auto());
			panel->Overflow(gui::Overflow::Visible);
			panel->ZIndex(0);
			panel->Visibility(gui::Visibility::Visible);
			panel->BoxSizing(gui::BoxSizing::BorderBox);
			panel->Display(gui::DisplayMode::Flex);
			panel->BorderThickness(0.0f);

			m_root->ui.Background("#FFFFFFFF");
			m_root->background.clear(); // 代码未指定时不生成 backgroundColor
		}

		Node* BuildParsedChild(Node* parent, const ParsedNode& parsed)
		{
			PanelNode box;
			box->FlexDirection(FlexDirection::Column);

			Node* node = CreateNode(parent, box);
			ApplyParsedStyle(node, parsed.style);
			if (node->background.empty())
			{
				// 代码没写背景色时用调色板填充，仅为可视化；
				// 不写入 node->background，避免生成代码凭空多出颜色
				node->ui.Background(kPalette[parent->depth % kPaletteCount]);
			}
			parent->panel->AddChild(node->ui);

			for (const ParsedNode& child : parsed.children)
			{
				BuildParsedChild(node, child);
			}
			return node;
		}

		static std::wstring LowerValue(std::wstring value)
		{
			for (wchar_t& c : value)
			{
				c = static_cast<wchar_t>(std::towlower(c));
			}
			return value;
		}

		void ApplyParsedStyle(Node* node, const std::vector<StyleDecl>& style)
		{
			auto& ui = node->ui;
			auto* panel = node->panel;

			for (const StyleDecl& decl : style)
			{
				const std::wstring& key = decl.key;
				const std::wstring& value = decl.value;
				const std::wstring lowered = LowerValue(value);
				double number = 0.0;
				double percent = 0.0;

				// margin: auto（吃掉主轴剩余空间）；先于常规数值分支处理
				if (lowered == L"auto" && key.rfind(L"margin", 0) == 0)
				{
					const auto setAuto = [panel](gui::Edge edge)
					{
						panel->Margin(edge, gui::DimensionValue::Auto());
					};
					if (key == L"margin")
					{
						setAuto(gui::Edge::Left);
						setAuto(gui::Edge::Top);
						setAuto(gui::Edge::Right);
						setAuto(gui::Edge::Bottom);
					}
					else if (key == L"marginhorizontal")
					{
						setAuto(gui::Edge::Left);
						setAuto(gui::Edge::Right);
					}
					else if (key == L"marginvertical")
					{
						setAuto(gui::Edge::Top);
						setAuto(gui::Edge::Bottom);
					}
					else if (key == L"margintop") { setAuto(gui::Edge::Top); }
					else if (key == L"marginright") { setAuto(gui::Edge::Right); }
					else if (key == L"marginbottom") { setAuto(gui::Edge::Bottom); }
					else if (key == L"marginleft") { setAuto(gui::Edge::Left); }
					continue;
				}

				if (key == L"width")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Width(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Width(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"height")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Height(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Height(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"minwidth")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->MinWidth(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->MinWidth(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"minheight")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->MinHeight(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->MinHeight(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"maxwidth")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->MaxWidth(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->MaxWidth(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"maxheight")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->MaxHeight(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->MaxHeight(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"flex" && ParseNumberValue(value, number))
				{
					// React Native / Yoga 的 flex: 1 语义：grow=1, shrink=1, basis=0
					panel->FlexGrow(static_cast<float>(number));
					panel->FlexShrink(1.0f);
					panel->FlexBasis(gui::DimensionValue::Point(0.0f));
				}
				else if (key == L"flexgrow" && ParseNumberValue(value, number))
				{
					panel->FlexGrow(static_cast<float>(number));
				}
				else if (key == L"flexshrink" && ParseNumberValue(value, number))
				{
					panel->FlexShrink(static_cast<float>(number));
				}
				else if (key == L"flexbasis")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->FlexBasis(gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->FlexBasis(gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"aspectratio" && ParseNumberValue(value, number))
				{
					panel->AspectRatio(number);
				}
				else if (key == L"flexdirection")
				{
					if (lowered == L"row") panel->FlexDirection(FlexDirection::Row);
					else if (lowered == L"column") panel->FlexDirection(FlexDirection::Column);
					else if (lowered == L"row-reverse") panel->FlexDirection(FlexDirection::RowReverse);
					else if (lowered == L"column-reverse") panel->FlexDirection(FlexDirection::ColumnReverse);
				}
				else if (key == L"flexwrap")
				{
					if (lowered == L"nowrap") panel->Wrap(FlexWrap::NoWrap);
					else if (lowered == L"wrap") panel->Wrap(FlexWrap::Wrap);
					else if (lowered == L"wrap-reverse") panel->Wrap(FlexWrap::WrapReverse);
				}
				else if (key == L"justifycontent")
				{
					panel->JustifyContent(ParseJustifyName(lowered, panel->JustifyContent()));
				}
				else if (key == L"alignitems")
				{
					panel->AlignItems(ParseAlignName(lowered, panel->AlignItems()));
				}
				else if (key == L"alignself")
				{
					panel->AlignSelf(ParseAlignName(lowered, FlexAlign::Auto));
				}
				else if (key == L"aligncontent")
				{
					panel->AlignContent(ParseAlignName(lowered, panel->AlignContent()));
				}
				else if (key == L"gap" && ParseNumberValue(value, number))
				{
					panel->RowGap(static_cast<float>(number));
					panel->ColumnGap(static_cast<float>(number));
				}
				else if (key == L"rowgap" && ParseNumberValue(value, number))
				{
					panel->RowGap(static_cast<float>(number));
				}
				else if (key == L"columngap" && ParseNumberValue(value, number))
				{
					panel->ColumnGap(static_cast<float>(number));
				}
				else if (key == L"padding")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Padding(gui::LengthThickness::All(
							gui::LengthValue::Percent(static_cast<float>(percent))));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Padding(gui::LengthThickness::All(
							gui::LengthValue::Point(static_cast<float>(number))));
					}
				}
				else if (key == L"paddinghorizontal")
				{
					gui::LengthThickness padding = panel->Padding();
					if (ParsePercentValue(value, percent))
					{
						const auto v = gui::LengthValue::Percent(static_cast<float>(percent));
						padding[gui::Edge::Left] = v;
						padding[gui::Edge::Right] = v;
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						const auto v = gui::LengthValue::Point(static_cast<float>(number));
						padding[gui::Edge::Left] = v;
						padding[gui::Edge::Right] = v;
						panel->Padding(padding);
					}
				}
				else if (key == L"paddingvertical")
				{
					gui::LengthThickness padding = panel->Padding();
					if (ParsePercentValue(value, percent))
					{
						const auto v = gui::LengthValue::Percent(static_cast<float>(percent));
						padding[gui::Edge::Top] = v;
						padding[gui::Edge::Bottom] = v;
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						const auto v = gui::LengthValue::Point(static_cast<float>(number));
						padding[gui::Edge::Top] = v;
						padding[gui::Edge::Bottom] = v;
						panel->Padding(padding);
					}
				}
				else if (key == L"paddingtop")
				{
					if (ParsePercentValue(value, percent))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Top] = gui::LengthValue::Percent(static_cast<float>(percent));
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Top] = gui::LengthValue::Point(static_cast<float>(number));
						panel->Padding(padding);
					}
				}
				else if (key == L"paddingright")
				{
					if (ParsePercentValue(value, percent))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Right] = gui::LengthValue::Percent(static_cast<float>(percent));
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Right] = gui::LengthValue::Point(static_cast<float>(number));
						panel->Padding(padding);
					}
				}
				else if (key == L"paddingbottom")
				{
					if (ParsePercentValue(value, percent))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Bottom] = gui::LengthValue::Percent(static_cast<float>(percent));
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Bottom] = gui::LengthValue::Point(static_cast<float>(number));
						panel->Padding(padding);
					}
				}
				else if (key == L"paddingleft")
				{
					if (ParsePercentValue(value, percent))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Left] = gui::LengthValue::Percent(static_cast<float>(percent));
						panel->Padding(padding);
					}
					else if (ParseNumberValue(value, number))
					{
						gui::LengthThickness padding = panel->Padding();
						padding[gui::Edge::Left] = gui::LengthValue::Point(static_cast<float>(number));
						panel->Padding(padding);
					}
				}
				else if (key == L"margin")
				{
					if (ParsePercentValue(value, percent))
					{
						const auto v = gui::DimensionValue::Percent(static_cast<float>(percent));
						panel->Margin(gui::DimensionThickness{ v, v, v, v });
					}
					else if (ParseNumberValue(value, number))
					{
						const auto v = gui::DimensionValue::Point(static_cast<float>(number));
						panel->Margin(gui::DimensionThickness{ v, v, v, v });
					}
				}
				else if (key == L"marginhorizontal")
				{
					gui::DimensionThickness margin = panel->Margin();
					if (ParsePercentValue(value, percent))
					{
						const auto v = gui::DimensionValue::Percent(static_cast<float>(percent));
						margin[gui::Edge::Left] = v;
						margin[gui::Edge::Right] = v;
						panel->Margin(margin);
					}
					else if (ParseNumberValue(value, number))
					{
						const auto v = gui::DimensionValue::Point(static_cast<float>(number));
						margin[gui::Edge::Left] = v;
						margin[gui::Edge::Right] = v;
						panel->Margin(margin);
					}
				}
				else if (key == L"marginvertical")
				{
					gui::DimensionThickness margin = panel->Margin();
					if (ParsePercentValue(value, percent))
					{
						const auto v = gui::DimensionValue::Percent(static_cast<float>(percent));
						margin[gui::Edge::Top] = v;
						margin[gui::Edge::Bottom] = v;
						panel->Margin(margin);
					}
					else if (ParseNumberValue(value, number))
					{
						const auto v = gui::DimensionValue::Point(static_cast<float>(number));
						margin[gui::Edge::Top] = v;
						margin[gui::Edge::Bottom] = v;
						panel->Margin(margin);
					}
				}
				else if (key == L"margintop")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Margin(gui::Edge::Top, gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Margin(gui::Edge::Top, gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"marginright")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Margin(gui::Edge::Right, gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Margin(gui::Edge::Right, gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"marginbottom")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Margin(gui::Edge::Bottom, gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Margin(gui::Edge::Bottom, gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"marginleft")
				{
					if (ParsePercentValue(value, percent))
					{
						panel->Margin(gui::Edge::Left, gui::DimensionValue::Percent(static_cast<float>(percent)));
					}
					else if (ParseNumberValue(value, number))
					{
						panel->Margin(gui::Edge::Left, gui::DimensionValue::Point(static_cast<float>(number)));
					}
				}
				else if (key == L"backgroundcolor")
				{
					std::wstring argb;
					std::wstring rgb;
					if (ParseHexColor(value, argb, rgb))
					{
						ui.Background(argb);
						node->background = rgb;
					}
				}
				else if (key == L"borderradius" && ParseNumberValue(value, number))
				{
					panel->CornerRadius(static_cast<float>(number));
				}
				else if (key == L"position")
				{
					if (lowered == L"absolute") panel->Position(gui::PositionType::Absolute);
					else if (lowered == L"relative") panel->Position(gui::PositionType::Relative);
					else if (lowered == L"static") panel->Position(gui::PositionType::Static);
				}
				else if (key == L"top")
				{
					if (ParsePercentValue(value, percent))
						panel->Inset(gui::Edge::Top, gui::DimensionValue::Percent(static_cast<float>(percent)));
					else if (ParseNumberValue(value, number))
						panel->Inset(gui::Edge::Top, gui::DimensionValue::Point(static_cast<float>(number)));
				}
				else if (key == L"right")
				{
					if (ParsePercentValue(value, percent))
						panel->Inset(gui::Edge::Right, gui::DimensionValue::Percent(static_cast<float>(percent)));
					else if (ParseNumberValue(value, number))
						panel->Inset(gui::Edge::Right, gui::DimensionValue::Point(static_cast<float>(number)));
				}
				else if (key == L"bottom")
				{
					if (ParsePercentValue(value, percent))
						panel->Inset(gui::Edge::Bottom, gui::DimensionValue::Percent(static_cast<float>(percent)));
					else if (ParseNumberValue(value, number))
						panel->Inset(gui::Edge::Bottom, gui::DimensionValue::Point(static_cast<float>(number)));
				}
				else if (key == L"left")
				{
					if (ParsePercentValue(value, percent))
						panel->Inset(gui::Edge::Left, gui::DimensionValue::Percent(static_cast<float>(percent)));
					else if (ParseNumberValue(value, number))
						panel->Inset(gui::Edge::Left, gui::DimensionValue::Point(static_cast<float>(number)));
				}
				else if (key == L"display")
				{
					if (lowered == L"none") panel->Display(gui::DisplayMode::None);
					else if (lowered == L"contents") panel->Display(gui::DisplayMode::Contents);
					else panel->Display(gui::DisplayMode::Flex);
				}
				else if (key == L"boxsizing")
				{
					panel->BoxSizing(lowered == L"content-box"
						? gui::BoxSizing::ContentBox : gui::BoxSizing::BorderBox);
				}
				else if (key == L"borderwidth" && ParseNumberValue(value, number))
				{
					panel->BorderThickness(static_cast<float>(number));
				}
				else if (key == L"bordercolor")
				{
					std::wstring argb;
					std::wstring rgb;
					if (ParseHexColor(value, argb, rgb))
					{
						ui.BorderColor(argb);
						node->borderColor = rgb;
					}
				}
				else if (key == L"overflow")
				{
					if (lowered == L"hidden") panel->Overflow(gui::Overflow::Hidden);
					else if (lowered == L"scroll") panel->Overflow(gui::Overflow::Scroll);
					else panel->Overflow(gui::Overflow::Visible);
				}
				else if (key == L"zindex" && ParseNumberValue(value, number))
				{
					panel->ZIndex(static_cast<int>(std::lround(number)));
				}
				// 其余键当前框架不支持，直接忽略
			}
		}

		static FlexJustify ParseJustifyName(const std::wstring& value, FlexJustify fallback)
		{
			if (value == L"flex-start" || value == L"start") return FlexJustify::Start;
			if (value == L"center") return FlexJustify::Center;
			if (value == L"flex-end" || value == L"end") return FlexJustify::End;
			if (value == L"space-between") return FlexJustify::SpaceBetween;
			if (value == L"space-around") return FlexJustify::SpaceAround;
			if (value == L"space-evenly") return FlexJustify::SpaceEvenly;
			return fallback;
		}

		static FlexAlign ParseAlignName(const std::wstring& value, FlexAlign fallback)
		{
			if (value == L"auto") return FlexAlign::Auto;
			if (value == L"stretch") return FlexAlign::Stretch;
			if (value == L"flex-start" || value == L"start") return FlexAlign::Start;
			if (value == L"center") return FlexAlign::Center;
			if (value == L"flex-end" || value == L"end") return FlexAlign::End;
			if (value == L"baseline") return FlexAlign::Baseline;
			if (value == L"space-between") return FlexAlign::SpaceBetween;
			if (value == L"space-around") return FlexAlign::SpaceAround;
			if (value == L"space-evenly") return FlexAlign::SpaceEvenly;
			return fallback;
		}

		//================================================================
		// 选中 / 增删
		//================================================================
		void SelectAt(POINT pt)
		{
			const double scale = m_wnd->GetScale();
			const gui::Point point{ static_cast<float>(pt.x / scale), static_cast<float>(pt.y / scale) };

			Node* best = nullptr;
			int bestDepth = -1;
			// 反向遍历：同深度（同层兄弟重叠）时后添加的在上层
			for (auto it = m_nodes.rbegin(); it != m_nodes.rend(); ++it)
			{
				Node* node = it->get();
				const gui::Point origin = node->panel->PointToRoot(gui::Point{ 0.0f, 0.0f });
				const float width = static_cast<float>(node->panel->ActualWidth());
				const float height = static_cast<float>(node->panel->ActualHeight());

				if (point.X >= origin.X && point.X <= origin.X + width &&
					point.Y >= origin.Y && point.Y <= origin.Y + height &&
					node->depth > bestDepth)
				{
					best = node;
					bestDepth = node->depth;
				}
			}

			if (best && best != m_selected)
			{
				Select(best);
				Refresh();
			}
		}

		void Select(Node* node)
		{
			m_selected = node;

			for (auto& entry : m_nodes)
			{
				const bool selected = entry.get() == m_selected;
				entry->ui.BorderColor(selected ? "#FF2563EB" : "#FF94A3B8");
			}
			UpdateStatus();
		}

		void AddChildToSelected()
		{
			if (!m_selected)
			{
				return;
			}
			AppendChild(m_selected);
			Refresh();
		}

		void DeleteSelected()
		{
			if (!m_selected || m_selected == m_root)
			{
				return;
			}

			Node* parent = m_selected->parent;
			RemoveSubtree(m_selected);
			m_selected = parent;
			Select(m_selected);
			Refresh();
		}

		void RemoveSubtree(Node* node)
		{
			for (Node* child : std::vector<Node*>(node->children))
			{
				RemoveSubtree(child);
			}

			if (node->parent)
			{
				node->parent->panel->RemoveChild(node->panel);
				auto& siblings = node->parent->children;
				siblings.erase(std::remove(siblings.begin(), siblings.end(), node), siblings.end());
			}

			m_nodes.erase(
				std::remove_if(m_nodes.begin(), m_nodes.end(),
					[&](const std::unique_ptr<Node>& entry) { return entry.get() == node; }),
				m_nodes.end());
		}

		void ResetTree()
		{
			for (Node* child : std::vector<Node*>(m_root->children))
			{
				RemoveSubtree(child);
			}

			auto* rootPanel = m_root->panel;
			rootPanel->FlexDirection(FlexDirection::Row);
			rootPanel->Wrap(FlexWrap::Wrap);
			rootPanel->JustifyContent(FlexJustify::Start);
			rootPanel->AlignItems(FlexAlign::Stretch);
			rootPanel->RowGap(8);
			rootPanel->ColumnGap(8);
			rootPanel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(0.0f)));
			{
				const auto zero = gui::DimensionValue::Point(0.0f);
				rootPanel->Margin(gui::DimensionThickness{ zero, zero, zero, zero });
			}
			rootPanel->FlexGrow(1);
			rootPanel->FlexShrink(1);
			rootPanel->FlexBasis(gui::DimensionValue::Auto());
			rootPanel->AlignSelf(FlexAlign::Auto);
			rootPanel->AspectRatio(kAutoSize);
			rootPanel->Width(gui::DimensionValue::Auto());
			rootPanel->Height(gui::DimensionValue::Auto());
			rootPanel->MinWidth(gui::DimensionValue::Auto());
			rootPanel->MinHeight(gui::DimensionValue::Auto());
			rootPanel->MaxWidth(gui::DimensionValue::Auto());
			rootPanel->MaxHeight(gui::DimensionValue::Auto());

			BuildDemoTree();
			m_selected = m_root;
			Select(m_root);
			Refresh();
		}

		//================================================================
		// 属性同步
		//================================================================
		void ApplySliderValue(SliderKind kind, double value)
		{
			auto* panel = m_selected->panel;

			switch (kind)
			{
			case SliderKind::Width:
				panel->Width(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				// 根节点默认靠 grow 填满预览区，显式宽度时让出 grow
				if (m_selected == m_root)
				{
					panel->FlexGrow(value > 0.0 ? 0.0f : 1.0f);
				}
				break;
			case SliderKind::Height:
				panel->Height(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				break;
			case SliderKind::FlexBasis:
				panel->FlexBasis(value > 0.0
					? gui::DimensionValue::Point(static_cast<float>(value))
					: gui::DimensionValue::Auto());
				break;
			case SliderKind::FlexShrink:
				panel->FlexShrink(static_cast<float>(value));
				break;
			case SliderKind::Grow:
				panel->FlexGrow(static_cast<float>(value));
				break;
			case SliderKind::AspectRatio:
				panel->AspectRatio(value > 0.0 ? value : kAutoSize);
				break;
			case SliderKind::MinWidth:
				panel->MinWidth(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				break;
			case SliderKind::MinHeight:
				panel->MinHeight(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				break;
			case SliderKind::MaxWidth:
				panel->MaxWidth(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				break;
			case SliderKind::MaxHeight:
				panel->MaxHeight(value > 0.0 ? gui::DimensionValue::Point(static_cast<float>(value)) : gui::DimensionValue::Auto());
				break;
			case SliderKind::Padding:
				panel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(static_cast<float>(value))));
				break;
			case SliderKind::Margin:
			{
				const auto margin = gui::DimensionValue::Point(static_cast<float>(value));
				panel->Margin(gui::DimensionThickness{ margin, margin, margin, margin });
				break;
			}
			case SliderKind::Gap:
				panel->RowGap(static_cast<float>(value));
				panel->ColumnGap(static_cast<float>(value));
				break;
			}
		}

		void Refresh()
		{
			if (!m_selected)
			{
				return;
			}

			m_refreshing = true;

			// 选项按钮高亮
			const auto markOptions = [](auto& buttons, auto current)
			{
				for (auto& [button, value] : buttons)
				{
					StyleOptionButton(button, value == current);
				}
			};
			markOptions(m_directionButtons, m_selected->panel->FlexDirection());
			markOptions(m_justifyButtons, m_selected->panel->JustifyContent());
			markOptions(m_alignButtons, m_selected->panel->AlignItems());
			markOptions(m_alignSelfButtons, m_selected->panel->AlignSelf());
			markOptions(m_wrapButtons, m_selected->panel->Wrap());
			markOptions(m_alignContentButtons, m_selected->panel->AlignContent());

			// 滑块数值
			for (const SliderEntry& entry : m_sliders)
			{
				const double value = ReadSliderValue(entry.kind);
				entry.slider->Value(value);

				wchar_t buffer[32];
				swprintf_s(buffer, IsFractionalSlider(entry.kind) ? L"%.1f" : L"%.0f", value);
				entry.value->Text(buffer);
			}

			m_selectionText->Text(Describe(m_selected));

			m_refreshing = false;
			UpdateStatus();
			SyncCode();
		}

		//================================================================
		// 代码生成：把当前节点树序列化成 <Layout>/<Node> JSX
		//================================================================
		void SyncCode()
		{
			if (m_codeBox && !m_applyingCode)
			{
				m_codeBox->Text(GenerateCode());
			}
		}

		std::wstring GenerateCode() const
		{
			std::wstring out = L"<Layout config={{useWebDefaults: false}}>\n";
			if (m_root)
			{
				WriteNodeCode(out, m_root, 1);
			}
			out += L"</Layout>\n";
			return out;
		}

		static std::wstring NumberText(double value)
		{
			// 统一按两位小数输出，再去掉小数尾零。
			// 注意不能对整数格式（%.0f）做尾零裁剪，否则 40 会被裁成 4
			wchar_t buffer[32];
			swprintf_s(buffer, L"%.2f", value);
			std::wstring text(buffer);
			while (!text.empty() && text.back() == L'0')
			{
				text.pop_back();
			}
			if (!text.empty() && text.back() == L'.')
			{
				text.pop_back();
			}
			return text.empty() ? L"0" : text;
		}

		void WriteNodeCode(std::wstring& out, const Node* node, int depth) const
		{
			const std::wstring pad(static_cast<std::size_t>(depth) * 2, L' ');
			const std::vector<std::wstring> lines = StyleLines(node);

			if (lines.empty())
			{
				out += pad + L"<Node>\n";
			}
			else
			{
				out += pad + L"<Node\n";
				out += pad + L"  style={{\n";
				for (const std::wstring& line : lines)
				{
					out += pad + L"    " + line + L",\n";
				}
				out += pad + L"  }}\n";
				out += pad + L">\n";
			}

			for (const Node* child : node->children)
			{
				WriteNodeCode(out, child, depth + 1);
			}
			out += pad + L"</Node>\n";
		}

		std::vector<std::wstring> StyleLines(const Node* node) const
		{
			const auto* panel = node->panel;
			std::vector<std::wstring> lines;
			const auto add = [&lines](std::wstring key, std::wstring value)
			{
				lines.push_back(std::move(key) + L": " + std::move(value));
			};
			const auto addNumber = [&add](const wchar_t* key, double value)
			{
				add(key, NumberText(value));
			};

			const auto addPercent = [&add](const wchar_t* key, double percent)
			{
				add(key, L"'" + NumberText(percent) + L"%'");
			};

			// 尺寸三态：Auto 不输出，Point / Percent 分别按像素、百分比输出
			const auto addDimension = [&addNumber, &addPercent](const wchar_t* key, const gui::DimensionValue& value)
			{
				if (value.Type() == gui::DimensionValue::Unit::Point)
				{
					if (value.Value() > 0.0f)
					{
						addNumber(key, value.Value());
					}
				}
				else if (value.Type() == gui::DimensionValue::Unit::Percent)
				{
					addPercent(key, value.Value());
				}
			};

			addDimension(L"width", panel->Width());
			addDimension(L"height", panel->Height());
			addDimension(L"minWidth", panel->MinWidth());
			addDimension(L"minHeight", panel->MinHeight());
			addDimension(L"maxWidth", panel->MaxWidth());
			addDimension(L"maxHeight", panel->MaxHeight());

			const double grow = panel->FlexGrow();
			const double shrink = panel->FlexShrink();
			const gui::DimensionValue basis = panel->FlexBasis();
			const bool basisIsZero = basis.Type() == gui::DimensionValue::Unit::Point && basis.Value() == 0.0f;
			if (std::fabs(grow - 1.0) < 0.001 && std::fabs(shrink - 1.0) < 0.001 && basisIsZero)
			{
				add(L"flex", L"1");
			}
			else
			{
				if (grow > 0.0)
				{
					addNumber(L"flexGrow", grow);
				}
				if (shrink > 0.0)
				{
					addNumber(L"flexShrink", shrink);
				}
				if (basis.Type() == gui::DimensionValue::Unit::Point)
				{
					addNumber(L"flexBasis", basis.Value());
				}
				else if (basis.Type() == gui::DimensionValue::Unit::Percent)
				{
					addPercent(L"flexBasis", basis.Value());
				}
			}

			if (std::isfinite(panel->AspectRatio()))
			{
				addNumber(L"aspectRatio", panel->AspectRatio());
			}

			if (panel->FlexDirection() != FlexDirection::Column)
			{
				add(L"flexDirection", L"'" + DirectionName(panel->FlexDirection()) + L"'");
			}
			if (panel->Wrap() != FlexWrap::NoWrap)
			{
				add(L"flexWrap", L"'" + WrapName(panel->Wrap()) + L"'");
			}
			if (panel->JustifyContent() != FlexJustify::Start)
			{
				add(L"justifyContent", L"'" + JustifyName(panel->JustifyContent()) + L"'");
			}
			if (panel->AlignItems() != FlexAlign::Stretch)
			{
				add(L"alignItems", L"'" + AlignName(panel->AlignItems()) + L"'");
			}
			if (panel->AlignSelf() != FlexAlign::Auto)
			{
				add(L"alignSelf", L"'" + AlignName(panel->AlignSelf()) + L"'");
			}
			if (panel->AlignContent() != FlexAlign::Start)
			{
				add(L"alignContent", L"'" + AlignContentName(panel->AlignContent()) + L"'");
			}

			if (panel->Position() != gui::PositionType::Relative)
			{
				add(L"position", L"'" + PositionName(panel->Position()) + L"'");
			}
			const auto emitInset = [&](const wchar_t* key, gui::Edge edge)
			{
				const gui::DimensionValue value = panel->Inset(edge);
				if (value.Type() == gui::DimensionValue::Unit::Point)
				{
					addNumber(key, value.Value());
				}
				else if (value.Type() == gui::DimensionValue::Unit::Percent)
				{
					addPercent(key, value.Value());
				}
			};
			emitInset(L"top", gui::Edge::Top);
			emitInset(L"right", gui::Edge::Right);
			emitInset(L"bottom", gui::Edge::Bottom);
			emitInset(L"left", gui::Edge::Left);

			const double rowGap = panel->RowGap();
			const double columnGap = panel->ColumnGap();
			if (rowGap > 0.0 && rowGap == columnGap)
			{
				addNumber(L"gap", rowGap);
			}
			else
			{
				if (rowGap > 0.0)
				{
					addNumber(L"rowGap", rowGap);
				}
				if (columnGap > 0.0)
				{
					addNumber(L"columnGap", columnGap);
				}
			}

			{
				const gui::LengthThickness padding = panel->Padding();
				const auto emitEdge = [&](const wchar_t* key, const gui::LengthValue& value)
				{
					if (value.IsPercent())
					{
						addPercent(key, value.Value());
					}
					else if (value.Value() > 0.0f)
					{
						addNumber(key, value.Value());
					}
				};
				if (padding[gui::Edge::Left] == padding[gui::Edge::Top] &&
					padding[gui::Edge::Top] == padding[gui::Edge::Right] &&
					padding[gui::Edge::Right] == padding[gui::Edge::Bottom])
				{
					emitEdge(L"padding", padding[gui::Edge::Left]);
				}
				else if (padding[gui::Edge::Left] == padding[gui::Edge::Right] &&
					padding[gui::Edge::Top] == padding[gui::Edge::Bottom])
				{
					emitEdge(L"paddingVertical", padding[gui::Edge::Top]);
					emitEdge(L"paddingHorizontal", padding[gui::Edge::Left]);
				}
				else
				{
					emitEdge(L"paddingTop", padding[gui::Edge::Top]);
					emitEdge(L"paddingRight", padding[gui::Edge::Right]);
					emitEdge(L"paddingBottom", padding[gui::Edge::Bottom]);
					emitEdge(L"paddingLeft", padding[gui::Edge::Left]);
				}
			}

			const auto marginAuto = [panel](gui::Edge edge)
			{
				return panel->Margin(edge).Type() == gui::DimensionValue::Unit::Auto;
			};
			const bool mlAuto = marginAuto(gui::Edge::Left);
			const bool mtAuto = marginAuto(gui::Edge::Top);
			const bool mrAuto = marginAuto(gui::Edge::Right);
			const bool mbAuto = marginAuto(gui::Edge::Bottom);
			if (mlAuto || mtAuto || mrAuto || mbAuto)
			{
				if (mlAuto && mtAuto && mrAuto && mbAuto)
				{
					add(L"margin", L"'auto'");
				}
				else if (mlAuto && mrAuto && !mtAuto && !mbAuto)
				{
					add(L"marginHorizontal", L"'auto'");
				}
				else if (mtAuto && mbAuto && !mlAuto && !mrAuto)
				{
					add(L"marginVertical", L"'auto'");
				}
				else
				{
					if (mtAuto) add(L"marginTop", L"'auto'");
					if (mrAuto) add(L"marginRight", L"'auto'");
					if (mbAuto) add(L"marginBottom", L"'auto'");
					if (mlAuto) add(L"marginLeft", L"'auto'");
				}
			}
			else
			{
				const gui::DimensionThickness margin = panel->Margin();
				const auto emitEdge = [&](const wchar_t* key, const gui::DimensionValue& value)
				{
					if (value.Type() == gui::DimensionValue::Unit::Point)
					{
						if (value.Value() > 0.0f)
						{
							addNumber(key, value.Value());
						}
					}
					else if (value.Type() == gui::DimensionValue::Unit::Percent)
					{
						addPercent(key, value.Value());
					}
				};
				if (margin[gui::Edge::Left] == margin[gui::Edge::Top] &&
					margin[gui::Edge::Top] == margin[gui::Edge::Right] &&
					margin[gui::Edge::Right] == margin[gui::Edge::Bottom])
				{
					emitEdge(L"margin", margin[gui::Edge::Left]);
				}
				else if (margin[gui::Edge::Left] == margin[gui::Edge::Right] &&
					margin[gui::Edge::Top] == margin[gui::Edge::Bottom])
				{
					emitEdge(L"marginVertical", margin[gui::Edge::Top]);
					emitEdge(L"marginHorizontal", margin[gui::Edge::Left]);
				}
				else
				{
					emitEdge(L"marginTop", margin[gui::Edge::Top]);
					emitEdge(L"marginRight", margin[gui::Edge::Right]);
					emitEdge(L"marginBottom", margin[gui::Edge::Bottom]);
					emitEdge(L"marginLeft", margin[gui::Edge::Left]);
				}
			}

			if (panel->Display() == gui::DisplayMode::None ||
				(panel->Display() == gui::DisplayMode::Flex && panel->Visibility() != gui::Visibility::Visible))
			{
				add(L"display", L"'none'");
			}
			else if (panel->Display() == gui::DisplayMode::Contents)
			{
				add(L"display", L"'contents'");
			}
			if (panel->BoxSizing() == gui::BoxSizing::ContentBox)
			{
				add(L"boxSizing", L"'content-box'");
			}
			if (panel->BorderThickness() > 0.0f)
			{
				addNumber(L"borderWidth", panel->BorderThickness());
				if (!node->borderColor.empty())
				{
					add(L"borderColor", L"'" + node->borderColor + L"'");
				}
			}
			if (panel->Overflow() != gui::Overflow::Visible)
			{
				add(L"overflow", L"'" + OverflowName(panel->Overflow()) + L"'");
			}
			if (panel->ZIndex() != 0)
			{
				addNumber(L"zIndex", panel->ZIndex());
			}

			if (!node->background.empty())
			{
				add(L"backgroundColor", L"'" + node->background + L"'");
			}
			if (panel->CornerRadius() > 0.0)
			{
				addNumber(L"borderRadius", panel->CornerRadius());
			}
			return lines;
		}

		static std::wstring DirectionName(FlexDirection value)
		{
			switch (value)
			{
			case FlexDirection::Row: return L"row";
			case FlexDirection::RowReverse: return L"row-reverse";
			case FlexDirection::ColumnReverse: return L"column-reverse";
			default: return L"column";
			}
		}

		static std::wstring WrapName(FlexWrap value)
		{
			switch (value)
			{
			case FlexWrap::Wrap: return L"wrap";
			case FlexWrap::WrapReverse: return L"wrap-reverse";
			default: return L"nowrap";
			}
		}

		static std::wstring JustifyName(FlexJustify value)
		{
			switch (value)
			{
			case FlexJustify::Center: return L"center";
			case FlexJustify::End: return L"flex-end";
			case FlexJustify::SpaceBetween: return L"space-between";
			case FlexJustify::SpaceAround: return L"space-around";
			case FlexJustify::SpaceEvenly: return L"space-evenly";
			default: return L"flex-start";
			}
		}

		/// alignContent 专有：含 space-between / space-around / space-evenly（alignItems 不适用）
		static std::wstring AlignContentName(FlexAlign value)
		{
			switch (value)
			{
			case FlexAlign::SpaceBetween: return L"space-between";
			case FlexAlign::SpaceAround: return L"space-around";
			case FlexAlign::SpaceEvenly: return L"space-evenly";
			case FlexAlign::Center: return L"center";
			case FlexAlign::End: return L"flex-end";
			case FlexAlign::Stretch: return L"stretch";
			default: return L"flex-start";
			}
		}

		static std::wstring OverflowName(gui::Overflow value)
		{
			switch (value)
			{
			case gui::Overflow::Hidden: return L"hidden";
			case gui::Overflow::Scroll: return L"scroll";
			default: return L"visible";
			}
		}

		static std::wstring PositionName(gui::PositionType value)
		{
			switch (value)
			{
			case gui::PositionType::Absolute: return L"absolute";
			case gui::PositionType::Static: return L"static";
			default: return L"relative";
			}
		}

		static std::wstring AlignName(FlexAlign value)
		{
			switch (value)
			{
			case FlexAlign::Start: return L"flex-start";
			case FlexAlign::Center: return L"center";
			case FlexAlign::End: return L"flex-end";
			case FlexAlign::Stretch: return L"stretch";
			case FlexAlign::Baseline: return L"baseline";
			default: return L"auto";
			}
		}

		double ReadSliderValue(SliderKind kind) const
		{
			const auto* panel = m_selected->panel;
			const auto pointValue = [](const gui::DimensionValue& value)
			{
				return value.Type() == gui::DimensionValue::Unit::Point
					? static_cast<double>(value.Value()) : 0.0;
			};
			switch (kind)
			{
			case SliderKind::Width:
				return pointValue(panel->Width());
			case SliderKind::Height:
				return pointValue(panel->Height());
			case SliderKind::FlexBasis:
				return pointValue(panel->FlexBasis());
			case SliderKind::FlexShrink:
				return panel->FlexShrink();
			case SliderKind::Grow:
				return panel->FlexGrow();
			case SliderKind::AspectRatio:
			{
				const double ratio = panel->AspectRatio();
				return (ratio > 0.0 && std::isfinite(ratio)) ? ratio : 0.0;
			}
			case SliderKind::MinWidth:
				return pointValue(panel->MinWidth());
			case SliderKind::MinHeight:
				return pointValue(panel->MinHeight());
			case SliderKind::MaxWidth:
				return pointValue(panel->MaxWidth());
			case SliderKind::MaxHeight:
				return pointValue(panel->MaxHeight());
			case SliderKind::Padding:
			{
				const gui::LengthValue padding = panel->Padding()[gui::Edge::Left];
				return padding.IsPercent() ? 0.0 : padding.Value();
			}
			case SliderKind::Margin:
				return pointValue(panel->Margin(gui::Edge::Left));
			case SliderKind::Gap:
				return panel->RowGap();
			}
			return 0.0;
		}

		std::wstring Describe(const Node* node) const
		{
			std::vector<std::wstring> parts;
			for (const Node* current = node; current; current = current->parent)
			{
				parts.push_back(current->name);
			}
			std::reverse(parts.begin(), parts.end());

			std::wstring text = L"选中：";
			for (std::size_t i = 0; i < parts.size(); ++i)
			{
				if (i > 0)
				{
					text += L" / ";
				}
				text += parts[i];
			}
			return text;
		}

		void UpdateStatus()
		{
			if (!m_status || !m_selected)
			{
				return;
			}

			const gui::Point origin = m_selected->panel->PointToRoot(gui::Point{ 0.0f, 0.0f });
			const std::wstring path = Describe(m_selected);
			wchar_t buffer[200];
			swprintf_s(buffer, L"%s\nx=%.0f  y=%.0f  w=%.0f  h=%.0f",
				path.c_str(),
				origin.X,
				origin.Y,
				m_selected->panel->ActualWidth(),
				m_selected->panel->ActualHeight());
			m_status->Text(buffer);
		}

		static constexpr const wchar_t* kPalette[] = {
			L"#FF93B4FA",
			L"#FF86EFAC",
			L"#FFFCD34D",
			L"#FFFDA4AF",
			L"#FFC4B5FD",
		};
		static constexpr const wchar_t* kPaletteRgb[] = {
			L"#93b4fa",
			L"#86efac",
			L"#fcd34d",
			L"#fda4af",
			L"#c4b5fd",
		};
		static constexpr int kPaletteCount = static_cast<int>(sizeof(kPalette) / sizeof(kPalette[0]));

		gui::Window* m_wnd = nullptr;
		gui::Panel* m_content = nullptr;
		std::shared_ptr<gui::Panel> m_preview;
		std::shared_ptr<gui::ScrollView> m_previewScroll;
		gui::TextBlock* m_status = nullptr;
		gui::TextBlock* m_selectionText = nullptr;
		gui::TextBox* m_codeBox = nullptr;
		gui::TextBlock* m_codeHint = nullptr;

		std::vector<std::unique_ptr<Node>> m_nodes;
		Node* m_root = nullptr;
		Node* m_selected = nullptr;
		int m_nextId = 1;
		bool m_refreshing = false;
		bool m_applyingCode = false;

		/// 测试按钮：把 previewScroll / previewContent 以及其下所有节点的
		/// 计算后（布局后）位置与尺寸打印到调试输出，并追加写入临时日志文件。
		void PrintLayoutSizes()
		{
			std::wstring report;
			report += L"========== 预览区计算后尺寸 ==========\n";
			auto addLine = [&](const std::wstring& line)
			{
				report += line;
				report += L'\n';
			};

			// ---- previewScroll ----
			if (m_previewScroll)
			{
				const gui::Point o = m_previewScroll->PointToRoot(gui::Point{ 0.0f, 0.0f });
				wchar_t buf[320];
				swprintf_s(buf,
					L"[previewScroll]  origin=(%.1f, %.1f)  actual=(%.1f x %.1f)  "
					L"viewport=(%.1f x %.1f)  extent=(%.1f x %.1f)  "
					L"offset=(%.1f, %.1f)  scrollable=(%.1f, %.1f)",
					o.X, o.Y,
					m_previewScroll->ActualWidth(), m_previewScroll->ActualHeight(),
					m_previewScroll->ViewportSize().Width, m_previewScroll->ViewportSize().Height,
					m_previewScroll->ExtentSize().Width, m_previewScroll->ExtentSize().Height,
					m_previewScroll->HorizontalOffset(), m_previewScroll->VerticalOffset(),
					m_previewScroll->ScrollableWidth(), m_previewScroll->ScrollableHeight());
				addLine(buf);
			}
			else
			{
				addLine(L"[previewScroll]  (null)");
			}

			// ---- previewContent = m_preview ----
			gui::Point previewOrigin{ 0.0f, 0.0f };
			if (m_preview)
			{
				previewOrigin = m_preview->PointToRoot(gui::Point{ 0.0f, 0.0f });
				wchar_t buf[200];
				swprintf_s(buf, L"[previewContent] origin=(%.1f, %.1f)  actual=(%.1f x %.1f)",
					previewOrigin.X, previewOrigin.Y,
					m_preview->ActualWidth(), m_preview->ActualHeight());
				addLine(buf);
			}
			else
			{
				addLine(L"[previewContent] (null)");
			}

			// ---- previewContent 下的节点树 ----
			addLine(L"-- 子节点（相对 previewContent 的偏移 + 自身尺寸）--");
			for (const auto& node : m_nodes)
			{
				const gui::Point o = node->panel->PointToRoot(gui::Point{ 0.0f, 0.0f });
				wchar_t buf[256];
				swprintf_s(buf,
					L"  %-10s (depth=%d)  offset=(%6.1f, %6.1f)  actual=(%.1f x %.1f)",
					node->name.c_str(), node->depth,
					o.X - previewOrigin.X, o.Y - previewOrigin.Y,
					node->panel->ActualWidth(), node->panel->ActualHeight());
				addLine(buf);
			}
			report += L"========================================\n";

			// 1) 调试器输出（VS 输出窗口 / DebugView 可见）
			OutputDebugStringW(report.c_str());

			// 2) 追加写入临时文件，无调试器时也能查看
			std::wstring path;
			wchar_t tmpDir[MAX_PATH] = {};
			const DWORD len = ::GetTempPathW(MAX_PATH, tmpDir);
			if (len > 0 && len < MAX_PATH)
			{
				path = std::wstring(tmpDir) + L"TestYogaPlayground_sizes.log";
				std::wofstream ofs(path, std::ios::app);
				if (ofs.is_open())
				{
					ofs << report;
				}
			}

			// 3) 在右侧代码面板提示区告知用户输出位置
			if (m_codeHint)
			{
				std::wstring hint = L"尺寸已打印到调试输出";
				if (!path.empty())
				{
					hint += L"，并追加写入：" + path;
				}
				m_codeHint->Text(hint.c_str());
			}
		}

		std::vector<std::pair<ButtonNode, FlexDirection>> m_directionButtons;
		std::vector<std::pair<ButtonNode, FlexJustify>> m_justifyButtons;
		std::vector<std::pair<ButtonNode, FlexAlign>> m_alignButtons;
		std::vector<std::pair<ButtonNode, FlexAlign>> m_alignSelfButtons;
		std::vector<std::pair<ButtonNode, FlexWrap>> m_wrapButtons;
		std::vector<std::pair<ButtonNode, FlexAlign>> m_alignContentButtons;
		std::vector<SliderEntry> m_sliders;
	};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App& app = gui::App::Get();
	app.SetDebugHighlightEnabled(true);

	gui::Window wnd(L"Yoga Playground —— 交互式 Flex 布局练习场");
	wnd.SetMinSize(1280, 720);
	wnd.SetSize(1660, 900);
	wnd.SetCenter();

	Playground playground;
	playground.Build(wnd);

	wnd.Show(nCmdShow);
	return app.Run();
}
