#include "gui/Core/Panel.h"

#include <winrt/Windows.UI.Composition.h>

#include <algorithm>
#include <ranges>

using winrt::Windows::UI::Composition::ContainerVisual;
using winrt::Windows::UI::Composition::Visual;

namespace gui
{
	//====================================================================
	// 构造 / 析构
	//====================================================================

	Panel::Panel()
	{
		// 容器节点不注册 measure 回调，尺寸由 Yoga 从子节点推导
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
		if (std::ranges::find(m_children, child) != m_children.end())
		{
			return;
		}

		m_children.push_back(std::move(child));

		Control& added = *m_children.back();

		AttachChild(added);

		// 叠加模式下新加入的子元素也要立即绝对定位铺满
		if (m_overlay)
		{
			ApplyContainerFlex(YogaNode());
		}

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
	// Flex 容器属性
	//====================================================================

	void Panel::FlexDirection(gui::FlexDirection value)
	{
		if (m_flexDirection == value) return;
		m_flexDirection = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::Wrap(FlexWrap value)
	{
		if (m_wrap == value) return;
		m_wrap = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::JustifyContent(FlexJustify value)
	{
		if (m_justify == value) return;
		m_justify = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::AlignItems(FlexAlign value)
	{
		if (m_alignItems == value) return;
		m_alignItems = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::AlignContent(FlexAlign value)
	{
		if (m_alignContent == value) return;
		m_alignContent = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::RowGap(float value)
	{
		const float clamped = std::max(0.0f, value);
		if (m_rowGap == clamped) return;
		m_rowGap = clamped;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::ColumnGap(float value)
	{
		const float clamped = std::max(0.0f, value);
		if (m_columnGap == clamped) return;
		m_columnGap = clamped;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::Overlay(bool value)
	{
		if (m_overlay == value) return;
		m_overlay = value;
		ApplyContainerFlex(YogaNode());
		InvalidateMeasure();
	}

	void Panel::ApplyContainerFlex(YGNodeRef node)
	{
		YGNodeStyleSetFlexDirection(node, [&]() -> YGFlexDirection
		{
			switch (m_flexDirection)
			{
			case gui::FlexDirection::Column:        return YGFlexDirectionColumn;
			case gui::FlexDirection::RowReverse:    return YGFlexDirectionRowReverse;
			case gui::FlexDirection::ColumnReverse: return YGFlexDirectionColumnReverse;
			case gui::FlexDirection::Row:
			default:                           return YGFlexDirectionRow;
			}
		}());

		YGNodeStyleSetFlexWrap(node, [&]() -> YGWrap
		{
			switch (m_wrap)
			{
			case FlexWrap::Wrap:        return YGWrapWrap;
			case FlexWrap::WrapReverse: return YGWrapWrapReverse;
			case FlexWrap::NoWrap:
			default:                    return YGWrapNoWrap;
			}
		}());

		YGNodeStyleSetJustifyContent(node, [&]() -> YGJustify
		{
			switch (m_justify)
			{
			case FlexJustify::End:          return YGJustifyFlexEnd;
			case FlexJustify::Center:       return YGJustifyCenter;
			case FlexJustify::SpaceBetween: return YGJustifySpaceBetween;
			case FlexJustify::SpaceAround:  return YGJustifySpaceAround;
			case FlexJustify::SpaceEvenly:  return YGJustifySpaceEvenly;
			case FlexJustify::Start:
			default:                        return YGJustifyFlexStart;
			}
		}());

		const auto toYogaAlign = [](FlexAlign value) -> YGAlign
		{
			switch (value)
			{
			case FlexAlign::Start:        return YGAlignFlexStart;
			case FlexAlign::End:          return YGAlignFlexEnd;
			case FlexAlign::Center:       return YGAlignCenter;
			case FlexAlign::Stretch:      return YGAlignStretch;
			case FlexAlign::Baseline:     return YGAlignBaseline;
			case FlexAlign::SpaceBetween: return YGAlignSpaceBetween;
			case FlexAlign::SpaceAround:  return YGAlignSpaceAround;
			case FlexAlign::Auto:
			default:                      return YGAlignAuto;
			}
		};
		YGNodeStyleSetAlignItems(node, toYogaAlign(m_alignItems));
		YGNodeStyleSetAlignContent(node, toYogaAlign(m_alignContent));
		YGNodeStyleSetGap(node, YGGutterRow, m_rowGap);
		YGNodeStyleSetGap(node, YGGutterColumn, m_columnGap);

		// 叠加模式：所有子元素绝对定位并铺满容器（旧 FrameLayout 的等价物）
		const size_t childCount = YGNodeGetChildCount(node);
		for (size_t i = 0; i < childCount; ++i)
		{
			YGNodeRef child = YGNodeGetChild(node, i);
			if (m_overlay)
			{
				YGNodeStyleSetPositionType(child, YGPositionTypeAbsolute);
				YGNodeStyleSetPosition(child, YGEdgeLeft, 0.0f);
				YGNodeStyleSetPosition(child, YGEdgeTop, 0.0f);
				YGNodeStyleSetPosition(child, YGEdgeRight, 0.0f);
				YGNodeStyleSetPosition(child, YGEdgeBottom, 0.0f);
			}
			else
			{
				// 关闭叠加时还原为普通 flex 子项，否则会残留绝对定位
				YGNodeStyleSetPositionType(child, YGPositionTypeRelative);
				YGNodeStyleSetPosition(child, YGEdgeLeft, YGUndefined);
				YGNodeStyleSetPosition(child, YGEdgeTop, YGUndefined);
				YGNodeStyleSetPosition(child, YGEdgeRight, YGUndefined);
				YGNodeStyleSetPosition(child, YGEdgeBottom, YGUndefined);
			}
		}
	}
} // namespace gui
