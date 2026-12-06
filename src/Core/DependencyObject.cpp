#include "gui/Core/DependencyObject.h"

#include <any>
#include <utility>

namespace gui
{
	//==================== DependencyProperty ====================

	DependencyProperty DependencyProperty::RegisterImpl(
		std::wstring name, const std::type_info &propertyType,
		const std::type_info &ownerType, PropertyMetadata metadata, AnyEqualFn equal)
	{
		// 函数内静态：跨 TU 也按首次调用初始化，规避静态初始化顺序问题
		static int s_nextId = 0;
		const int id = s_nextId++;
		return DependencyProperty(id, std::move(name), propertyType, ownerType,
								  std::move(metadata), std::move(equal));
	}

	bool DependencyProperty::EqualValues(const DependencyProperty &dp,
										 const std::any &a, const std::any &b)
	{
		const bool ha = a.has_value();
		const bool hb = b.has_value();
		if (ha != hb) return false;
		if (!ha) return true; // 两个空 any 视为相等
		if (a.type() != b.type()) return false;
		if (dp.m_equal) return dp.m_equal(a, b);
		return false; // 无可比较器：保守视为变化
	}

	//==================== DependencyObject ====================

	std::any DependencyObject::GetBaseValue(const DependencyProperty &dp) const
	{
		auto it = m_localValues.find(dp.Id());
		if (it != m_localValues.end())
		{
			return it->second; // 1) 本地值
		}
		if (dp.GetMetadata().Options.Inherits)
		{
			if (auto *parent = GetParentObject())
			{
				return parent->GetBaseValue(dp); // 2) 继承父的基值（本地/继承/默认）
			}
		}
		return dp.GetMetadata().DefaultValue; // 3) 默认值
	}

	std::any DependencyObject::ApplyCoerce(const DependencyProperty &dp, const std::any &base) const
	{
		const auto &coerce = dp.GetMetadata().CoerceValueCallback;
		if (coerce) return coerce(*this, base);
		return base;
	}

	std::any DependencyObject::GetEffectiveAndCache(const DependencyProperty &dp) const
	{
		std::any effective = ApplyCoerce(dp, GetBaseValue(dp));
		m_effective[dp.Id()] = effective;
		return effective;
	}

	std::any DependencyObject::GetValue(const DependencyProperty &dp) const
	{
		return GetEffectiveAndCache(dp);
	}

	void DependencyObject::NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective)
	{
		const std::any newEffective = GetEffectiveAndCache(dp);
		if (DependencyProperty::EqualValues(dp, oldEffective, newEffective))
		{
			return;
		}
		DependencyPropertyChangedEventArgs args{dp, oldEffective, newEffective};
		if (const auto &cb = dp.GetMetadata().PropertyChangedCallback)
		{
			cb(*this, args);
		}
		OnPropertyChanged(args);
	}

	void DependencyObject::SetValue(const DependencyProperty &dp, const std::any &value)
	{
		const std::any oldEffective = GetEffectiveAndCache(dp);
		m_localValues[dp.Id()] = value; // 存基值（未强转），强转在取值时计算
		NotifyIfChanged(dp, oldEffective);
	}

	void DependencyObject::ClearValue(const DependencyProperty &dp)
	{
		const std::any oldEffective = GetEffectiveAndCache(dp);
		m_localValues.erase(dp.Id());
		NotifyIfChanged(dp, oldEffective);
	}

	std::any DependencyObject::ReadLocalValue(const DependencyProperty &dp) const
	{
		auto it = m_localValues.find(dp.Id());
		if (it != m_localValues.end())
		{
			return it->second;
		}
		return UnsetValue;
	}

	void DependencyObject::CoerceValue(const DependencyProperty &dp)
	{
		const std::any oldEffective = GetEffectiveAndCache(dp);
		NotifyIfChanged(dp, oldEffective); // 重新强转并通告
	}
} // namespace gui
