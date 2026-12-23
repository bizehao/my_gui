#pragma once

//====================================================================
// gui 的反射注册：元素表与 rttr 注册的入口说明。
//
// 属性 / 枚举的名字表全部由 rttr 承担（RTTR_REGISTRATION 静态注册，
// 见 src/Core/Reflection.cpp）：依赖属性与控件专属属性都注册成 rttr
// property，标记语言按「元素类型 + 属性名」查一次就能拿到读写入口，
// 不再区分 DP / 非 DP 两级。
//
// 元素工厂表留在 C++ 侧：控件不可拷贝 / 不可移动，而 rttr 的
// type::create() 要把构造结果放进 variant，用不了。
//====================================================================

#include <rttr/type.h>

#include <functional>
#include <memory>
#include <string>

namespace gui
{
	class Control;

	/// 元素注册表条目：元素名 + 工厂 + rttr 类型（属性查找的 owner）
	struct ControlEntry
	{
		std::wstring name;
		std::function<std::shared_ptr<Control>()> factory;
		rttr::type type;
	};

	/// 按元素名查条目（标记语言元素名 → 控件）；未注册返回 nullptr
	const ControlEntry *FindControl(const std::wstring &name);
} // namespace gui
