#include "gui/Markup/Markup.h"
#include "gui/Core/Reflection.h"
#include "gui/Theme/Fluent.h"
#include "gui/Theme/ThemeResources.h"
#include "gui/Core/Panel.h"
#include "gui/Core/Control.h"
#include "gui/Controls/Card.h"
#include "gui/Util/Colors.h"
#include "XmlParser.h"
#include "ResourceParser.h"

#include <windows.h>
// windows.h 的 min/max 宏污染防护
#undef min
#undef max

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#include <typeinfo>
#include <vector>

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

	/// 解析期可用的两张资源表：
	///   statics：{StaticResource} 专用，来自 Fluent 全局 Resources、调用方覆盖与控件 Resources
	///   themes：{ThemeResource} 专用，来自编译期 Fluent 令牌、全局与控件 ThemeDictionaries
	struct ResourceSet
	{
		ResourceMap statics;
		ResourceMap themes;
	};

	ResourceMap FluentResources()
	{
		// 遍历 GUI_FLUENT_COLOR_LIST 的完整令牌表：新增令牌自动可被 {ThemeResource X} 引用，
		// 不再需要在这张表里手工补名字。
		ResourceMap map;
		for (const fluent::FluentColorEntry &entry : fluent::FluentColorTable())
		{
			map[entry.name] = ResourceValue{ std::in_place_type<Color>, *entry.value };
		}
		for (const fluent::FluentMetricEntry &entry : fluent::FluentMetricTable())
		{
			if (entry.kind == fluent::FluentMetricKind::Length)
			{
				map[entry.name] = *static_cast<float *>(entry.value);
			}
			else
			{
				map[entry.name] = *static_cast<Thickness *>(entry.value);
			}
		}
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

		bool TryResolveResource(const std::wstring &raw, const ResourceSet &resources,
								ResourceValue &out, std::wstring &key, bool &isTheme)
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
			key = Trim(inner.substr(space + 1));
			if (kind != L"ThemeResource" && kind != L"StaticResource")
			{
				return false;
			}
			isTheme = kind == L"ThemeResource";
			const ResourceMap &table = isTheme ? resources.themes : resources.statics;
			if (const auto it = table.find(key); it != table.end())
			{
				out = it->second;
				return true;
			}
			throw MarkupError(isTheme
				? L"主题资源 '" + key + L"' 不存在：{ThemeResource} 只能引用 Fluent 令牌或 <ThemeDictionaries> 里的资源"
				: L"静态资源 '" + key + L"' 不存在：{StaticResource} 只能引用 <Resources> 里的资源");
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

		/// 逗号分隔的 1 / 2 / 4 段 → 固定 4 段：1 = 四边；2 = 左右, 上下；4 = 左,上,右,下
		std::optional<std::array<std::wstring, 4>> SplitBoxComponents(const std::wstring &text)
		{
			std::array<std::wstring, 4> out{};
			size_t index = 0;
			size_t pos = 0;
			for (;;)
			{
				const size_t comma = text.find(L',', pos);
				const std::wstring part = Trim(text.substr(pos,
					comma == std::wstring::npos ? std::wstring::npos : comma - pos));
				if (part.empty() || index >= 4) return std::nullopt;
				out[index++] = part;
				if (comma == std::wstring::npos) break;
				pos = comma + 1;
			}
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

		/// "10" 或 "10%" → LengthValue；百分比限定在 0..100
		std::optional<LengthValue> ParseLengthComponent(const std::wstring &text)
		{
			std::wstring number = Trim(text);
			const bool percent = !number.empty() && number.back() == L'%';
			if (percent) number.pop_back();
			const auto value = ParseFloat(number);
			if (!value) return std::nullopt;
			if (!percent) return LengthValue::Point(*value);
			if (*value < 0.0f || *value > 100.0f) return std::nullopt;
			return LengthValue::Percent(*value);
		}

		/// "10" / "10%" / "auto" → DimensionValue
		std::optional<DimensionValue> ParseDimensionComponent(const std::wstring &text)
		{
			const std::wstring trimmed = Trim(text);
			if (trimmed == L"auto" || trimmed == L"Auto") return DimensionValue::Auto();
			const auto value = ParseLengthComponent(trimmed);
			if (!value) return std::nullopt;
			return DimensionValue{ *value };
		}

		/// "10" / "10,5"（左右/上下）/ "10,5,8,2"（左,上,右,下）→ 四个浮点
		std::optional<std::array<float, 4>> ParseBoxValues(const std::wstring &text)
		{
			const auto parts = SplitBoxComponents(text);
			if (!parts) return std::nullopt;
			std::array<float, 4> out{};
			for (size_t i = 0; i < out.size(); ++i)
			{
				const auto value = ParseFloat((*parts)[i]);
				if (!value) return std::nullopt;
				out[i] = *value;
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

		//================================================================
		// 属性应用：rttr 属性 → 样式三件套
		//================================================================

		void ApplyAttribute(Control &control, const rttr::type &elementType,
							const std::wstring &name, const std::wstring &raw,
							const ResourceSet &resources, const std::wstring &source, int line)
		{
			ResourceValue resource;
			std::wstring resourceKey;
			bool isThemeResource = false;
			const bool isResource = [&]
			{
				try
				{
					return TryResolveResource(raw, resources, resource, resourceKey, isThemeResource);
				}
				catch (const MarkupError &e)
				{
					throw MarkupError(Where(source, line) + e.Message());
				}
			}();

			const auto updateBinding = [&](ThemeResourceTarget target)
			{
				if (isResource && isThemeResource)
				{
					control.SetThemeBinding(name, resourceKey, target);
				}
				else
				{
					// 字面值与 StaticResource 都是一次性写入，清掉旧的动态绑定。
					control.ClearThemeBinding(name);
				}
			};

			// 1) rttr 属性：依赖属性与控件专属属性统一按名查找。
			if (const rttr::property prop = elementType.get_property(ToUtf8(name)); prop.is_valid())
			{
				if (isResource)
				{
					if (!control.ApplyResourceValue(name, ThemeResourceTarget::Property, resource))
					{
						throw MarkupError(Where(source, line) + L"资源值类型与属性目标类型不匹配");
					}
				}
				else
				{
					Control *instance = &control;
					if (!prop.set_value(instance, ValueToVariant(prop.get_type(), raw, source, line)))
					{
						throw MarkupError(Where(source, line) + L"属性 '" + name + L"' 写入失败");
					}
				}
				updateBinding(ThemeResourceTarget::Property);
				return;
			}

			// 2) 样式三件套写入 Normal 态本地值。
			if (name == L"Background" || name == L"BorderColor" || name == L"Opacity")
			{
				const ThemeResourceTarget target = name == L"Background" ? ThemeResourceTarget::Background
					: name == L"BorderColor" ? ThemeResourceTarget::BorderColor : ThemeResourceTarget::Opacity;
				if (isResource)
				{
					if (!control.ApplyResourceValue(name, target, resource))
					{
						throw MarkupError(Where(source, line) + L"资源值类型与属性目标类型不匹配");
					}
				}
				else if (name == L"Opacity")
				{
					control.Opacity(PseudoClass::None,
						ValueToVariant(rttr::type::get<float>(), raw, source, line).get_value<float>());
				}
				else
				{
					const Color color = ValueToVariant(
						rttr::type::get<Color>(), raw, source, line).get_value<Color>();
					if (name == L"BorderColor") control.BorderColor(PseudoClass::None, color);
					else control.Background(PseudoClass::None, color);
				}
				updateBinding(target);
				return;
			}

			throw MarkupError(Where(source, line) + L"元素不支持属性 '" + name + L"'");
		}

		//================================================================
		// inflate
		//================================================================

		bool IsResourceDeclaration(const XmlNode &node)
		{
			return node.name == L"Resources" || node.name == L"ThemeDictionaries";
		}

		std::vector<const XmlNode *> LayoutChildren(const XmlNode &node)
		{
			std::vector<const XmlNode *> children;
			for (const XmlNode &child : node.children)
			{
				if (!IsResourceDeclaration(child)) children.push_back(&child);
			}
			return children;
		}

		void ConfigureResources(Control &control, const XmlNode &node,
								const ResourceMap &inheritedStatics, const ResourceMap &extraResources,
								const std::wstring &source);
		ResourceSet ScopeFor(const Control &control, const ResourceSet &inherited);

		std::shared_ptr<Control> Inflate(const XmlNode &node, const ResourceSet &resources,
										 std::unordered_map<std::wstring, Control *> &names,
										 const std::wstring &source,
										 const ResourceMap &extraResources = {})
		{
			const rttr::type elementType = FindElementType(node.name);
			if (!elementType.is_valid())
			{
				throw MarkupError(Where(source, node.line) + L"未知元素 '" + node.name + L"'");
			}
			std::shared_ptr<Control> control = CreateElement(node.name);
			if (!control)
			{
				throw MarkupError(Where(source, node.line) + L"元素 '" + node.name + L"' 实例化失败");
			}

			// 资源必须先于属性解析：控件可以引用自己或任一祖先声明的资源。
			ConfigureResources(*control, node, resources.statics, extraResources, source);
			const ResourceSet scoped = ScopeFor(*control, resources);

			for (const auto &[attrName, attrValue] : node.attrs)
			{
				if (attrName == L"Name")
				{
					control->Name(attrValue);
					names[attrValue] = control.get();
					continue;
				}
				ApplyAttribute(*control, elementType, attrName, attrValue,
							   scoped, source, node.line);
			}

			const std::wstring text = Trim(node.text);
			if (!text.empty())
			{
				ApplyAttribute(*control, elementType, L"Text", text,
							   scoped, source, node.line);
			}

			const std::vector<const XmlNode *> children = LayoutChildren(node);
			if (!children.empty())
			{
				if (auto *panel = dynamic_cast<Panel *>(control.get()))
				{
					for (const XmlNode *child : children)
					{
						panel->AddChild(Inflate(*child, scoped, names, source));
					}
				}
				else if (auto *card = dynamic_cast<Card *>(control.get()))
				{
					if (children.size() > 1)
					{
						throw MarkupError(Where(source, node.line) + L"Card 只允许一个内容子元素");
					}
					card->Content(Inflate(*children.front(), scoped, names, source));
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
		// 热重载：把新解析的 XML 就地刷到已有控件上
		//================================================================

		// 定义在文件末尾的读取函数：这里先声明，ReloadOne 要用
		std::wstring ReadTextFile(const std::wstring &path);

		/// 登记表项：文档根控件（弱引用）+ 来源文件 + 加载时的额外资源
		/// + 上一次解析出的节点树（用来只刷新文件里真正改动过的属性，
		///   这样运行时写进控件的文案 / 状态不会被冲掉）
		struct Tracked
		{
			std::wstring path;
			ResourceMap resources;
			std::weak_ptr<Control> root;
			XmlNode previous;
			bool hasBaseline = false;
		};

		std::vector<Tracked> &TrackedDocuments()
		{
			static std::vector<Tracked> tracked;
			return tracked;
		}

		void PruneExpired()
		{
			auto &tracked = TrackedDocuments();
			std::erase_if(tracked, [](const Tracked &entry) { return entry.root.expired(); });
		}

		/// 元素名对应的控件动态类型：用来把已有控件与 XML 元素对上。
		/// 元素名对应的控件动态类型（用于把已有控件与 XML 元素对上，typeid 比较）。
		/// 类型必须一致才敢写属性 —— rttr 的 set_value 会按属性声明类转换实例指针。
		const std::type_info &ElementTypeInfo(const std::wstring &name)
		{
			static std::unordered_map<std::wstring, const std::type_info *> cache;
			if (const auto it = cache.find(name); it != cache.end())
			{
				return *it->second;
			}
			const std::shared_ptr<Control> probe = CreateElement(name);
			if (!probe)
			{
				return typeid(void);
			}
			const std::type_info *info = &typeid(*probe);
			cache[name] = info;
			return *info;
		}

		/// 在已有子控件里找出与 XML 子元素对应的那个：
		///   1) 元素带 Name → 按名字找，且动态类型一致；
		///   2) 不带 Name → 同下标 + 同类型（代码插入的自绘控件类型不同，不会被误配）。
		/// live 必须是快照：Children() 返回的视图缓存会被 AddChild 重建，span 会悬垂。
		Control *FindMatchingChild(const std::vector<Control *> &live, const XmlNode &node, size_t index)
		{
			for (const auto &[attrName, attrValue] : node.attrs)
			{
				if (attrName != L"Name") continue;
				for (Control *child : live)
				{
					if (child && child->Name() == attrValue && typeid(*child) == ElementTypeInfo(node.name))
					{
						return child;
					}
				}
				return nullptr;
			}
			if (index < live.size() && live[index] && typeid(*live[index]) == ElementTypeInfo(node.name))
			{
				return live[index];
			}
			return nullptr;
		}

		/// 按 Name 在整棵子树里找（含代码把标记元素挪到别的父级的情况，
		/// 例如示例把 Stage / Queue 摘进自建的分栏容器）。找不到返回 nullptr。
		Control *FindByNameDeep(Control &parent, const std::wstring &name,
								const std::type_info &type)
		{
			auto *cc = dynamic_cast<ContentControl *>(&parent);
			if (!cc)
			{
				return nullptr;
			}
			for (Control *child : cc->Children())
			{
				if (!child)
				{
					continue;
				}
				if (child->Name() == name && typeid(*child) == type)
				{
					return child;
				}
				if (Control *found = FindByNameDeep(*child, name, type))
				{
					return found;
				}
			}
			return nullptr;
		}

		/// 在上一版节点树里找与本节点对应的那个（属性对比用）：
		/// 有 Name 按名字，没有则按同下标 + 同元素名。找不到返回 nullptr（= 全新节点）
		const XmlNode *FindPreviousNode(const XmlNode &previous, const XmlNode &node, size_t index)
		{
			const auto nameOf = [](const XmlNode &n) -> const std::wstring *
			{
				for (const auto &[attrName, attrValue] : n.attrs)
				{
					if (attrName == L"Name") return &attrValue;
				}
				return nullptr;
			};
			const std::vector<const XmlNode *> previousChildren = LayoutChildren(previous);
			if (const std::wstring *name = nameOf(node))
			{
				for (const XmlNode *candidate : previousChildren)
				{
					if (const std::wstring *other = nameOf(*candidate);
						other && *other == *name && candidate->name == node.name)
					{
						return candidate;
					}
				}
				return nullptr;
			}
			if (index < previousChildren.size() && previousChildren[index]->name == node.name)
			{
				return previousChildren[index];
			}
			return nullptr;
		}

		/// 该属性在上一版里是否原样存在（= 文件没改，不刷新，保住运行时写入的值）
		bool AttributeUnchanged(const XmlNode *previous, const std::wstring &name,
								const std::wstring &value)
		{
			if (!previous) return false;
			for (const auto &[attrName, attrValue] : previous->attrs)
			{
				if (attrName == name)
				{
					return attrValue == value;
				}
			}
			return false;
		}

		/// 文件里删掉的属性：恢复默认值（默认值从同类型的新控件上读，标记语言不另维护一份）
		void ResetAttribute(Control &live, const std::wstring &elementName, const rttr::type &elementType,
							const std::wstring &name, ReloadReport &report)
		{
			live.ClearThemeBinding(name);
			if (const rttr::property prop = elementType.get_property(ToUtf8(name)); prop.is_valid())
			{
				const std::shared_ptr<Control> probe = CreateElement(elementName);
				if (!probe)
				{
					return;
				}
				Control *instance = &live;
				if (!prop.set_value(instance, prop.get_value(rttr::instance(*probe))))
				{
					if (report.error.empty())
					{
						report.error = L"属性 '" + name + L"' 恢复默认值失败";
					}
				}
				return;
			}
			// 样式三件套不是属性：清掉 normal 态上的本地值，回到控件默认外观
			if (name == L"Background" || name == L"BorderColor" || name == L"Opacity")
			{
				if (name == L"Opacity")
				{
					live.ClearOpacity(PseudoClass::None);
				}
				else if (name == L"BorderColor")
				{
					live.ClearBorderColor(PseudoClass::None);
				}
				else
				{
					live.ClearBackground(PseudoClass::None);
				}
			}
		}

		/// 校验节点树：元素名、属性名与资源声明都必须认识。
		/// 根节点必须直接是布局控件，资源声明只能位于控件内部。
		XmlNode ValidateLayoutRoot(XmlNode root, const std::wstring &sourceName);
		void ParseResourceDeclarations(const XmlNode &node, ResourceMap &resources,
			ThemeDictionaryMap &themes, const std::wstring &sourceName,
			const ResourceMap &inheritedStatics, const ResourceMap &extraResources);

		void ValidateNode(const XmlNode &node, const std::wstring &source,
			const ResourceMap &inheritedStatics, const ResourceMap &extraResources = {})
		{
			ResourceMap resources;
			ThemeDictionaryMap themes;
			ParseResourceDeclarations(node, resources, themes, source, inheritedStatics, extraResources);
			ResourceMap scopedStatics = inheritedStatics;
			for (const auto &[name, value] : resources) scopedStatics[name] = value;

			const rttr::type elementType = FindElementType(node.name);
			if (!elementType.is_valid())
			{
				throw MarkupError(Where(source, node.line) + L"未知元素 '" + node.name + L"'");
			}
			for (const auto &[attrName, attrValue] : node.attrs)
			{
				if (attrName == L"Name")
				{
					continue;
				}
				const bool known = elementType.get_property(ToUtf8(attrName)).is_valid()
					|| attrName == L"Background" || attrName == L"BorderColor"
					|| attrName == L"Opacity";
				if (!known)
				{
					throw MarkupError(Where(source, node.line) + L"元素不支持属性 '" + attrName + L"'");
				}
			}
			for (const XmlNode &child : node.children)
			{
				if (!IsResourceDeclaration(child)) ValidateNode(child, source, scopedStatics);
			}
		}

		/// 递归对账：刷新控件属性 / 文本，并按 Name 把子元素一一对上。
		/// previous 是同一节点在上一版文件里的样子：改值 / 新增属性写回，删掉的属性恢复
		/// 默认值 —— 运行时写进控件、文件里没碰的值不会被冲掉。previous 为 nullptr
		/// 表示没有基线，此时刷新元素里写到的全部内容。
		/// 文件里新增的元素不补建（只计数），根元素类型对不上时返回 false。
		bool Reconcile(Control &live, const XmlNode &node, const XmlNode *previous,
					   const ResourceSet &resources, const std::wstring &source,
					   ReloadReport &report, const ResourceMap &extraResources = {})
		{
			const rttr::type elementType = FindElementType(node.name);
			if (!elementType.is_valid() || typeid(live) != ElementTypeInfo(node.name))
			{
				return false;
			}

			ResourceSet scoped = resources;
			try
			{
				ConfigureResources(live, node, resources.statics, extraResources, source);
				scoped = ScopeFor(live, resources);
				for (const auto &[attrName, attrValue] : node.attrs)
				{
					// Name 同时写进 Control::Name（调试窗口与后续对账都靠它）
					if (attrName == L"Name")
					{
						live.Name(attrValue);
						continue;
					}
					const bool resourceReference =
						attrValue.find(L"{ThemeResource") != std::wstring::npos
						|| attrValue.find(L"{StaticResource") != std::wstring::npos;
					// 字典内容可能改了，所以资源引用即使文本没变也要重新求值。
					if (!resourceReference && AttributeUnchanged(previous, attrName, attrValue))
					{
						continue;
					}
					ApplyAttribute(live, elementType, attrName, attrValue, scoped, source, node.line);
				}
				// 文件里删掉的属性：恢复默认值 —— 属性怎么改（改值 / 新增 / 删除）都算数
				if (previous)
				{
					for (const auto &[prevName, prevValue] : previous->attrs)
					{
						bool stillInFile = false;
						for (const auto &[attrName, attrValue] : node.attrs)
						{
							if (attrName == prevName)
							{
								stillInFile = true;
								break;
							}
						}
						if (!stillInFile)
						{
							ResetAttribute(live, node.name, elementType, prevName, report);
						}
					}
				}
				// 文本：文件里改了才刷新（改空表示清空）；没有基线时只写非空文本，
				// 避免把代码在运行时改写的文案清掉
				const std::wstring text = Trim(node.text);
				const bool resourceReference = text.find(L"{ThemeResource") != std::wstring::npos
					|| text.find(L"{StaticResource") != std::wstring::npos;
				const bool textChanged = resourceReference
					|| (previous ? Trim(previous->text) != text : !text.empty());
				if (textChanged)
				{
					ApplyAttribute(live, elementType, L"Text", text, scoped, source, node.line);
				}
			}
			catch (const MarkupError &e)
			{
				if (report.error.empty())
				{
					report.error = e.Message();
				}
			}
			++report.updated;

			const std::vector<const XmlNode *> children = LayoutChildren(node);
			if (children.empty())
			{
				return true;
			}

			try
			{
				if (auto *panel = dynamic_cast<Panel *>(&live))
				{
					for (size_t i = 0; i < children.size(); ++i)
					{
						const XmlNode &childNode = *children[i];
						const XmlNode *prevChild =
							previous ? FindPreviousNode(*previous, childNode, i) : nullptr;
						// 每轮重新取快照：AddChild 会重建 Children() 的视图缓存，
						// 之前拿到的 span 随之失效（后面按下标读会读到悬垂指针）
						const auto liveChildren = panel->Children();
						const std::vector<Control *> snapshot(liveChildren.begin(), liveChildren.end());
						Control *matched = FindMatchingChild(snapshot, childNode, i);
						if (!matched)
						{
							// 直接子节点里没有：按 Name 递归找（元素可能被代码挪到了别的父级）
							for (const auto &[attrName, attrValue] : childNode.attrs)
							{
								if (attrName == L"Name")
								{
									matched = FindByNameDeep(live, attrValue, ElementTypeInfo(childNode.name));
									break;
								}
							}
						}
						if (matched)
						{
							Reconcile(*matched, childNode, prevChild, scoped, source, report);
							continue;
						}
						// 新元素不补建：控件与事件绑定都在代码里，凭空插一份只会有画面没有行为
						++report.skipped;
					}
				}
				else if (auto *card = dynamic_cast<Card *>(&live))
				{
					if (children.size() == 1)
					{
						const XmlNode &childNode = *children.front();
						const XmlNode *prevChild =
							previous ? FindPreviousNode(*previous, childNode, 0) : nullptr;
						if (Control *content = card->Content())
						{
							Reconcile(*content, childNode, prevChild, scoped, source, report);
						}
						else
						{
							++report.skipped;
						}
					}
					else
					{
						throw MarkupError(Where(source, node.line) + L"Card 只允许一个内容子元素");
					}
				}
			}
			catch (const MarkupError &e)
			{
				if (report.error.empty())
				{
					report.error = e.Message();
				}
			}
			return true;
		}

		/// 重载一份登记：重新读文件 → 解析 → 对账，并把这次解析结果存成新基线
		void ReloadOne(Tracked &tracked, ReloadReport &report)
		{
			auto root = tracked.root.lock();
			if (!root)
			{
				return;
			}

			XmlNode node;
			try
			{
				// 只有文件热重载才重新读取并解析 XML；主题切换不走这里。
				node = ValidateLayoutRoot(ParseXml(ReadTextFile(tracked.path)), tracked.path);
				// 先整棵校验：写错元素 / 属性时直接报错，不半途改动已存在的界面
				ValidateNode(node, tracked.path,
					ThemeResources::Instance().StaticResources(), tracked.resources);
			}
			catch (const ParseError &e)
			{
				if (report.error.empty()) report.error = tracked.path + L"：" + e.Message();
				return;
			}
			catch (const MarkupError &e)
			{
				if (report.error.empty()) report.error = e.Message();
				return;
			}

			auto &appResources = ThemeResources::Instance();
			ResourceSet resources;
			resources.statics = appResources.StaticResources();
			resources.themes = FluentResources();
			for (const auto &[name, value] : appResources.CurrentThemeResources())
			{
				resources.themes[name] = value;
			}
			const XmlNode *previous = tracked.hasBaseline ? &tracked.previous : nullptr;
			if (!Reconcile(*root, node, previous, resources, tracked.path, report, tracked.resources))
			{
				if (report.error.empty())
				{
					report.error = tracked.path + L"：根元素 '" + node.name + L"' 与现有控件类型不符";
				}
				return;
			}
			// 解析成功才更新基线：解析失败时旧基线保留，下次仍然能对比出改动
			tracked.previous = std::move(node);
			tracked.hasBaseline = true;
			++report.documents;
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

		/// 控件标记沿用共享资源解析，失败时转换为带位置标记的 MarkupError。
		void ParseResourceItems(const XmlNode &parent, ResourceMap &out, const std::wstring &sourceName,
			const ResourceMap *staticResources = nullptr)
		{
			std::wstring error;
			if (!ParseResourceValues(parent, out, sourceName, error, staticResources))
			{
				throw MarkupError(error);
			}
		}

		/// 先建立当前控件的静态作用域，再解析主题字典里的 StaticResource 标签。
		/// staticScope 与属性 {StaticResource} 使用同一条自身 → 祖先 → Fluent 查找链。
		void ParseResourceDeclarations(const XmlNode &node, ResourceMap &resources,
			ThemeDictionaryMap &themes, const std::wstring &sourceName,
			const ResourceMap &inheritedStatics, const ResourceMap &extraResources)
		{
			for (const XmlNode &child : node.children)
			{
				if (child.name == L"Resources")
				{
					ParseResourceItems(child, resources, sourceName);
				}
			}
			// 调用方额外资源覆盖根控件同名静态资源；子控件仍可局部遮蔽它们。
			for (const auto &[name, value] : extraResources) resources[name] = value;

			ResourceMap staticScope = inheritedStatics;
			for (const auto &[name, value] : resources) staticScope[name] = value;
			for (const XmlNode &child : node.children)
			{
				if (child.name != L"ThemeDictionaries") continue;
				for (const XmlNode &dict : child.children)
				{
					if (dict.name != L"Dictionary") continue;
					std::wstring theme;
					for (const auto &[name, value] : dict.attrs)
					{
						if (name == L"Theme") theme = Trim(value);
					}
					if (theme.empty())
					{
						throw MarkupError(Where(sourceName, dict.line)
							+ L"<Dictionary> 的 Theme 必须是非空主题名");
					}
					ParseResourceItems(dict, themes[theme], sourceName, &staticScope);
				}
			}
		}

		void ConfigureResources(Control &control, const XmlNode &node,
								const ResourceMap &inheritedStatics, const ResourceMap &extraResources,
								const std::wstring &source)
		{
			ResourceMap resources;
			ThemeDictionaryMap themes;
			ParseResourceDeclarations(node, resources, themes, source, inheritedStatics, extraResources);
			control.Resources(std::move(resources));
			control.ThemeDictionaries(std::move(themes));
		}

		/// 当前解析作用域只用于首次求值；动态绑定仍保存完整字典并沿 Parent() 重查。
		ResourceSet ScopeFor(const Control &control, const ResourceSet &inherited)
		{
			ResourceSet scoped = inherited;
			for (const auto &[name, value] : control.Resources())
			{
				scoped.statics[name] = value;
			}
			const auto overlay = [&](const std::wstring &theme)
			{
				const auto dict = control.ThemeDictionaries().find(theme);
				if (dict == control.ThemeDictionaries().end()) return;
				for (const auto &[name, value] : dict->second)
				{
					scoped.themes[name] = value;
				}
			};
			overlay(L"Default");
			overlay(ThemeResources::Instance().CurrentThemeKey());
			return scoped;
		}

		/// 根节点必须直接是布局控件；资源声明只能位于控件内部。
		XmlNode ValidateLayoutRoot(XmlNode root, const std::wstring &sourceName)
		{
			if (IsResourceDeclaration(root))
			{
				throw MarkupError(sourceName + L"：资源声明必须写在布局根控件内部");
			}
			return root;
		}

		/// 解析 + 实例化。parsed 带回解析出的节点树，仅供文件热重载记录基线。
		Document LoadInternal(const std::wstring &xml, const std::wstring &sourceName,
							  const ResourceMap &extraResources, XmlNode &parsed)
		{
			try
			{
				parsed = ParseXml(xml);
			}
			catch (const ParseError &e)
			{
				throw MarkupError(sourceName + L"：" + e.Message());
			}

			parsed = ValidateLayoutRoot(std::move(parsed), sourceName);
			auto &appResources = ThemeResources::Instance();
			ResourceSet resources;
			resources.statics = appResources.StaticResources();
			resources.themes = FluentResources();
			for (const auto &[name, value] : appResources.CurrentThemeResources())
			{
				resources.themes[name] = value;
			}

			std::unordered_map<std::wstring, Control *> names;
			Document document;
			document.root = Inflate(parsed, resources, names, sourceName, extraResources);
			document.names = std::move(names);
			return document;
		}

		/// 登记（内部）：parsed 非空时作为文件热重载的对比基线。
		void TrackInternal(const std::shared_ptr<Control> &root, std::wstring path,
						   ResourceMap extraResources, XmlNode parsed, bool hasBaseline)
		{
			if (!root || path.empty())
			{
				return;
			}
			PruneExpired();
			auto &tracked = TrackedDocuments();
			for (Tracked &entry : tracked)
			{
				if (entry.root.lock().get() == root.get() && entry.path == path)
				{
					entry.resources = std::move(extraResources);
					if (hasBaseline)
					{
						entry.previous = std::move(parsed);
						entry.hasBaseline = true;
					}
					return;
				}
			}
			Tracked entry;
			entry.path = std::move(path);
			entry.resources = std::move(extraResources);
			entry.root = root;
			entry.previous = std::move(parsed);
			entry.hasBaseline = hasBaseline;
			tracked.push_back(std::move(entry));
		}
	} // namespace

	bool ParseResourceValues(const XmlNode &parent, ResourceMap &out,
							 const std::wstring &sourceName, std::wstring &error,
							 const ResourceMap *staticResources)
	{
		error.clear();
		for (const XmlNode &item : parent.children)
		{
			std::wstring key;
			std::wstring resourceKey;
			for (const auto &[name, value] : item.attrs)
			{
				if (name == L"Key" || name == L"x:Key") key = value;
				else if (name == L"ResourceKey") resourceKey = value;
			}
			const std::wstring at = sourceName + L":" + std::to_wstring(item.line);
			if (item.name == L"StaticResource")
			{
				if (resourceKey.empty()) resourceKey = key; // <StaticResource Key="X"/> 简写
				if (resourceKey.empty())
				{
					error = at + L"：<StaticResource> 缺少 ResourceKey";
					return false;
				}
				if (!staticResources)
				{
					error = at + L"：<StaticResource> 标签只能用于 <Dictionary>，引用同级 <Resources>";
					return false;
				}
				const auto found = staticResources->find(resourceKey);
				if (found == staticResources->end())
				{
					error = at + L"：静态资源 '" + resourceKey
						+ L"' 不存在于当前作用域（自身、祖先或 Fluent 全局 <Resources>）";
					return false;
				}
				if (key.empty()) key = resourceKey;
				out[key] = found->second;
				continue;
			}
			if (key.empty())
			{
				error = at + L"：资源 '" + item.name + L"' 缺少 Key";
				return false;
			}

			const std::wstring text = Trim(item.text);
			if (item.name == L"Color")
			{
				if (!IsHexColor(text))
				{
					error = at + L"：资源 '" + key + L"' 的颜色值无效：" + text;
					return false;
				}
				out[key] = Colors::FromHex(text);
			}
			else if (item.name == L"Double" || item.name == L"Float")
			{
				const auto value = ParseFloat(text);
				if (!value)
				{
					error = at + L"：资源 '" + key + L"' 的数值无效：" + text;
					return false;
				}
				out[key] = *value;
			}
			else if (item.name == L"LengthValue")
			{
				const auto value = ParseLengthComponent(text);
				if (!value)
				{
					error = at + L"：资源 '" + key + L"' 的 LengthValue 无效：" + text
						+ L"（数值或 0..100 的百分比）";
					return false;
				}
				out[key] = *value;
			}
			else if (item.name == L"DimensionValue")
			{
				const auto value = ParseDimensionComponent(text);
				if (!value)
				{
					error = at + L"：资源 '" + key + L"' 的 DimensionValue 无效：" + text
						+ L"（数值 / 0..100 的百分比 / auto）";
					return false;
				}
				out[key] = *value;
			}
			else if (item.name == L"LengthThickness")
			{
				const auto parts = SplitBoxComponents(text);
				if (!parts)
				{
					error = at + L"：资源 '" + key + L"' 的 LengthThickness 需要 1 / 2 / 4 段：" + text;
					return false;
				}
				std::vector<LengthValue> edges;
				edges.reserve(4);
				for (size_t i = 0; i < parts->size(); ++i)
				{
					const auto value = ParseLengthComponent((*parts)[i]);
					if (!value)
					{
						error = at + L"：资源 '" + key + L"' 的第 " + std::to_wstring(i + 1)
							+ L" 段无效：" + (*parts)[i];
						return false;
					}
					edges.push_back(*value);
				}
				out[key] = LengthThickness{ edges[0], edges[1], edges[2], edges[3] };
			}
			else if (item.name == L"DimensionThickness")
			{
				const auto parts = SplitBoxComponents(text);
				if (!parts)
				{
					error = at + L"：资源 '" + key + L"' 的 DimensionThickness 需要 1 / 2 / 4 段：" + text;
					return false;
				}
				std::vector<DimensionValue> edges;
				edges.reserve(4);
				for (size_t i = 0; i < parts->size(); ++i)
				{
					const auto value = ParseDimensionComponent((*parts)[i]);
					if (!value)
					{
						error = at + L"：资源 '" + key + L"' 的第 " + std::to_wstring(i + 1)
							+ L" 段无效：" + (*parts)[i];
						return false;
					}
					edges.push_back(*value);
				}
				out[key] = DimensionThickness{ edges[0], edges[1], edges[2], edges[3] };
			}
			else if (item.name == L"Thickness")
			{
				const auto box = ParseBoxValues(text);
				if (!box)
				{
					error = at + L"：资源 '" + key + L"' 的 Thickness 值无效：" + text;
					return false;
				}
				out[key] = Thickness{ (*box)[0], (*box)[1], (*box)[2], (*box)[3] };
			}
			else if (item.name == L"String" || item.name == L"sys:String")
			{
				out[key] = text;
			}
			else
			{
				error = at + L"：不支持的资源类型 '" + item.name
					+ L"'（可用 Color / Double / Float / LengthValue / DimensionValue"
					+ L" / Thickness / LengthThickness / DimensionThickness / String）";
				return false;
			}
		}
		return true;
	}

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
		XmlNode parsed;
		return LoadInternal(xml, sourceName, extraResources, parsed);
	}

	Document LoadFile(const std::wstring &path, const ResourceMap &extraResources)
	{
		const std::wstring xml = ReadTextFile(path);
		XmlNode parsed;
		Document document = LoadInternal(xml, path, extraResources, parsed);
		// 自动登记：所有用 LoadFile 搭界面的程序都能直接用调试窗口的热重载按钮。
		// 同时把这一版节点树存成基线，热重载时只刷新文件里真正改过的属性。
		TrackInternal(document.root, path, extraResources,
					  std::move(parsed), /*hasBaseline*/ true);
		return document;
	}

	void Track(const std::shared_ptr<Control> &root, std::wstring path,
			   ResourceMap extraResources)
	{
		// 手动登记没有基线：热重载时刷新元素里写到的全部内容
		TrackInternal(root, std::move(path), std::move(extraResources), XmlNode{}, false);
	}

	ReloadReport ReloadAll()
	{
		ReloadReport report;
		PruneExpired();
		auto &tracked = TrackedDocuments();
		// 按规则重载，不拷贝：ReloadOne 要把新解析的树写回基线。
		// 控件回调里若再登记文档，只会追加到表尾，索引依然有效。
		for (size_t i = 0; i < tracked.size(); ++i)
		{
			ReloadOne(tracked[i], report);
		}
		return report;
	}

	ReloadReport Reload(Control *root)
	{
		ReloadReport report;
		PruneExpired();
		auto &tracked = TrackedDocuments();
		for (size_t i = 0; i < tracked.size(); ++i)
		{
			if (tracked[i].root.lock().get() == root)
			{
				ReloadOne(tracked[i], report);
				return report;
			}
		}
		report.error = L"该控件树不是由标记文件加载的（未登记来源）";
		return report;
	}
} // namespace gui::markup
