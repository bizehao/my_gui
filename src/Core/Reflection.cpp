//====================================================================
// 反射辅助：按名查类型 / 按名创建元素。结构说明见 include/gui/Core/Reflection.h。
//
// 元素类型与属性都不在这里登记：
//   * 元素类型：各控件在自己的 cpp 里用 RegisterControl(控件名) 登记（含默认构造）；
//   * 属性：各控件 / Control 用 DependencyProperty::Register 登记，自动成为 rttr property。
// 本文件只剩下与具体控件无关的两块：按名查表 / 按名创建，以及枚举名字表。
//====================================================================

#include "gui/Core/Reflection.h"

#include "gui/Core/Control.h"
// 枚举名字表里的 gui::Stretch 定义在 ImageView 的头文件里
#include "gui/Controls/ImageView.h"

#include <rttr/registration.h>

#include <memory>
#include <string>

RTTR_REGISTRATION
{
	using namespace rttr;

	//================================================================
	// 枚举名字表（标记属性值 ↔ 枚举）
	//================================================================
	registration::enumeration<gui::FlexDirection>("FlexDirection")(
		value("Row", gui::FlexDirection::Row),
		value("Column", gui::FlexDirection::Column),
		value("RowReverse", gui::FlexDirection::RowReverse),
		value("ColumnReverse", gui::FlexDirection::ColumnReverse));

	registration::enumeration<gui::FlexWrap>("FlexWrap")(
		value("NoWrap", gui::FlexWrap::NoWrap),
		value("Wrap", gui::FlexWrap::Wrap),
		value("WrapReverse", gui::FlexWrap::WrapReverse));

	registration::enumeration<gui::FlexJustify>("FlexJustify")(
		value("Start", gui::FlexJustify::Start),
		value("End", gui::FlexJustify::End),
		value("Center", gui::FlexJustify::Center),
		value("SpaceBetween", gui::FlexJustify::SpaceBetween),
		value("SpaceAround", gui::FlexJustify::SpaceAround),
		value("SpaceEvenly", gui::FlexJustify::SpaceEvenly));

	registration::enumeration<gui::FlexAlign>("FlexAlign")(
		value("Auto", gui::FlexAlign::Auto),
		value("Start", gui::FlexAlign::Start),
		value("End", gui::FlexAlign::End),
		value("Center", gui::FlexAlign::Center),
		value("Stretch", gui::FlexAlign::Stretch),
		value("Baseline", gui::FlexAlign::Baseline),
		value("SpaceBetween", gui::FlexAlign::SpaceBetween),
		value("SpaceAround", gui::FlexAlign::SpaceAround),
		value("SpaceEvenly", gui::FlexAlign::SpaceEvenly));

	registration::enumeration<gui::Visibility>("Visibility")(
		value("Visible", gui::Visibility::Visible),
		value("Collapsed", gui::Visibility::Collapsed));

	registration::enumeration<gui::Overflow>("Overflow")(
		value("Visible", gui::Overflow::Visible),
		value("Hidden", gui::Overflow::Hidden),
		value("Scroll", gui::Overflow::Scroll));

	registration::enumeration<gui::BoxSizing>("BoxSizing")(
		value("BorderBox", gui::BoxSizing::BorderBox),
		value("ContentBox", gui::BoxSizing::ContentBox));

	registration::enumeration<gui::PositionType>("PositionType")(
		value("Relative", gui::PositionType::Relative),
		value("Absolute", gui::PositionType::Absolute),
		value("Static", gui::PositionType::Static));

	registration::enumeration<gui::Orientation>("Orientation")(
		value("Horizontal", gui::Orientation::Horizontal),
		value("Vertical", gui::Orientation::Vertical));

	registration::enumeration<gui::Stretch>("Stretch")(
		value("None", gui::Stretch::None),
		value("Fill", gui::Stretch::Fill),
		value("Uniform", gui::Stretch::Uniform),
		value("UniformToFill", gui::Stretch::UniformToFill));

	registration::enumeration<gui::ScrollMode>("ScrollMode")(
		value("Enabled", gui::ScrollMode::Enabled),
		value("Disabled", gui::ScrollMode::Disabled),
		value("Auto", gui::ScrollMode::Auto));

	registration::enumeration<gui::ScrollBarVisibility>("ScrollBarVisibility")(
		value("Auto", gui::ScrollBarVisibility::Auto),
		value("Visible", gui::ScrollBarVisibility::Visible),
		value("Hidden", gui::ScrollBarVisibility::Hidden),
		value("Disabled", gui::ScrollBarVisibility::Disabled));

	registration::enumeration<gui::FontWeight>("FontWeight")(
		value("Thin", gui::FontWeight::Thin),
		value("ExtraLight", gui::FontWeight::ExtraLight),
		value("Light", gui::FontWeight::Light),
		value("SemiLight", gui::FontWeight::SemiLight),
		value("Normal", gui::FontWeight::Normal),
		value("Medium", gui::FontWeight::Medium),
		value("SemiBold", gui::FontWeight::SemiBold),
		value("Bold", gui::FontWeight::Bold),
		value("ExtraBold", gui::FontWeight::ExtraBold),
		value("Black", gui::FontWeight::Black));
}

namespace gui
{
	namespace
	{
		/// 元素名就是 rttr 类名；名字是 ASCII，直接窄化即可
		rttr::type TypeByName(const std::wstring &name)
		{
			return rttr::type::get_by_name(std::string(name.begin(), name.end()));
		}

		/// 元素 = 已注册成 Control 派生类、且登记了默认构造的类。
		/// 基类（Control 自己、ContentControl）没有默认构造登记，不算元素。
		bool IsElementType(const rttr::type &type)
		{
			return type.is_valid()
				&& (type.is_derived_from(rttr::type::get<Control>()) || type == rttr::type::get<Control>())
				&& type.get_constructor().is_valid();
		}

		/// 用 rttr 的默认构造造控件。
		/// 元素类型登记构造时用了 policy::ctor::as_raw_ptr：type.create() 返回的是
		/// new 出来的裸指针，variant 不持所有权 —— 这里经 rttr::instance 做正规的
		/// 基类转换拿到 Control*，再立刻交给 shared_ptr 接管（~Control 是虚的，
		/// delete 走得到具体类型；shared_ptr 同时把 enable_shared_from_this 接上）。
		std::shared_ptr<Control> MakeFrom(const rttr::type &type)
		{
			if (!IsElementType(type))
			{
				return nullptr;
			}
			const rttr::variant created = type.create();
			if (!created.is_valid())
			{
				return nullptr;
			}
			bool success = false;
			Control *raw = created.convert<Control*>(&success);
			if (!success)
			{
				return nullptr;
			}
			return std::shared_ptr<Control>(raw);
		}
	} // namespace

	std::shared_ptr<Control> CreateElement(const std::wstring &name)
	{
		return MakeFrom(TypeByName(name));
	}

	rttr::type FindElementType(const std::wstring &name)
	{
		const rttr::type type = TypeByName(name);
		// 空名字查出来就是无效类型
		return IsElementType(type) ? type : rttr::detail::get_invalid_type();
	}
} // namespace gui
