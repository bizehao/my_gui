#pragma once

//====================================================================
// 控件资源与 Fluent 主题文件共用的资源项解析。
// 只负责 XML → ResourceMap；令牌登记、属性绑定和错误呈现由调用方处理。
//====================================================================

#include "XmlParser.h"
#include "gui/Core/Types.h"

#include <functional>

namespace gui::markup
{
	/// 解析 <Resources> / <Dictionary> 下的资源项并合并进 out。
	/// 标签与 C++ 类型一一对应：
	///   Color → Color，Double / Float → float，String → wstring，
	///   LengthValue → LengthValue，DimensionValue → DimensionValue（多 auto），
	///   Thickness → Thickness（四边纯数值），
	///   LengthThickness / DimensionThickness → 四边分别按上面两种分量解析。
	/// 绑定属性时只做不丢信息的结构转换（LengthValue ↔ DimensionValue、三族 Thickness 互通），
	/// 不会把 LengthValue 降级成 float —— float 属性请用 <Float> 声明。
	using StaticResourceLookup = std::function<std::optional<ResourceValue>(const std::wstring &)>;

	/// Dictionary 可用 <StaticResource ResourceKey="X" Key="Y"/> 通过 resolveStatic
	/// 按需从当前作用域（自身、祖先及 Fluent 全局 Resources）查找资源 X，
	/// 并以 Y（省略时仍为 X）作为主题资源键；Resources 本身不允许该标签。
	/// 失败时返回 false，error 已带 source:line；out 可能已写入部分结果，
	/// 调用方应先解析到临时表，成功后再提交。
	bool ParseResourceValues(const XmlNode &parent, ResourceMap &out,
							 const std::wstring &sourceName, std::wstring &error,
							 const StaticResourceLookup &resolveStatic = {});
} // namespace gui::markup
