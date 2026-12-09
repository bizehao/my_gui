#include "gui/Core/Panel.h"

#include <winrt/Windows.UI.Composition.h>

#include <algorithm>
#include <ranges>

using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;

namespace gui
{
	//====================================================================
	// Panel::Context —— 私有布局上下文
	//
	// 桥接 Panel 与 Layout：Layout 通过它拿到子元素集合、绝对原点，
	// 并在自身失效时回调 Panel 请求重新布局。对应 WinUI3 LayoutPanel 内部的 LayoutPanelContext。
	//====================================================================

	class Panel::Context : public LayoutContext
	{
	public:
		explicit Context(Panel& panel) : m_panel(panel) {}

		std::span<const std::shared_ptr<Control>> Children() const override
		{
			return m_panel.m_children;
		}

		void InvalidateMeasure() override
		{
			m_panel.InvalidateMeasureFromContext();
		}

		void InvalidateArrange() override
		{
			m_panel.InvalidateMeasureFromContext();
		}

	private:
		Panel& m_panel;
	};

	//====================================================================
	// 构造 / 析构
	//====================================================================

	Panel::Panel() : m_context(std::make_unique<Context>(*this))
	{
	}

	Panel::~Panel()
	{
		// 先摘下所有子元素。子元素可能被子类事件（例如事件回调里捕获的 lambda）
		// 延长生命周期、晚于父视觉销毁；若那时再访问合成对象，父视觉已释放，
		// Parent() 会抛 RO_E_CLOSED，而析构期抛异常会直接 terminate。
		for (auto& c : m_children)
		{
			DetachChild(*c);
		}
		m_children.clear();

		auto layout = Layout();
		if (layout && m_context)
		{
			layout->UninitializeForContext(*m_context);
		}
	}

	const DependencyProperty& Panel::LayoutProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<std::shared_ptr<gui::Layout>, Panel>(
			L"Layout",
			nullptr, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs& args) {
				auto& panel = static_cast<Panel&>(sender);
				auto oldLayout = std::any_cast<std::shared_ptr<gui::Layout>>(args.OldValue);
				auto newLayout = std::any_cast<std::shared_ptr<gui::Layout>>(args.NewValue);

				if (oldLayout && panel.m_context)
				{
					oldLayout->UninitializeForContext(*panel.m_context);
				}
			
				if (newLayout)
				{
					newLayout->InitializeForContext(*panel.m_context);
				}
				panel.InvalidateMeasure();
				});
		return p;
	}

	//====================================================================
	// 子元素
	//====================================================================

	void Panel::AddChild(std::shared_ptr<Control> child)
	{
		if (!child)
		{
			return;
		}
		// 避免重复添加
		if (std::ranges::contains(m_children, child))
		{
			return;
		}

		m_children.push_back(std::move(child));

		Control& added = *m_children.back();

		AttachChild(added);

		Control::InvalidateMeasure();
	}

	void Panel::RemoveChild(Control* child)
	{
		if (!child)
		{
			return;
		}
		for (auto it = m_children.begin(); it != m_children.end(); ++it)
		{
			if (it->get() == child)
			{
				DetachChild(**it);
				m_children.erase(it);

				Control::InvalidateMeasure();
				return;
			}
		}
	}

	void Panel::ClearChildren()
	{
		if (m_children.empty())
		{
			return;
		}
		for (auto& c : m_children)
		{
			DetachChild(*c);
		}
		m_children.clear();
		Control::InvalidateMeasure();
	}

	std::size_t Panel::ChildCount() const noexcept
	{
		return m_children.size();
	}

	Control* Panel::GetChild(std::size_t index) const noexcept
	{
		return index < m_children.size() ? m_children[index].get() : nullptr;
	}

	Control* Panel::HitTest(Point pointInRoot)
	{
		// 自身不可见 / 不参与命中测试 → 整个子树都不参与
		if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
		{
			return nullptr;
		}

		// 后添加的子元素在上层，反向遍历优先命中
		for (auto it = m_children.rbegin(); it != m_children.rend(); ++it)
		{
			if (Control* hit = (*it)->HitTest(pointInRoot))
			{
				return hit;
			}
		}

		return Control::HitTest(pointInRoot);
	}

	//====================================================================
	// 布局
	//====================================================================

	void Panel::Layout(std::shared_ptr<gui::Layout> layout)
	{
		SetValue(LayoutProperty(), layout);
	}

	std::shared_ptr<gui::Layout> Panel::Layout() const noexcept
	{
		return GetValue<std::shared_ptr<gui::Layout>>(LayoutProperty());
	}

	void Panel::InvalidateMeasureFromContext()
	{
		// Layout 失效 → 请求宿主下一帧重新布局
		Control::InvalidateMeasure();
	}

	//====================================================================
	// Control 扩展点
	//====================================================================

	Size Panel::MeasureOverride(Size availableSize)
	{
		auto layout = Layout();
		if (layout)
		{
			return layout->Measure(*m_context, availableSize);
		}
		else
		{
			// 没有 Layout 时不测量子元素，直接返回 availableSize
			return availableSize;
		}
	}

	Size Panel::ArrangeOverride(Size finalSize)
	{
		auto layout = Layout();
		if (layout)
		{
			return layout->Arrange(*m_context, finalSize);
		}
		else
		{
			return finalSize;
		}
	}

	void Panel::OnAttached()
	{
		for (auto& c : m_children)
		{
			AttachChild(*c);
		}
	}

	void Panel::OnDetached()
	{
		for (auto& c : m_children)
		{
			DetachChild(*c);
		}
	}
} // namespace gui
