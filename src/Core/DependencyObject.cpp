#include "gui/Core/DependencyObject.h"
#include "gui/Core/DependencyProperty.h"
#include "gui/Util/Util.h"

#include <any>
#include <atomic>
#include <cassert>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gui
{
	//==================== 调试表 ====================
	// 属性按 GlobalIndex 连续编号，这里同步维护一张「索引 → 属性名 + 格式化器」的表。
	// 只服务于 DebugProperties()，不参与任何运行时逻辑（仅在注册时写一次）。

	namespace
	{
		struct DebugEntry
		{
			std::wstring Name;
			AnyFormatFn Format;
		};

		std::mutex &DebugMutex()
		{
			static std::mutex mutex;
			return mutex;
		}

		std::vector<std::unique_ptr<DebugEntry>> &DebugEntries()
		{
			static std::vector<std::unique_ptr<DebugEntry>> entries;
			return entries;
		}

		void RegisterDebugEntry(int index, const std::wstring &name, const AnyFormatFn &format)
		{
			std::lock_guard<std::mutex> lock(DebugMutex());
			auto &entries = DebugEntries();
			if (static_cast<std::size_t>(index) >= entries.size())
			{
				entries.resize(static_cast<std::size_t>(index) + 1);
			}
			auto entry = std::make_unique<DebugEntry>();
			entry->Name = name;
			entry->Format = format;
			entries[static_cast<std::size_t>(index)] = std::move(entry);
		}

		std::mutex &RegistryMutex()
		{
			static std::mutex mutex;
			return mutex;
		}

		/// 全部已注册依赖属性的副本：只增不删，供按名字查找
		std::vector<std::unique_ptr<DependencyProperty>> &PropertyRegistry()
		{
			static std::vector<std::unique_ptr<DependencyProperty>> entries;
			return entries;
		}

		const DebugEntry *FindDebugEntry(int index)
		{
			std::lock_guard<std::mutex> lock(DebugMutex());
			const auto &entries = DebugEntries();
			if (index < 0 || static_cast<std::size_t>(index) >= entries.size())
			{
				return nullptr;
			}
			return entries[static_cast<std::size_t>(index)].get();
		}
	} // namespace

	//==================== DependencyProperty ====================

	const DependencyProperty *DependencyProperty::RegisterImpl(
		std::wstring name, const std::type_info &propertyType,
		const std::type_info &ownerType, OwnerMatcherFn ownerMatcher,
		std::any defaultValue, PropertyChangedCallback changed, AnyEqualFn equal,
		AnyFormatFn format)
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

		// 调试表登记（名字要留给 DebugProperties，先复制再 move）
		RegisterDebugEntry(index, name, format);

		// 描述符直接建在注册表里（unique_ptr 保证地址全进程稳定）：
		// getter / setter 捕获的指针与 Find() 返回的是同一个对象，不再有"多份副本"。
		std::unique_ptr<DependencyProperty> owned(new DependencyProperty(index, name, propertyType, ownerType,
									ownerMatcher, std::move(defaultValue), std::move(changed),
									std::move(equal), std::move(format)));
		const DependencyProperty *result = owned.get();
		{
			std::lock_guard<std::mutex> lock(RegistryMutex());
			PropertyRegistry().push_back(std::move(owned));
		}
		return result;
	}

	const DependencyProperty *DependencyProperty::Find(const std::wstring &name, const DependencyObject &object)
	{
		std::lock_guard<std::mutex> lock(RegistryMutex());
		for (const auto &entry : PropertyRegistry())
		{
			if (entry->Name() == name && entry->IsOwner(object))
			{
				return entry.get();
			}
		}
		return nullptr;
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

	namespace detail
	{
		std::string ToUtf8(const std::wstring &name)
		{
			return Util::convertToStr(name);
		}
	} // namespace detail

	void DependencyObject::ValidateValueType(const DependencyProperty &dp, const std::any &value)
	{
		if (value.type() == dp.PropertyType())
		{
			return;
		}
		// 与 C# 的 ValidateProperty 一致：类型不符在写入点就暴露。
		// 放过的话，后续 GetValue<T> 的 any_cast 会在完全无关的位置抛异常。
		assert(false && "DependencyObject: 依赖属性值类型与注册类型不一致");
		throw std::invalid_argument("DependencyObject: value type does not match property type");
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
		if (index >= 0 && static_cast<std::size_t>(index) < m_defaultValues.size())
		{
			const std::any &fallback = m_defaultValues[static_cast<std::size_t>(index)];
			if (fallback.has_value())
			{
				return fallback;
			}
		}
		// 元数据默认值存放在属性的静态注册对象里，生命周期覆盖所有依赖对象
		return dp.DefaultValue();
	}

	/*std::any DependencyObject::GetValue(const DependencyProperty &dp) const
	{
		assert(dp.IsOwner(*this));
		return EffectiveValue(dp);
	}*/

	void DependencyObject::NotifyIfChanged(const DependencyProperty &dp, const std::any &oldEffective)
	{
		const std::any &newEffective = EffectiveValue(dp);
		if (DependencyProperty::EqualValues(dp, oldEffective, newEffective))
		{
			return;
		}

		// 1) 属性级回调（注册时指定，所有实例共享）
		DependencyPropertyChangedEventArgs args{dp, oldEffective, newEffective};
		if (const auto &cb = dp.ChangedCallback())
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
		const DependencyProperty &dp, PropertyChangedCallback callback)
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

		ValidateValueType(dp, value);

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

	void DependencyObject::SetDefaultValue(const DependencyProperty &dp, const std::any &value)
	{
		ValidateProperty(dp);

		const std::any oldEffective = EffectiveValue(dp);
		const int index = dp.GlobalIndex();
		if (static_cast<std::size_t>(index) >= m_defaultValues.size())
		{
			m_defaultValues.resize(static_cast<std::size_t>(index) + 1);
		}

		auto &slot = m_defaultValues[static_cast<std::size_t>(index)];
		if (!value.has_value() || IsUnsetValue(value))
		{
			slot.reset();
		}
		else
		{
			ValidateValueType(dp, value);
			slot = value;
		}

		// 有本地值时 EffectiveValue 仍返回本地值，NotifyIfChanged 会因同值直接返回；
		// 没有本地值时才按「旧默认值 → 新默认值」触发原有失效回调。
		NotifyIfChanged(dp, oldEffective);
	}

	bool DependencyObject::HasDefaultValue(const DependencyProperty &dp) const noexcept
	{
		const int index = dp.GlobalIndex();
		return index >= 0 && static_cast<std::size_t>(index) < m_defaultValues.size()
			&& m_defaultValues[static_cast<std::size_t>(index)].has_value();
	}

	bool DependencyObject::HasValue(const DependencyProperty &dp) const noexcept
	{
		return HasLocalValue(dp) || HasDefaultValue(dp);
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

	std::wstring DependencyObject::DebugProperties() const
	{
		std::wstring text;

		for (std::size_t i = 0; i < m_localValues.size(); ++i)
		{
			const std::any &value = m_localValues[i];
			if (!value.has_value())
			{
				continue;
			}

			const DebugEntry *entry = FindDebugEntry(static_cast<int>(i));
			if (entry)
			{
				text += entry->Name;
			}
			else
			{
				text += L"<index ";
				text += std::to_wstring(i);
				text += L">";
			}

			text += L" = ";
			text += (entry && entry->Format) ? entry->Format(value) : L"<?>";
			text += L'\n';
		}

		return text.empty() ? std::wstring(L"(no local values)") : text;
	}
} // namespace gui
