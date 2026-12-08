#pragma once

//====================================================================
//  WinUI3 语义的依赖属性句柄（DependencyProperty）
//
//  它不是“属性值”，而是一个全局唯一的属性描述符：声明属性名、值类型、
//  所属类型，以及元数据。与 WinUI3 一致，元数据只有两部分：
//      默认值 + PropertyChangedCallback（无强转、无框架选项）。
//  真正的值存储在 DependencyObject 上，按这个句柄索引。
//
//  典型用法（在类里用函数内静态注册，规避跨 TU 的静态初始化顺序问题）：
//
//    class MyControl : public DependencyObject {
//    public:
//        static const DependencyProperty& TitleProperty() {
//            static DependencyProperty p =
//                DependencyProperty::Register<std::wstring, MyControl>(L"Title",
//                    PropertyMetadata(std::any(std::wstring(L"untitled")), OnTitleChanged));
//            return p;
//        }
//        std::wstring Title() const { return GetValue<std::wstring>(TitleProperty()); }
//        void Title(std::wstring v) { SetValue(TitleProperty(), v); }
//    };
//====================================================================

#include "gui/Core/Types.h"

#include <any>
#include <cassert>
#include <concepts>
#include <functional>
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

	/// 属性元数据：与 WinUI3 一致，只有默认值 + 变更回调。
	/// （WinUI3 不支持 CoerceValueCallback，也没有 FrameworkPropertyMetadataOptions；
	///   布局 / 渲染失效在 PropertyChangedCallback 里手动处理。）
	class PropertyMetadata
	{
	public:
		PropertyMetadata() = default;
		PropertyMetadata(std::any defaultValue,
						 PropertyChangedCallback changed = {})
			: DefaultValue(std::move(defaultValue)),
			  PropertyChangedCallback(std::move(changed)) {}

		std::any DefaultValue;
		PropertyChangedCallback PropertyChangedCallback{};
	};

	/// 属性变化事件参数（对应 DependencyPropertyChangedEventArgs）
	struct DependencyPropertyChangedEventArgs
	{
		const DependencyProperty &Property;
		std::any OldValue;
		std::any NewValue;
	};

	/// 类型擦除的相等比较器：在 Register<T> 时为可比较类型自动生成
	using AnyEqualFn = std::function<bool(const std::any &, const std::any &)>;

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
		/// metadata 未给默认值时，用 TProperty{} 兜底；给了则必须与 TProperty 一致。
		template <typename TProperty, typename TOwner>
		static DependencyProperty Register(std::wstring name, PropertyMetadata metadata = {})
		{
			static_assert(std::is_base_of_v<DependencyObject, TOwner>,
						  "依赖属性的 TOwner 必须派生自 DependencyObject");

			if (name.empty())
			{
				assert(false && "DependencyProperty: 属性名不能为空");
				throw std::invalid_argument("DependencyProperty: property name must not be empty");
			}

			if (!metadata.DefaultValue.has_value())
			{
				if constexpr (std::is_default_constructible_v<TProperty>)
				{
					metadata.DefaultValue = std::any(TProperty{});
				}
			}
			else if (metadata.DefaultValue.type() != typeid(TProperty))
			{
				// 默认值类型写错时在注册期就失败，避免 GetValue<T> 在运行时抛 bad_any_cast
				assert(false && "DependencyProperty: 默认值类型与属性类型不一致");
				throw std::invalid_argument("DependencyProperty: default value type must match the property type");
			}

			return RegisterImpl(std::move(name), typeid(TProperty), typeid(TOwner),
								&OwnerMatcher<TOwner>::Matches, std::move(metadata),
								detail::MakeEqualFn<TProperty>());
		}

		/// 全局索引：每个属性注册时分配，DependencyObject 用它索引本地值表
		int GlobalIndex() const noexcept { return m_index; }
		const std::wstring &Name() const noexcept { return m_name; }
		const std::type_info &PropertyType() const noexcept { return *m_propertyType; }
		const std::type_info &OwnerType() const noexcept { return *m_ownerType; }
		const PropertyMetadata &GetMetadata() const noexcept { return m_metadata; }

		/// 该属性是否属于指定对象的类型（对象必须是 OwnerType 或其派生类）
		bool IsOwner(const DependencyObject &object) const noexcept
		{
			return m_ownerMatcher(object);
		}

		/// 值是否满足该属性的类型约定（空 any 视为“未设置”，允许）
		bool Accepts(const std::any &value) const noexcept
		{
			return !value.has_value() || value.type() == *m_propertyType;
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
						   PropertyMetadata metadata,
						   AnyEqualFn equal)
			: m_index(index), m_name(std::move(name)),
			  m_propertyType(&propertyType), m_ownerType(&ownerType),
			  m_ownerMatcher(ownerMatcher),
			  m_metadata(std::move(metadata)), m_equal(std::move(equal)) {}

		static DependencyProperty RegisterImpl(std::wstring name,
											   const std::type_info &propertyType,
											   const std::type_info &ownerType,
											   OwnerMatcherFn ownerMatcher,
											   PropertyMetadata metadata,
											   AnyEqualFn equal);

		int m_index;
		std::wstring m_name;
		const std::type_info *m_propertyType;
		const std::type_info *m_ownerType;
		OwnerMatcherFn m_ownerMatcher;
		PropertyMetadata m_metadata;
		AnyEqualFn m_equal;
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
