#include "gui/Markup/Markup.h"
#include "gui/Core/Reflection.h"
#include "gui/Theme/Fluent.h"
#include "gui/Core/Panel.h"
#include "gui/Core/Control.h"
#include "gui/Controls/Card.h"
#include "gui/Util/Colors.h"
#include "XmlParser.h"

#include <windows.h>
// windows.h 的 min/max 宏污染防护
#undef min
#undef max

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>

#include <rttr/enumeration.h>
#include <rttr/property.h>
#include <rttr/variant.h>

namespace gui::markup
{
	//====================================================================
	// MarkupError
	//====================================================================

	MarkupError::MarkupError(std::wstring message)
		: std::runtime_error("markup error"), m_message(std::move(message))
	{
	}

	//====================================================================
	// Fluent 资源表
	//====================================================================

	ResourceMap FluentResources()
	{
		ResourceMap map;
		auto color = [&map](const wchar_t *name, Color c)
		{ map[name] = ResourceValue{ std::in_place_type<Color>, c }; };

		color(L"Transparent", fluent::Transparent);
		color(L"TextFillColorPrimary", fluent::TextFillColorPrimary);
		color(L"TextFillColorSecondary", fluent::TextFillColorSecondary);
		color(L"TextFillColorTertiary", fluent::TextFillColorTertiary);
		color(L"TextFillColorDisabled", fluent::TextFillColorDisabled);
		color(L"ControlFillColorDefault", fluent::ControlFillColorDefault);
		color(L"ControlFillColorSecondary", fluent::ControlFillColorSecondary);
		color(L"ControlFillColorDisabled", fluent::ControlFillColorDisabled);
		color(L"ControlStrokeColorDefault", fluent::ControlStrokeColorDefault);
		color(L"ControlStrokeColorSecondary", fluent::ControlStrokeColorSecondary);
		color(L"ControlStrongStrokeColorDefault", fluent::ControlStrongStrokeColorDefault);
		color(L"ControlStrongStrokeColorDisabled", fluent::ControlStrongStrokeColorDisabled);
		color(L"AccentFillColorDefault", fluent::AccentFillColorDefault);
		color(L"AccentFillColorSecondary", fluent::AccentFillColorSecondary);
		color(L"AccentFillColorTertiary", fluent::AccentFillColorTertiary);
		color(L"AccentFillColorDisabled", fluent::AccentFillColorDisabled);
		color(L"TextOnAccentFillColorPrimary", fluent::TextOnAccentFillColorPrimary);
		color(L"TextOnAccentFillColorSecondary", fluent::TextOnAccentFillColorSecondary);
		return map;
	}

	//====================================================================
	// 工具
	//====================================================================

	namespace
	{
		std::string ToUtf8(const std::wstring &text)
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

		std::wstring Trim(const std::wstring &text)
		{
			const auto isWs = [](wchar_t c)
			{ return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; };
			const auto begin = std::find_if_not(text.begin(), text.end(), isWs);
			const auto endIt = std::find_if_not(text.rbegin(), text.rend(), isWs).base();
			return begin >= endIt ? std::wstring{} : std::wstring(begin, endIt);
		}

		std::wstring Where(const std::wstring &source, int line)
		{
			return source + L":" + std::to_wstring(line) + L"：";
		}

		//================================================================
		// 颜色解析
		//================================================================

		bool IsHexColor(const std::wstring &text)
		{
			size_t i = 0;
			if (!text.empty() && text[0] == L'#') i = 1;
			const size_t digits = text.size() - i;
			if (digits != 3 && digits != 4 && digits != 6 && digits != 8) return false;
			for (; i < text.size(); ++i)
			{
				const wchar_t c = text[i];
				if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F')))
				{
					return false;
				}
			}
			return true;
		}

		//================================================================
		// 资源引用：{ThemeResource X} / {StaticResource X}
		//================================================================

		bool TryResolveResource(const std::wstring &raw, const ResourceMap &resources,
								ResourceValue &out)
		{
			if (raw.size() < 2 || raw.front() != L'{' || raw.back() != L'}')
			{
				return false;
			}
			const std::wstring inner = Trim(raw.substr(1, raw.size() - 2));
			const size_t space = inner.find_first_of(L" \t");
			if (space == std::wstring::npos)
			{
				return false; // 没有 kind 前缀，交回普通转换报错
			}
			const std::wstring kind = inner.substr(0, space);
			const std::wstring name = Trim(inner.substr(space + 1));
			if (kind != L"ThemeResource" && kind != L"StaticResource")
			{
				return false;
			}
			if (const auto it = resources.find(name); it != resources.end())
			{
				out = it->second;
				return true;
			}
			throw MarkupError(L"资源 '" + name + L"' 不存在（引用：" + raw + L"）");
		}

		//================================================================
		// 值转换：按 std::type_info 分发到封闭类型集合。
		// 失败路径抛 MarkupError（带 source:line）。
		//================================================================

		std::optional<float> ParseFloat(const std::wstring &text)
		{
			try
			{
				size_t used = 0;
				const float v = std::stof(text, &used);
				if (used != text.size()) return std::nullopt;
				return v;
			}
			catch (...)
			{
				return std::nullopt;
			}
		}

		/// "10" / "10,5"（左右/上下）/ "10,5,8,2"（左,上,右,下）→ 四个浮点
		std::optional<std::array<float, 4>> ParseBoxValues(const std::wstring &text)
		{
			std::array<float, 4> out{};
			size_t index = 0;
			size_t pos = 0;
			while (pos < text.size() && index < 4)
			{
				const size_t comma = text.find(L',', pos);
				const std::wstring part = Trim(text.substr(pos,
					comma == std::wstring::npos ? std::wstring::npos : comma - pos));
				if (part.empty()) return std::nullopt;
				try
				{
					out[index++] = std::stof(part);
				}
				catch (...)
				{
					return std::nullopt;
				}
				if (comma == std::wstring::npos) break;
				pos = comma + 1;
			}
			if (pos < text.size() && text.find(L',', pos) != std::wstring::npos)
			{
				return std::nullopt; // 多于 4 段
			}
			// 1 个 = 四边；2 个 = 左右 / 上下；4 个 = 左,上,右,下（3 个非法）
			if (index == 3) return std::nullopt;
			if (index == 1)
			{
				out[3] = out[2] = out[1] = out[0];
			}
			else if (index == 2)
			{
				out[2] = out[0];
				out[3] = out[1];
			}
			return out;
		}

		//================================================================
		// 属性值：文本 / 资源 → rttr variant
		// 目标类型由 rttr 属性给出（注册见 src/Core/Reflection.cpp），
		// 这里只负责把标记里的字符串变成对应类型的值。
		//================================================================

		rttr::variant ValueToVariant(const rttr::type &target, const std::wstring &text,
									 const std::wstring &source, int line)
		{
			if (target == rttr::type::get<std::wstring>())
			{
				return text;
			}
			if (target == rttr::type::get<std::string>())
			{
				return ToUtf8(text);
			}
			if (target == rttr::type::get<float>())
			{
				if (const auto v = ParseFloat(text)) return *v;
			}
			if (target == rttr::type::get<double>())
			{
				if (const auto v = ParseFloat(text)) return static_cast<double>(*v);
			}
			if (target == rttr::type::get<int>())
			{
				if (const auto v = ParseFloat(text)) return static_cast<int>(*v);
			}
			if (target == rttr::type::get<bool>())
			{
				if (text == L"true" || text == L"1") return true;
				if (text == L"false" || text == L"0") return false;
			}
			if (target == rttr::type::get<Color>())
			{
				if (IsHexColor(text)) return Colors::FromHex(text);
			}
			if (target == rttr::type::get<DimensionValue>())
			{
				if (text == L"auto" || text == L"Auto")
				{
					return DimensionValue::Auto();
				}
				std::wstring number = text;
				const bool percent = !number.empty() && number.back() == L'%';
				if (percent) number.pop_back();
				if (const auto v = ParseFloat(number))
				{
					return percent ? DimensionValue::Percent(*v) : DimensionValue::Point(*v);
				}
			}
			if (target == rttr::type::get<LengthThickness>())
			{
				if (const auto box = ParseBoxValues(text))
				{
					return LengthThickness{
						LengthValue::Point((*box)[0]), LengthValue::Point((*box)[1]),
						LengthValue::Point((*box)[2]), LengthValue::Point((*box)[3]) };
				}
			}
			if (target == rttr::type::get<DimensionThickness>())
			{
				if (const auto box = ParseBoxValues(text))
				{
					return DimensionThickness{
						DimensionValue::Point((*box)[0]), DimensionValue::Point((*box)[1]),
						DimensionValue::Point((*box)[2]), DimensionValue::Point((*box)[3]) };
				}
			}
			// 枚举：rttr 名字表（src/Core/Reflection.cpp 注册）
			if (target.is_enumeration())
			{
				if (rttr::variant value = target.get_enumeration().name_to_value(ToUtf8(text));
					value.is_valid())
				{
					return value;
				}
			}
			throw MarkupError(Where(source, line) + L"属性值 '" + text + L"' 不能转换成目标类型");
		}

		rttr::variant ResourceToVariant(const ResourceValue &resource, const rttr::type &target,
										const std::wstring &source, int line)
		{
			if (std::holds_alternative<std::wstring>(resource))
			{
				const std::wstring &text = std::get<std::wstring>(resource);
				if (target == rttr::type::get<std::wstring>()) return text;
				if (target == rttr::type::get<std::string>()) return ToUtf8(text);
			}
			if (std::holds_alternative<float>(resource))
			{
				const float value = std::get<float>(resource);
				if (target == rttr::type::get<float>()) return value;
				if (target == rttr::type::get<double>()) return static_cast<double>(value);
				if (target == rttr::type::get<int>()) return static_cast<int>(value);
			}
			if (std::holds_alternative<Color>(resource))
			{
				const Color &color = std::get<Color>(resource);
				if (target == rttr::type::get<Color>()) return color;
				if (target == rttr::type::get<std::wstring>()) return Colors::ToHex(color);
				if (target == rttr::type::get<std::string>()) return ToUtf8(Colors::ToHex(color));
			}
			throw MarkupError(Where(source, line) + L"资源值类型与属性目标类型不匹配");
		}

		//================================================================
		// 属性应用：rttr 属性 → 样式三件套
		//================================================================

		void ApplyAttribute(Control &control, const rttr::type &elementType,
							const std::wstring &name, const std::wstring &raw,
							const ResourceMap &resources, const std::wstring &source, int line)
		{
			ResourceValue resource;
			const bool isResource = [&]
			{
				try
				{
					return TryResolveResource(raw, resources, resource);
				}
				catch (const MarkupError &e)
				{
					throw MarkupError(Where(source, line) + e.Message());
				}
			}();

			const auto resolveVariant = [&](const rttr::type &target) -> rttr::variant
			{
				return isResource ? ResourceToVariant(resource, target, source, line)
								  : ValueToVariant(target, raw, source, line);
			};

			// 1) rttr 属性：依赖属性与控件专属属性统一按名查找
			//    （注册见 src/Core/Reflection.cpp，派生类继承基类的属性表）
			if (const rttr::property prop = elementType.get_property(ToUtf8(name)); prop.is_valid())
			{
				Control *instance = &control;
				if (!prop.set_value(instance, resolveVariant(prop.get_type())))
				{
					throw MarkupError(Where(source, line) + L"属性 '" + name + L"' 写入失败");
				}
				return;
			}

			// 2) 样式属性：Background / BorderColor / Opacity 走 ControlStyle（normal 态）。
			//    这三者不是属性 —— 四态解析由 Control 自己管理。
			if (name == L"Background" || name == L"BorderColor" || name == L"Opacity")
			{
				auto style = control.Style();
				if (name == L"Opacity")
				{
					style.normal.Opacity(resolveVariant(rttr::type::get<float>()).get_value<float>());
				}
				else if (name == L"BorderColor")
				{
					style.normal.BorderColor(resolveVariant(rttr::type::get<Color>()).get_value<Color>());
				}
				else
				{
					style.normal.Background(resolveVariant(rttr::type::get<Color>()).get_value<Color>());
				}
				control.Style(std::move(style));
				return;
			}

			throw MarkupError(Where(source, line) + L"元素不支持属性 '" + name + L"'");
		}

		//================================================================
		// inflate
		//================================================================

		std::shared_ptr<Control> Inflate(const XmlNode &node, const ResourceMap &resources,
										 std::unordered_map<std::wstring, Control *> &names,
										 const std::wstring &source)
		{
			const ControlEntry *entry = FindControl(node.name);
			if (!entry)
			{
				throw MarkupError(Where(source, node.line) + L"未知元素 '" + node.name + L"'");
			}
			std::shared_ptr<Control> control = entry->factory();
			if (!control)
			{
				throw MarkupError(Where(source, node.line) + L"元素 '" + node.name + L"' 实例化失败");
			}

			// 属性
			for (const auto &[attrName, attrValue] : node.attrs)
			{
				// Name 既是标记里的名字（供 Find 取句柄），也写进 Control::Name
				// （调试窗口显示用）
				if (attrName == L"Name")
				{
					control->Name(attrValue);
					names[attrValue] = control.get();
					continue;
				}
				ApplyAttribute(*control, entry->type, attrName, attrValue,
							   resources, source, node.line);
			}

			// 文本内容 → 统一走 Text 属性（TextBlock / TextBox / Button 有，其它报错）
			const std::wstring text = Trim(node.text);
			if (!text.empty())
			{
				ApplyAttribute(*control, entry->type, L"Text", text,
							   resources, source, node.line);
			}

			// 子元素：Panel 多子项 / Card 单内容 / 其余报错
			if (!node.children.empty())
			{
				if (auto *panel = dynamic_cast<Panel *>(control.get()))
				{
					for (const XmlNode &child : node.children)
					{
						panel->AddChild(Inflate(child, resources, names, source));
					}
				}
				else if (auto *card = dynamic_cast<Card *>(control.get()))
				{
					if (node.children.size() > 1)
					{
						throw MarkupError(Where(source, node.line)
										  + L"Card 只允许一个内容子元素");
					}
					card->Content(Inflate(node.children.front(), resources, names, source));
				}
				else
				{
					throw MarkupError(Where(source, node.line)
									  + L"元素 '" + node.name + L"' 不支持子元素");
				}
			}

			return control;
		}

		//================================================================
		// 文件读取与编码
		//================================================================

		std::wstring ReadTextFile(const std::wstring &path)
		{
			std::ifstream file(path, std::ios::binary);
			if (!file)
			{
				throw MarkupError(L"无法打开文件：" + path);
			}
			std::ostringstream bytes;
			bytes << file.rdbuf();
			const std::string raw = bytes.str();

			// BOM 识别
			const char *data = raw.data();
			const size_t size = raw.size();
			size_t offset = 0;
			bool isUtf16 = false;
			if (size >= 3 && static_cast<unsigned char>(data[0]) == 0xEF
				&& static_cast<unsigned char>(data[1]) == 0xBB
				&& static_cast<unsigned char>(data[2]) == 0xBF)
			{
				offset = 3; // UTF-8 BOM
			}
			else if (size >= 2 && static_cast<unsigned char>(data[0]) == 0xFF
					 && static_cast<unsigned char>(data[1]) == 0xFE)
			{
				offset = 2;
				isUtf16 = true;
			}

			if (isUtf16)
			{
				const size_t wchars = (size - offset) / 2;
				return std::wstring(reinterpret_cast<const wchar_t *>(data + offset), wchars);
			}
			if (offset >= size)
			{
				return {};
			}
			const int len = ::MultiByteToWideChar(CP_UTF8, 0, data + offset,
												  static_cast<int>(size - offset),
												  nullptr, 0);
			std::wstring text(static_cast<size_t>(len), L'\0');
			::MultiByteToWideChar(CP_UTF8, 0, data + offset,
								  static_cast<int>(size - offset), text.data(), len);
			return text;
		}
	} // namespace

	//====================================================================
	// 公开 API
	//====================================================================

	Control *Document::Find(std::wstring_view name) const
	{
		if (const auto it = names.find(std::wstring(name)); it != names.end())
		{
			return it->second;
		}
		return nullptr;
	}

	bool Document::TryFind(const std::wstring &name, Control *&out) const
	{
		out = Find(name);
		return out != nullptr;
	}

	Document Load(const std::wstring &xml, const std::wstring &sourceName,
				  const ResourceMap &extraResources)
	{
		// 默认资源表 = Fluent 令牌，再并入调用方覆盖
		ResourceMap resources = FluentResources();
		for (const auto &[name, value] : extraResources)
		{
			resources[name] = value;
		}

		XmlNode root;
		try
		{
			root = ParseXml(xml);
		}
		catch (const ParseError &e)
		{
			throw MarkupError(sourceName + L"：" + e.Message());
		}

		std::unordered_map<std::wstring, Control *> names;
		Document document;
		document.root = Inflate(root, resources, names, sourceName);
		document.names = std::move(names);
		return document;
	}

	Document LoadFile(const std::wstring &path, const ResourceMap &extraResources)
	{
		const std::wstring xml = ReadTextFile(path);
		return Load(xml, path, extraResources);
	}
} // namespace gui::markup
