#include "gui/Core/DependencyObject.h"

#include <any>
#include <atomic>
#include <cassert>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace gui
{
	//==================== DependencyProperty ====================

	DependencyProperty DependencyProperty::RegisterImpl(
		std::wstring name, const std::type_info &propertyType,
		const std::type_info &ownerType, OwnerMatcherFn ownerMatcher,
		PropertyMetadata metadata, AnyEqualFn equal)
	{
		// C# 在 Register 里会拒绝同一 (ownerType, name) 重复注册；
		// 这里同样做去重，避免两个访问器各自注册出互相独立的属性描述符。
		static std::mutex s_mutex;
		static std::unordered_map<const std::type_info *, std::unordered_set<std::wstring>> s_names;
		{
			std::lock_guard<std::mutex> lock(s_mutex);
			auto &names = s_names[&ownerType];
			if (!names.insert(name).second)
			{
				assert(false && "DependencyProperty: 同一类型下重复注册同名属性");
				throw std::invalid_argument("DependencyProperty: property already registered for this owner type");
			}
		}

		// 原子自增：属性注册可能发生在多个 TU 的静态初始化里
		static std::atomic<int> s_nextIndex{ 0 };
		const int index = s_nextIndex.fetch_add(1, std::memory_order_relaxed);
		return DependencyProperty(index, std::move(name), propertyType, ownerType,
								  ownerMatcher, std::move(metadata), std::move(equal));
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

	void DependencyObject::ValidateProperty(const DependencyProperty &dp) const
	{
		if (!dp.IsOwner(*this))
		{
			assert(false && "DependencyObject: 该属性不属于此对象的类型");
			throw std::invalid_argument("DependencyObject: the property does not belong to this object's type");
		}
	}

	const std::any &DependencyObject::EffectiveValue(const DependencyProperty &dp) const
	{
		const int index = dp.GlobalIndex();
		if (index >= 0 && static_cast<std::size_t>(index) < m_localValues.size())
		{
			const std::any &local = m_localValues[static_cast<std::size_t>(index)];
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
		assert(dp.IsOwner(*this));
		return EffectiveValue(dp);
	}

	void DependencyObject::NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective)
	{
		const std::any &newEffective = EffectiveValue(dp);
		if (DependencyProperty::EqualValues(dp, oldEffective, newEffective))
		{
			return;
		}

		// 1) 属性级回调（元数据，所有实例共享）
		DependencyPropertyChangedEventArgs args{dp, oldEffective, newEffective};
		if (const auto &cb = dp.GetMetadata().PropertyChangedCallback)
		{
			cb(*this, args);
		}

		// 2) 实例级回调（本对象通过 RegisterPropertyChangedCallback 注册的监听）
		const auto it = m_propertyChangedEvents.find(dp.GlobalIndex());
		if (it != m_propertyChangedEvents.end() && it->second)
		{
			(*it->second)(this, &args);
		}
	}

	int64_t DependencyObject::RegisterPropertyChangedCallback(
		const DependencyProperty &dp, DependencyPropertyChangedCallback callback)
	{
		ValidateProperty(dp);

		if (!callback)
		{
			return 0;
		}

		auto &slot = m_propertyChangedEvents[dp.GlobalIndex()];
		if (!slot)
		{
			slot = std::make_unique<PropertyChangedEvent>();
		}

		// winrt::event 负责多监听、token 分配与线程安全的增删
		const winrt::event_token token = slot->add(
			[callback = std::move(callback)](DependencyObject *sender,
											 const DependencyPropertyChangedEventArgs *args) {
				callback(*sender, *args);
			});
		return token.value;
	}

	void DependencyObject::UnregisterPropertyChangedCallback(const DependencyProperty &dp, int64_t token)
	{
		ValidateProperty(dp);

		const auto it = m_propertyChangedEvents.find(dp.GlobalIndex());
		if (it == m_propertyChangedEvents.end() || !it->second)
		{
			return;
		}

		it->second->remove(winrt::event_token{ token });
	}

	void DependencyObject::SetValue(const DependencyProperty &dp, const std::any &value)
	{
		ValidateProperty(dp);

		// 与 C# 一致：写入 UnsetValue 等价于清除本地值
		if (!value.has_value() || IsUnsetValue(value))
		{
			ClearValue(dp);
			return;
		}

		if (!dp.Accepts(value))
		{
			assert(false && "DependencyProperty: 值类型与注册的属性类型不一致");
			throw std::invalid_argument("DependencyProperty: value type does not match the registered property type");
		}

		const std::any oldEffective = EffectiveValue(dp);
		const int index = dp.GlobalIndex();
		if (static_cast<std::size_t>(index) >= m_localValues.size())
		{
			m_localValues.resize(static_cast<std::size_t>(index) + 1);
		}
		m_localValues[static_cast<std::size_t>(index)] = value;
		NotifyIfChanged(dp, oldEffective);
	}

	void DependencyObject::ClearValue(const DependencyProperty &dp)
	{
		ValidateProperty(dp);

		const std::any oldEffective = EffectiveValue(dp);
		const int index = dp.GlobalIndex();
		if (index >= 0 && static_cast<std::size_t>(index) < m_localValues.size())
		{
			m_localValues[static_cast<std::size_t>(index)].reset();
		}
		NotifyIfChanged(dp, oldEffective);
	}

	std::any DependencyObject::ReadLocalValue(const DependencyProperty &dp) const
	{
		assert(dp.IsOwner(*this));

		const int index = dp.GlobalIndex();
		if (index >= 0 && static_cast<std::size_t>(index) < m_localValues.size())
		{
			const std::any &local = m_localValues[static_cast<std::size_t>(index)];
			if (local.has_value())
			{
				return local;
			}
		}
		return UnsetValue;
	}
} // namespace gui
