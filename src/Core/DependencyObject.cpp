#include "gui/Core/DependencyObject.h"

#include <any>
#include <atomic>
#include <cassert>
#include <stdexcept>
#include <utility>

namespace gui
{
	//==================== DependencyProperty ====================

	DependencyProperty DependencyProperty::RegisterImpl(
		std::wstring name, const std::type_info &propertyType,
		const std::type_info &ownerType, PropertyMetadata metadata, AnyEqualFn equal)
	{
		// 原子自增：属性注册可能发生在多个 TU 的静态初始化里
		static std::atomic<int> s_nextId{ 0 };
		const int id = s_nextId.fetch_add(1, std::memory_order_relaxed);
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

	const std::any &DependencyObject::EffectiveValue(const DependencyProperty &dp) const
	{
		const int id = dp.Id();
		if (id >= 0 && static_cast<std::size_t>(id) < m_localValues.size())
		{
			const std::any &local = m_localValues[static_cast<std::size_t>(id)];
			if (local.has_value())
			{
				return local;
			}
		}
		// 元数据默认值存放在属性的静态注册对象里，生命周期覆盖所有依赖对象
		return dp.GetMetadata().DefaultValue;
	}

	std::any DependencyObject::GetValue(const DependencyProperty &dp) const
	{
		return EffectiveValue(dp);
	}

	void DependencyObject::NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective)
	{
		const std::any &newEffective = EffectiveValue(dp);
		if (DependencyProperty::EqualValues(dp, oldEffective, newEffective))
		{
			return;
		}
		DependencyPropertyChangedEventArgs args{dp, oldEffective, newEffective};
		if (const auto &cb = dp.GetMetadata().PropertyChangedCallback)
		{
			cb(*this, args);
		}
	}

	void DependencyObject::SetValue(const DependencyProperty &dp, const std::any &value)
	{
		if (!dp.Accepts(value))
		{
			assert(false && "DependencyProperty: value type does not match the registered property type");
			throw std::invalid_argument("DependencyProperty: value type does not match the registered property type");
		}

		const std::any oldEffective = EffectiveValue(dp);
		const int id = dp.Id();
		if (static_cast<std::size_t>(id) >= m_localValues.size())
		{
			m_localValues.resize(static_cast<std::size_t>(id) + 1);
		}
		m_localValues[static_cast<std::size_t>(id)] = value;
		NotifyIfChanged(dp, oldEffective);
	}

	void DependencyObject::ClearValue(const DependencyProperty &dp)
	{
		const std::any oldEffective = EffectiveValue(dp);
		const int id = dp.Id();
		if (id >= 0 && static_cast<std::size_t>(id) < m_localValues.size())
		{
			m_localValues[static_cast<std::size_t>(id)].reset();
		}
		NotifyIfChanged(dp, oldEffective);
	}

	std::any DependencyObject::ReadLocalValue(const DependencyProperty &dp) const
	{
		const int id = dp.Id();
		if (id >= 0 && static_cast<std::size_t>(id) < m_localValues.size())
		{
			const std::any &local = m_localValues[static_cast<std::size_t>(id)];
			if (local.has_value())
			{
				return local;
			}
		}
		return UnsetValue;
	}
} // namespace gui
