#pragma once

//====================================================================
//  WinUI3 风格的依赖对象基类（DependencyObject）
//
//  承载依赖属性的值存储与解析。值解析优先级（简化版）：
//      本地值 > 继承值（仅 Inherits 属性，沿 GetParentObject 向上）> 元数据默认值
//  每次取值都会经过 CoerceValueCallback 强转。
//
//  子类扩展点：
//    - override OnPropertyChanged：属性有效值变化时联动布局/渲染失效
//    - override GetParentObject：返回逻辑父对象，支持属性继承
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

		/// 强制重新强转：当强转依赖的其他属性变化后调用
		void CoerceValue(const DependencyProperty &dp);

		/// 属性变化通知：子类 override 以联动布局 / 渲染失效
		virtual void OnPropertyChanged(const DependencyPropertyChangedEventArgs &e) { (void)e; }

		/// 逻辑父对象：继承属性沿此链向上查找。子类（如控件）override 返回父控件。
		virtual DependencyObject *GetParentObject() const { return nullptr; }

	private:
		std::any GetBaseValue(const DependencyProperty &dp) const;
		std::any ApplyCoerce(const DependencyProperty &dp, const std::any &base) const;
		std::any GetEffectiveAndCache(const DependencyProperty &dp) const;
		void NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective);

		/// 本地值（未强转的基值）
		std::unordered_map<int, std::any> m_localValues;
		/// 最近一次通告的有效值（用于变化检测）
		mutable std::unordered_map<int, std::any> m_effective;
	};
} // namespace gui
