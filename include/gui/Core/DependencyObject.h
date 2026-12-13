#pragma once

//====================================================================
//  WinUI3 语义的依赖对象基类（DependencyObject）
//
//  承载依赖属性的值存储与解析。与 WinUI3 一致，值解析只有两级：
//      本地值 > 元数据默认值
//  无强转（CoerceValue）、无属性继承、无 OnPropertyChanged 虚方法；
//  变更通知通过两级监听发出：
//      * 属性级：元数据里的 PropertyChangedCallback（所有实例共享）
//      * 实例级：RegisterPropertyChangedCallback（按对象注册，返回 token 可注销）
//  布局 / 渲染失效由回调自行处理（对应 WinUI3 的 InvalidateMeasure 等）。
//
//  存储：属性 GlobalIndex 是全局递增整数，本地值直接按索引存放在连续数组里，
//  读路径只有一次数组访问，没有哈希查找；未设置的位置保持空 std::any。
//====================================================================

#include "gui/Core/DependencyProperty.h"

#include <winrt/base.h>

#include <any>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gui
{
	class DependencyObject
	{
	public:
		/// 实例级属性变更回调。与属性级回调共用同一套事件参数（含新旧值）。
		using DependencyPropertyChangedCallback =
			std::function<void(DependencyObject &, const DependencyPropertyChangedEventArgs &)>;

		DependencyObject() = default;
		virtual ~DependencyObject() = default;
		DependencyObject(const DependencyObject &) = delete;
		DependencyObject &operator=(const DependencyObject &) = delete;

		/// 取当前有效值（本地值 > 元数据默认值）
		std::any GetValue(const DependencyProperty &dp) const;

		template <typename T>
		T GetValue(const DependencyProperty &dp) const
		{
			return std::any_cast<T>(EffectiveValue(dp));
		}

		/// 设置本地值；有效值变化时触发变更回调。
		/// 值类型必须与属性注册的类型一致；传 UnsetValue / 空 any 等价于 ClearValue。
		void SetValue(const DependencyProperty &dp, const std::any &value);

		template <typename T>
		void SetValue(const DependencyProperty &dp, const T &value)
		{
			SetValue(dp, std::any(value));
		}

		/// 清除本地值，回退到元数据默认值
		void ClearValue(const DependencyProperty &dp);

		/// 读本地值（未设置返回 UnsetValue）
		std::any ReadLocalValue(const DependencyProperty &dp) const;

		/// 调试用：导出本对象已设置的本地值，每行一条 "属性名 = 值"。
		/// 值在 m_localValues 里是 std::any，调试器不便直接观察；
		/// 在 VS 的 Watch / Immediate 窗口输入 this->DebugProperties() 即可查看。
		std::wstring DebugProperties() const;

		/// 为本对象注册属性变更监听（对应 WinUI 的 RegisterPropertyChangedCallback）。
		/// 返回 token；同一属性可注册多个监听，回调按注册顺序触发。
		int64_t RegisterPropertyChangedCallback(const DependencyProperty &dp,
												DependencyPropertyChangedCallback callback);

		/// 按 token 注销实例级监听
		void UnregisterPropertyChangedCallback(const DependencyProperty &dp, int64_t token);

	private:
		/// 每个属性一个事件；用 winrt::event 承载多监听与 token 注销。
		/// winrt::delegate 的参数会被加上 const&，引用类型参数无法保持，
		/// 所以事件内部统一用指针传参，注册时再包装成引用形式回调。
		using PropertyChangedEvent =
			winrt::event<winrt::delegate<DependencyObject *, const DependencyPropertyChangedEventArgs *>>;

		/// 有效值（本地值 > 默认值），返回引用避免读取时复制 std::any
		const std::any &EffectiveValue(const DependencyProperty &dp) const;

		/// 校验属性属于当前对象类型（对应 C# 的 ValidateProperty）
		void ValidateProperty(const DependencyProperty &dp) const;

		void NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective);

		/// 按 GlobalIndex 索引的本地值；空 std::any 表示未设置
		std::vector<std::any> m_localValues;

		/// 按 GlobalIndex 索引的实例级监听事件；只有注册过监听的属性才有条目
		std::unordered_map<int, std::unique_ptr<PropertyChangedEvent>> m_propertyChangedEvents;
	};
} // namespace gui
