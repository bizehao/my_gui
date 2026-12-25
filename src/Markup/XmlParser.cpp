#include "XmlParser.h"

#include <cstring>

namespace gui::markup
{
	namespace
	{
		constexpr bool IsNameStart(wchar_t c)
		{
			return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || c == L'_' || c > 0x7F;
		}

		constexpr bool IsNameChar(wchar_t c)
		{
			return IsNameStart(c) || (c >= L'0' && c <= L'9') || c == L'-' || c == L'.' || c == L':';
		}

		constexpr bool IsWs(wchar_t c)
		{
			return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
		}

		struct Parser
		{
			const wchar_t *p = nullptr;
			const wchar_t *end = nullptr;
			int line = 1;

			[[noreturn]] void Fail(const std::wstring &message) const
			{
				throw ParseError(L"第 " + std::to_wstring(line) + L" 行：" + message);
			}

			void Advance()
			{
				if (p != end && *p == L'\n')
				{
					++line;
				}
				++p;
			}

			bool AtEnd() const { return p == end; }
			wchar_t Peek() const { return *p; }

			bool Match(wchar_t c)
			{
				if (p != end && *p == c)
				{
					Advance();
					return true;
				}
				return false;
			}

			void SkipWs()
			{
				while (p != end && IsWs(*p))
				{
					Advance();
				}
			}

			/// 前进直到越过 token（如 "?>" / "-->"）；找不到就消耗到结尾。
			void AdvancePast(std::wstring_view token)
			{
				while (p != end)
				{
					if (static_cast<size_t>(end - p) >= token.size()
						&& std::wstring_view(p, token.size()) == token)
					{
						for (size_t i = 0; i < token.size(); ++i)
						{
							Advance();
						}
						return;
					}
					Advance();
				}
			}

			/// 跳过处理指令 / 注释 / DOCTYPE（可连续出现，前后空白一并吞掉）
			void SkipMisc()
			{
				for (;;)
				{
					SkipWs();
					if (p == end)
					{
						return;
					}
					if (static_cast<size_t>(end - p) >= 2 && p[0] == L'<' && p[1] == L'?')
					{
						AdvancePast(L"?>");
					}
					else if (static_cast<size_t>(end - p) >= 4 && p[0] == L'<' && p[1] == L'!'
							 && p[2] == L'-' && p[3] == L'-')
					{
						AdvancePast(L"-->");
					}
					else if (static_cast<size_t>(end - p) >= 2 && p[0] == L'<' && p[1] == L'!')
					{
						// DOCTYPE 等：标记子集里不出现，宽松跳到 '>'
						while (p != end && *p != L'>')
						{
							Advance();
						}
						Match(L'>');
					}
					else
					{
						return;
					}
				}
			}

			/// 只跳过一个注释 / 处理指令（元素内容循环里用，不吞文本空白）
			void SkipOneMisc()
			{
				if (static_cast<size_t>(end - p) >= 2 && p[0] == L'<' && p[1] == L'?')
				{
					AdvancePast(L"?>");
				}
				else if (static_cast<size_t>(end - p) >= 4 && p[0] == L'<' && p[1] == L'!'
						 && p[2] == L'-' && p[3] == L'-')
				{
					AdvancePast(L"-->");
				}
			}

			bool IsMiscStart() const
			{
				if (static_cast<size_t>(end - p) < 2 || p[0] != L'<')
				{
					return false;
				}
				return p[1] == L'?' || (p[1] == L'!');
			}

			std::wstring ParseName()
			{
				if (p == end || !IsNameStart(*p))
				{
					Fail(L"预期元素或属性名");
				}
				std::wstring out;
				while (p != end && IsNameChar(*p))
				{
					out.push_back(*p);
					Advance();
				}
				return out;
			}

			std::wstring ParseEntity()
			{
				Advance(); // '&'
				if (Match(L'#'))
				{
					const bool hex = Match(L'x');
					int value = 0;
					int digits = 0;
					while (p != end && *p != L';')
					{
						const wchar_t c = *p;
						int d = -1;
						if (c >= L'0' && c <= L'9') d = static_cast<int>(c - L'0');
						else if (hex && c >= L'a' && c <= L'f') d = 10 + static_cast<int>(c - L'a');
						else if (hex && c >= L'A' && c <= L'F') d = 10 + static_cast<int>(c - L'A');
						if (d < 0)
						{
							Fail(L"字符引用里的非法数字");
						}
						value = value * (hex ? 16 : 10) + d;
						++digits;
						Advance();
					}
					if (!Match(L';') || digits == 0 || digits > 8 || value > 0x10FFFF)
					{
						Fail(L"字符引用不合法");
					}
					if (value >= 0x10000)
					{
						// UCS-4 → UTF-16 代理对
						value -= 0x10000;
						std::wstring s;
						s.push_back(static_cast<wchar_t>(0xD800 + (value >> 10)));
						s.push_back(static_cast<wchar_t>(0xDC00 + (value & 0x3FF)));
						return s;
					}
					return std::wstring(1, static_cast<wchar_t>(value));
				}

				constexpr std::wstring_view named[]{ L"amp;", L"lt;", L"gt;", L"quot;", L"apos;" };
				constexpr std::wstring_view chars[]{ L"&", L"<", L">", L"\"", L"'" };
				for (size_t i = 0; i < std::size(named); ++i)
				{
					if (static_cast<size_t>(end - p) >= named[i].size()
						&& std::wstring_view(p, named[i].size()) == named[i])
					{
						for (size_t k = 0; k < named[i].size(); ++k)
						{
							Advance();
						}
						Match(L';');
						return std::wstring(chars[i]);
					}
				}
				Fail(L"未知实体");
			}

			void ParseText(std::wstring &out)
			{
				while (p != end && *p != L'<')
				{
					if (*p == L'&')
					{
						out += ParseEntity();
					}
					else
					{
						out.push_back(*p);
						Advance();
					}
				}
			}

			std::wstring ParseAttrValue()
			{
				if (p == end || (*p != L'"' && *p != L'\''))
				{
					Fail(L"属性值需要引号");
				}
				const wchar_t quote = *p;
				Advance();
				std::wstring out;
				while (p != end && *p != quote)
				{
					if (*p == L'&')
					{
						out += ParseEntity();
					}
					else if (*p == L'<')
					{
						Fail(L"属性值里不允许 '<'");
					}
					else
					{
						out.push_back(*p);
						Advance();
					}
				}
				if (p == end)
				{
					Fail(L"属性值未闭合");
				}
				Advance(); // 收尾引号
				return out;
			}

			XmlNode ParseElement()
			{
				XmlNode node;
				node.line = line;
				if (!Match(L'<'))
				{
					Fail(L"预期 '<'");
				}
				node.name = ParseName();

				for (;;)
				{
					SkipWs();
					if (p == end)
					{
						Fail(L"元素未闭合");
					}
					if (*p == L'>' || *p == L'/')
					{
						break;
					}
					if (!IsNameStart(*p))
					{
						Fail(L"非法属性名");
					}
					std::wstring attrName = ParseName();
					SkipWs();
					if (!Match(L'='))
					{
						Fail(L"属性 '" + attrName + L"' 缺少 '='");
					}
					std::wstring value = ParseAttrValue();
					for (const auto &existing : node.attrs)
					{
						if (existing.first == attrName)
						{
							Fail(L"属性 '" + attrName + L"' 重复");
						}
					}
					node.attrs.emplace_back(std::move(attrName), std::move(value));
				}

				if (Match(L'/'))
				{
					if (!Match(L'>'))
					{
						Fail(L"自闭合标签需要 '/>'");
					}
					return node;
				}
				if (!Match(L'>'))
				{
					Fail(L"元素未闭合");
				}

				// 元素内容：文本 / 子元素 / 注释交错
				for (;;)
				{
					ParseText(node.text);
					if (p == end)
					{
						Fail(L"元素 " + node.name + L" 未闭合（缺 </" + node.name + L">）");
					}
					// 现在 p 在 '<'
					if (static_cast<size_t>(end - p) >= 2 && p[1] == L'/')
					{
						Advance();
						Advance();
						SkipWs();
						const std::wstring name = ParseName();
						if (name != node.name)
						{
							Fail(L"闭合标签不匹配：</" + name + L"> 应为 </" + node.name + L">");
						}
						SkipWs();
						if (!Match(L'>'))
						{
							Fail(L"闭合标签缺少 '>'");
						}
						return node;
					}
					if (IsMiscStart())
					{
						SkipOneMisc();
						continue;
					}
					node.children.push_back(ParseElement());
				}
			}
		};
	} // namespace

	std::vector<XmlNode> ParseXmlDocument(const std::wstring &source)
	{
		Parser parser{ source.data(), source.data() + source.size() };
		parser.SkipMisc();
		if (parser.AtEnd())
		{
			parser.Fail(L"文档为空");
		}
		std::vector<XmlNode> roots;
		do
		{
			roots.push_back(parser.ParseElement());
			parser.SkipMisc();
		} while (!parser.AtEnd());
		return roots;
	}

	XmlNode ParseXml(const std::wstring &source)
	{
		std::vector<XmlNode> roots = ParseXmlDocument(source);
		if (roots.size() != 1)
		{
			throw ParseError(L"文档只允许一个根元素");
		}
		return std::move(roots.front());
	}
} // namespace gui::markup
