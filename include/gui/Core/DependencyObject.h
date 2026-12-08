#pragma once

//====================================================================
//  WinUI3 语义的依赖对象基类（DependencyObject）
//
//  承载依赖属性的值存储与解析。与 WinUI3 一致，值解析只有两级：
//      本地值 > 元数据默认值
//  无强转（CoerceValue）、无属性继承、无 OnPropertyChanged 虚方法；
//  变更通知只通过元数据里的 PropertyChangedCallback 发出，
//  布局 / 渲染失效由回调自行处理（对应 WinUI3 的 InvalidateMeasure 等）。
//
//  存储：属性 Id 是全局递增整数，本地值直接按 Id 索引存放在连续数组里，
//  读路径只有一次数组访问，没有哈希查找；未设置的位置保持空 std::any。
//====================================================================

#include "gui/Core/DependencyProperty.h"

#include <any>
#include <vector>

namespace gui
{
	class DependencyObject
	{
	public:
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
		/// 值类型必须与属性注册的类型一致（空 any 表示清除本地值）。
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

	private:
		/// 有效值（本地值 > 默认值），返回引用避免读取时复制 std::any
		const std::any &EffectiveValue(const DependencyProperty &dp) const;

		void NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective);

		/// 按属性 Id 索引的本地值；空 std::any 表示未设置
		std::vector<std::any> m_localValues;
	};
} // namespace gui
