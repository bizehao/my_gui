#pragma once

//====================================================================
//  WinUI3 语义的依赖对象基类（DependencyObject）
//
//  承载依赖属性的值存储与解析。值解析分三级：
//      本地值 > 实例默认值（SetDefaultValue） > 元数据默认值
//  实例默认值用于主题 / 隐式样式：它不会污染本地值，因此主题切换只更新默认值，
//  用户显式 SetValue 的值仍然优先，控件读取有效值时无需区分值的来源。
//  无强转（CoerceValue）、无属性继承、无 OnPropertyChanged 虚方法；
//  变更通知通过两级监听发出：
//      * 属性级：元数据里的 PropertyChangedCallback（所有实例共享）
//      * 实例级：RegisterPropertyChangedCallback（按对象注册，返回 token 可注销）
//  布局 / 渲染失效由回调自行处理（对应 WinUI3 的 InvalidateMeasure 等）。
//
//  存储：属性 GlobalIndex 是全局递增整数，本地值与实例默认值分别按索引存放在连续数组里，
//  读路径只有数组访问，没有哈希查找；未设置的位置保持空 std::any。
//====================================================================

#include <winrt/base.h>

#include <any>
#include <cassert>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gui
{
	class DependencyProperty;
	class DependencyObject;

	/// 属性变化事件参数（对应 DependencyPropertyChangedEventArgs）
	struct DependencyPropertyChangedEventArgs
	{
		const DependencyProperty& Property;
		std::any OldValue;
		std::any NewValue;
	};

	/// 类型擦除的相等比较器：在 Register<T> 时为可比较类型自动生成
	using AnyEqualFn = std::function<bool(const std::any&, const std::any&)>;

	/// 类型擦除的调试格式化器：在 Register<T> 时按值类型自动生成，
	/// 供 DependencyObject::DebugProperties 输出可读文本
	using AnyFormatFn = std::function<std::wstring(const std::any&)>;

	/// 占位标记：表示“没有本地值”（对应 DependencyProperty.UnsetValue）
	struct UnsetValueTag {};
	inline const std::any UnsetValue = std::any(UnsetValueTag{});

	/// 是否为 UnsetValue 哨兵
	inline bool IsUnsetValue(const std::any& value) noexcept
	{
		return value.type() == typeid(UnsetValueTag);
	}

	/// 属性值变化回调（对应 WinUI PropertyChangedCallback）
	using PropertyChangedCallback =
		std::function<void(DependencyObject&, const DependencyPropertyChangedEventArgs&)>;

	class DependencyObject
	{
	public:

		DependencyObject() = default;
		virtual ~DependencyObject() = default;
		DependencyObject(const DependencyObject &) = delete;
		DependencyObject &operator=(const DependencyObject &) = delete;

		/// 取当前有效值（本地值 > 实例默认值 > 元数据默认值）
		std::any GetValue(const DependencyProperty &dp) const;

		template <typename T>
		T GetValue(const DependencyProperty &dp) const
		{
			// 用非抛出版本：类型不对时先在调试期断言出来（写入点就错了），
			// 发布版仍抛 bad_any_cast，不把错误值静默当成 T{} 返回。
			const std::any &value = EffectiveValue(dp);
			const T *typed = std::any_cast<T>(&value);
			assert(typed && "依赖属性的值类型与 GetValue<T> 的 T 不一致");
			if (!typed)
			{
				throw std::bad_any_cast{};
			}
			return *typed;
		}

		/// 设置本地值；有效值变化时触发变更回调。
		/// 值类型必须与属性注册的类型一致；传 UnsetValue / 空 any 等价于 ClearValue。
		void SetValue(const DependencyProperty &dp, const std::any &value);

		template <typename T>
		void SetValue(const DependencyProperty &dp, const T &value)
		{
			SetValue(dp, std::any(value));
		}

		/// 清除本地值，回退到实例默认值或元数据默认值
		void ClearValue(const DependencyProperty &dp);

		/// 设置实例默认值（主题 / 隐式样式的值），优先级低于本地值、高于元数据默认值。
		/// 有本地值时只保存默认值，当前有效值不变；没有本地值且有效值变化时触发变更回调。
		/// 传 UnsetValue / 空 any 表示清除实例默认值，回退到元数据默认值。
		void SetDefaultValue(const DependencyProperty &dp, const std::any &value);

		template <typename T>
		void SetDefaultValue(const DependencyProperty &dp, const T &value)
		{
			SetDefaultValue(dp, std::any(value));
		}

		/// 读本地值（未设置返回 UnsetValue）
		std::any ReadLocalValue(const DependencyProperty &dp) const;

		/// 是否有本地值（用户显式设置过）。
		/// 注意：未设置时 ReadLocalValue 返回的是 UnsetValue 哨兵而不是空 any，
		/// 所以判断「有没有设过」必须用这个函数，不能用 has_value()。
		bool HasLocalValue(const DependencyProperty &dp) const noexcept
		{
			return !IsUnsetValue(ReadLocalValue(dp));
		}

		/// 是否有实例默认值（主题 / 隐式样式写入的那一层）
		bool HasDefaultValue(const DependencyProperty &dp) const noexcept;

		/// 是否有任一层的显式值（本地值或实例默认值）。
		/// 两层都没有时 GetValue 返回的是元数据默认值，不能据此判断「有没有设过」。
		bool HasValue(const DependencyProperty &dp) const noexcept;

		/// 调试用：导出本对象已设置的本地值，每行一条 "属性名 = 值"。
		/// 值在 m_localValues 里是 std::any，调试器不便直接观察；
		/// 在 VS 的 Watch / Immediate 窗口输入 this->DebugProperties() 即可查看。
		std::wstring DebugProperties() const;

		/// 为本对象注册属性变更监听（对应 WinUI 的 RegisterPropertyChangedCallback）。
		/// 返回 token；同一属性可注册多个监听，回调按注册顺序触发。
		int64_t RegisterPropertyChangedCallback(const DependencyProperty &dp, PropertyChangedCallback callback);

		/// 按 token 注销实例级监听
		void UnregisterPropertyChangedCallback(const DependencyProperty &dp, int64_t token);

	private:
		/// 每个属性一个事件；用 winrt::event 承载多监听与 token 注销。
		/// winrt::delegate 的参数会被加上 const&，引用类型参数无法保持，
		/// 所以事件内部统一用指针传参，注册时再包装成引用形式回调。
		using PropertyChangedEvent =
			winrt::event<winrt::delegate<DependencyObject *, const DependencyPropertyChangedEventArgs *>>;

		/// 有效值（本地值 > 实例默认值 > 元数据默认值），返回引用避免读取时复制 std::any
		const std::any &EffectiveValue(const DependencyProperty &dp) const;

		/// 校验属性属于当前对象类型（对应 C# 的 ValidateProperty）
		void ValidateProperty(const DependencyProperty &dp) const;

		/// 校验写入值的类型与属性注册类型一致（UnsetValue 之外的所有写入都要过这一步）
		static void ValidateValueType(const DependencyProperty &dp, const std::any &value);

		void NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective);

		/// 按 GlobalIndex 索引的本地值；空 std::any 表示未设置
		std::vector<std::any> m_localValues;

		/// 按 GlobalIndex 索引的实例默认值；空 std::any 表示未设置。
		/// 与本地值分开存储，主题更新默认值时不会覆盖用户显式设置的本地值。
		std::vector<std::any> m_defaultValues;

		/// 按 GlobalIndex 索引的实例级监听事件；只有注册过监听的属性才有条目
		std::unordered_map<int, std::unique_ptr<PropertyChangedEvent>> m_propertyChangedEvents;
	};
} // namespace gui
