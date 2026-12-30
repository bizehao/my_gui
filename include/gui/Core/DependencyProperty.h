#pragma once


#include "gui/Core/Types.h"

#include <any>
#include <cassert>
#include <concepts>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>

namespace gui
{
	class DependencyObject;
	class DependencyProperty;
	struct DependencyPropertyChangedEventArgs;

	/// 属性值变化回调（对应 WinUI PropertyChangedCallback）
	using PropertyChangedCallback =
		std::function<void(DependencyObject &, const DependencyPropertyChangedEventArgs &)>;

	/// 属性变化事件参数（对应 DependencyPropertyChangedEventArgs）
	struct DependencyPropertyChangedEventArgs
	{
		const DependencyProperty &Property;
		std::any OldValue;
		std::any NewValue;
	};

	/// 类型擦除的相等比较器：在 Register<T> 时为可比较类型自动生成
	using AnyEqualFn = std::function<bool(const std::any &, const std::any &)>;

	/// 类型擦除的调试格式化器：在 Register<T> 时按值类型自动生成，
	/// 供 DependencyObject::DebugProperties 输出可读文本
	using AnyFormatFn = std::function<std::wstring(const std::any &)>;

	namespace detail
	{
		template <typename T>
		concept EqualityComparable = requires(const T &a, const T &b)
		{
			{ a == b } -> std::convertible_to<bool>;
		};

		template <typename T> requires EqualityComparable<T>
		AnyEqualFn MakeEqualFn()
		{
			return [](const std::any &a, const std::any &b) {
				return std::any_cast<const T &>(a) == std::any_cast<const T &>(b);
			};
		}
		template <typename T>
		AnyEqualFn MakeEqualFn()
		{
			return nullptr;
		}

		/// 把属性值格式化成调试文本：优先语义化（bool / 枚举 / DimensionValue /
		/// 自带 ToString / 可流式输出），都不满足时退化为类型名
		template <typename T>
		std::wstring FormatValue(const std::any &value)
		{
			const T &v = std::any_cast<const T &>(value);
			if constexpr (std::is_same_v<T, bool>)
			{
				return v ? L"true" : L"false";
			}
			else if constexpr (std::is_enum_v<T>)
			{
				return std::to_wstring(static_cast<long long>(
					static_cast<std::underlying_type_t<T>>(v)));
			}
			else if constexpr (std::is_arithmetic_v<T>)
			{
				std::wostringstream os;
				os << v;
				return os.str();
			}
			else if constexpr (std::is_same_v<T, std::wstring>)
			{
				return v;
			}
			else if constexpr (std::is_same_v<T, std::string>)
			{
				return std::wstring(v.begin(), v.end());
			}
			else if constexpr (std::is_same_v<T, DimensionValue>)
			{
				if (v.IsAuto())
				{
					return L"Auto";
				}
				std::wostringstream os;
				os << v.Value() << (v.IsPercent() ? L"%" : L"");
				return os.str();
			}
			else if constexpr (requires { { v.ToString() } -> std::convertible_to<std::wstring>; })
			{
				return v.ToString();
			}
			else if constexpr (requires(std::wostream & os) { { os << v } -> std::convertible_to<std::wostream &>; })
			{
				std::wostringstream os;
				os << v;
				return os.str();
			}
			else
			{
				std::wostringstream os;
				os << L"<" << typeid(T).name() << L">";
				return os.str();
			}
		}

		template <typename T>
		AnyFormatFn MakeFormatFn()
		{
			return [](const std::any &value) { return FormatValue<T>(value); };
		}
	} // namespace detail

	/// 属性归属类型校验：C# 里是 OwnerType.IsInstanceOfType(this)，
	/// C++ 用 dynamic_cast 完成同样的“是否是该类型或其派生类实例”判断。
	template <typename TOwner>
	struct OwnerMatcher
	{
		static bool Matches(const DependencyObject &object)
		{
			return dynamic_cast<const TOwner *>(&object) != nullptr;
		}
	};

	class DependencyProperty
	{
	public:
		/// 注册一个依赖属性（对应 C# 的 DependencyProperty.Register<TProperty, TOwner>）。
		/// TProperty：值类型；TOwner：声明该属性的类型（必须派生自 DependencyObject）。
		/// defaultValue 未给时用 TProperty{} 兜底。
		template <typename TProperty, typename TOwner>
		static DependencyProperty Register(std::wstring name,
										   TProperty defaultValue = TProperty{},
										   PropertyChangedCallback changed = {})
		{
			static_assert(std::is_base_of_v<DependencyObject, TOwner>,
						  "依赖属性的 TOwner 必须派生自 DependencyObject");

			if (name.empty())
			{
				assert(false && "DependencyProperty: 属性名不能为空");
				throw std::invalid_argument("DependencyProperty: property name must not be empty");
			}

			return RegisterImpl(std::move(name), typeid(TProperty), typeid(TOwner),
								&OwnerMatcher<TOwner>::Matches,
								std::any(std::move(defaultValue)), std::move(changed),
								detail::MakeEqualFn<TProperty>(),
								detail::MakeFormatFn<TProperty>());
		}

		/// 按名字查找属于该对象类型的依赖属性。
		/// 同名属性可以在不同控件类型上分别注册（例如 Text / FontSize），
		/// 所以必须带上对象做 Owner 过滤；找不到返回 nullptr。
		static const DependencyProperty *Find(const std::wstring &name, const DependencyObject &object);

		/// 全局索引：每个属性注册时分配，DependencyObject 用它索引本地值表
		int GlobalIndex() const noexcept { return m_index; }
		const std::wstring &Name() const noexcept { return m_name; }
		const std::type_info &PropertyType() const noexcept { return *m_propertyType; }
		const std::type_info &OwnerType() const noexcept { return *m_ownerType; }

		/// 默认值（注册时指定，所有实例共享）
		const std::any &DefaultValue() const noexcept { return m_defaultValue; }

		/// 属性级变更回调（所有实例共享）
		const PropertyChangedCallback &ChangedCallback() const noexcept { return m_changedCallback; }

		/// 该属性是否属于指定对象的类型（对象必须是 OwnerType 或其派生类）
		bool IsOwner(const DependencyObject &object) const noexcept
		{
			return m_ownerMatcher(object);
		}

		bool operator==(const DependencyProperty &other) const noexcept { return m_index == other.m_index; }
		bool operator!=(const DependencyProperty &other) const noexcept { return m_index != other.m_index; }

		/// 比较两个任意值是否相等。类型没有比较器时保守返回 false，
		/// 即每次 SetValue 都视为变化（安全，但可能冗余回调）。
		static bool EqualValues(const DependencyProperty &dp, const std::any &a, const std::any &b);

	private:
		using OwnerMatcherFn = bool (*)(const DependencyObject &);

		DependencyProperty(int index, std::wstring name,
						   const std::type_info &propertyType,
						   const std::type_info &ownerType,
						   OwnerMatcherFn ownerMatcher,
						   std::any defaultValue,
						   PropertyChangedCallback changed,
						   AnyEqualFn equal,
						   AnyFormatFn format)
			: m_index(index), m_name(std::move(name)),
			  m_propertyType(&propertyType), m_ownerType(&ownerType),
			  m_ownerMatcher(ownerMatcher),
			  m_defaultValue(std::move(defaultValue)), m_changedCallback(std::move(changed)),
			  m_equal(std::move(equal)), m_format(std::move(format)) {}

		static DependencyProperty RegisterImpl(std::wstring name,
											   const std::type_info &propertyType,
											   const std::type_info &ownerType,
											   OwnerMatcherFn ownerMatcher,
											   std::any defaultValue,
											   PropertyChangedCallback changed,
											   AnyEqualFn equal,
											   AnyFormatFn format);

		int m_index;
		std::wstring m_name;
		const std::type_info *m_propertyType;
		const std::type_info *m_ownerType;
		OwnerMatcherFn m_ownerMatcher;
		std::any m_defaultValue;
		PropertyChangedCallback m_changedCallback;
		AnyEqualFn m_equal;
		AnyFormatFn m_format;
	};

	/// 占位标记：表示“没有本地值”（对应 DependencyProperty.UnsetValue）
	struct UnsetValueTag {};
	inline const std::any UnsetValue = std::any(UnsetValueTag{});

	/// 是否为 UnsetValue 哨兵
	inline bool IsUnsetValue(const std::any &value) noexcept
	{
		return value.type() == typeid(UnsetValueTag);
	}
} // namespace gui
