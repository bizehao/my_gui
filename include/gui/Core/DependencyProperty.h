#pragma once

//====================================================================
//  WinUI3 风格的依赖属性句柄（DependencyProperty）
//
//  它不是“属性值”，而是一个全局唯一的属性描述符：声明属性名、值类型、
//  所属类型，以及元数据（默认值、变更回调、强转回调、框架选项）。
//  真正的值存储在 DependencyObject 上，按这个句柄索引。
//
//  典型用法（在类里用函数内静态注册，规避跨 TU 的静态初始化顺序问题）：
//
//    class MyControl : public DependencyObject {
//    public:
//        static const DependencyProperty& TitleProperty() {
//            static DependencyProperty p =
//                DependencyProperty::Register<std::wstring>(L"Title", typeid(MyControl),
//                    PropertyMetadata(std::any(std::wstring(L"untitled")), OnTitleChanged));
//            return p;
//        }
//        std::wstring Title() const { return GetValue<std::wstring>(TitleProperty()); }
//        void Title(std::wstring v) { SetValue(TitleProperty(), v); }
//    };
//====================================================================

#include "gui/Core/Types.h"

#include <any>
#include <concepts>
#include <functional>
#include <string>
#include <typeinfo>

namespace gui
{
	class DependencyObject;
	class DependencyProperty;
	struct DependencyPropertyChangedEventArgs;

	/// 属性值变化回调（对应 WinUI PropertyChangedCallback）
	using PropertyChangedCallback =
		std::function<void(DependencyObject &, const DependencyPropertyChangedEventArgs &)>;

	/// 属性值强转回调（对应 WinUI CoerceValueCallback）：把传入值修正到合法范围。
	/// 只读取属性，因此接收 const 引用（GetValue 是 const 的）。
	using CoerceValueCallback =
		std::function<std::any(const DependencyObject &, const std::any &)>;

	/// 框架属性元数据选项（对应 FrameworkPropertyMetadataOptions）
	struct PropertyMetadataOptions
	{
		bool Inherits = false;			// 值沿逻辑树向子对象继承
		bool AffectsMeasure = false;	// 变化应触发重新测量
		bool AffectsArrange = false;	// 变化应触发重新排列
		bool AffectsRender = false;		// 变化应触发重绘
		bool BindsTwoWayByDefault = false;
	};

	/// 属性元数据：默认值 + 回调 + 选项
	class PropertyMetadata
	{
	public:
		PropertyMetadata() = default;
		PropertyMetadata(std::any defaultValue,
						 PropertyChangedCallback changed = {},
						 CoerceValueCallback coerce = {},
						 PropertyMetadataOptions options = {})
			: DefaultValue(std::move(defaultValue)),
			  PropertyChangedCallback(std::move(changed)),
			  CoerceValueCallback(std::move(coerce)),
			  Options(options) {}

		std::any DefaultValue;
		PropertyChangedCallback PropertyChangedCallback{};
		CoerceValueCallback CoerceValueCallback{};
		PropertyMetadataOptions Options{};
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

	class DependencyProperty
	{
	public:
		/// 注册一个依赖属性（类型化：自动为可比较类型生成相等比较器）。
		/// ownerType 传 typeid(所属类)。
		template <typename T>
		static DependencyProperty Register(std::wstring name,
										   const std::type_info &ownerType,
										   PropertyMetadata metadata = {})
		{
			return RegisterImpl(std::move(name), typeid(T), ownerType,
								std::move(metadata), detail::MakeEqualFn<T>());
		}

		int Id() const noexcept { return m_id; }
		const std::wstring &Name() const noexcept { return m_name; }
		const std::type_info &PropertyType() const noexcept { return *m_propertyType; }
		const std::type_info &OwnerType() const noexcept { return *m_ownerType; }
		const PropertyMetadata &GetMetadata() const noexcept { return m_metadata; }

		bool operator==(const DependencyProperty &other) const noexcept { return m_id == other.m_id; }
		bool operator!=(const DependencyProperty &other) const noexcept { return m_id != other.m_id; }

		/// 比较两个任意值是否相等。类型没有比较器时保守返回 false，
		/// 即每次 SetValue 都视为变化（安全，但可能冗余回调）。
		static bool EqualValues(const DependencyProperty &dp, const std::any &a, const std::any &b);

	private:
		DependencyProperty(int id, std::wstring name,
						   const std::type_info &propertyType,
						   const std::type_info &ownerType,
						   PropertyMetadata metadata,
						   AnyEqualFn equal)
			: m_id(id), m_name(std::move(name)),
			  m_propertyType(&propertyType), m_ownerType(&ownerType),
			  m_metadata(std::move(metadata)), m_equal(std::move(equal)) {}

		static DependencyProperty RegisterImpl(std::wstring name,
											   const std::type_info &propertyType,
											   const std::type_info &ownerType,
											   PropertyMetadata metadata,
											   AnyEqualFn equal);

		int m_id;
		std::wstring m_name;
		const std::type_info *m_propertyType;
		const std::type_info *m_ownerType;
		PropertyMetadata m_metadata;
		AnyEqualFn m_equal;
	};

	/// 占位标记：表示“没有本地值”（对应 DependencyProperty.UnsetValue）
	struct UnsetValueTag {};
	inline const std::any UnsetValue = std::any(UnsetValueTag{});
} // namespace gui
