#pragma once

//====================================================================
// gui 的反射注册：元素与 rttr 注册的入口说明。
//
// 属性 / 枚举 / 元素的名字表全部由 rttr 承担（RTTR_REGISTRATION 静态注册，
// 见 src/Core/Reflection.cpp）：
//   * 依赖属性与控件专属属性都注册成 rttr property，标记语言按
//     「元素类型 + 属性名」查一次就能拿到读写入口；
//   * 元素名就是 rttr 类名（"Panel" ↔ class_<Panel>("Panel")），按名即可
//     查到类型；
//   * 元素类型登记默认构造时带 policy::ctor::as_raw_ptr：控件不可拷贝 /
//     不可移动，type::create() 默认按值放进 variant，用不了；as_raw_ptr
//     直接 new 出裸指针，调用方立刻交给 shared_ptr 接管。
//====================================================================

#include <rttr/type.h>

#include <memory>
#include <string>

namespace gui
{
	class Control;

	/// 按元素名造一个控件（元素名即 rttr 类名）；不是已登记的元素返回 nullptr
	std::shared_ptr<Control> CreateElement(const std::wstring &name);

	/// 元素名 → rttr 类型；不是已登记的元素（含 Control 这类基类）返回无效类型
	rttr::type FindElementType(const std::wstring &name);
} // namespace gui
