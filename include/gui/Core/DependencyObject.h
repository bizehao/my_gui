#pragma once

//====================================================================
//  WinUI3 语义的依赖对象基类（DependencyObject）
//
//  承载依赖属性的值存储与解析。与 WinUI3 一致，值解析只有两级：
//      本地值 > 元数据默认值
//  无强转（CoerceValue）、无属性继承、无 OnPropertyChanged 虚方法；
//  变更通知只通过元数据里的 PropertyChangedCallback 发出，
//  布局 / 渲染失效由回调自行处理（对应 WinUI3 的 InvalidateMeasure 等）。
//====================================================================

#include "gui/Core/DependencyProperty.h"

#include <any>
#include <unordered_map>

namespace gui
{
	class DependencyObject
	{
	public:
		DependencyObject() = default;
		virtual ~DependencyObject() = default;
		DependencyObject(const DependencyObject &) = delete;
		DependencyObject &operator=(const DependencyObject &) = delete;

		/// 取当前有效值（本地 > 继承 > 默认，再经强转）
		std::any GetValue(const DependencyProperty &dp) const;

		template <typename T>
		T GetValue(const DependencyProperty &dp) const
		{
			return std::any_cast<T>(GetValue(dp));
		}

		/// 设置本地值；强转生效后，若有效值变化则触发变更回调
		void SetValue(const DependencyProperty &dp, const std::any &value);

		template <typename T>
		void SetValue(const DependencyProperty &dp, const T &value)
		{
			SetValue(dp, std::any(value));
		}

		/// 清除本地值，回退到继承或默认值
		void ClearValue(const DependencyProperty &dp);

		/// 读本地值（未设置返回 UnsetValue）
		std::any ReadLocalValue(const DependencyProperty &dp) const;

	private:
		std::any GetBaseValue(const DependencyProperty &dp) const;
		std::any GetEffectiveAndCache(const DependencyProperty &dp) const;
		void NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective);

		/// 本地值
		std::unordered_map<int, std::any> m_localValues;
		/// 最近一次通告的有效值（用于变化检测）
		mutable std::unordered_map<int, std::any> m_effective;
	};
} // namespace gui
