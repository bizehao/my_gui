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
		m_spatialIndexDirty = true;
		InvalidateHitOrder();

		Control& added = *m_children.back();

		AttachChild(added);

		// 叠加模式下新加入的子元素也要立即绝对定位铺满
		if (m_overlay)
		{
			OnPrepareLayout();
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
				m_spatialIndexDirty = true;
				InvalidateHitOrder();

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
		m_spatialIndexDirty = true;
		InvalidateHitOrder();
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

		// 子元素多时用四叉树先筛出包含该点的候选，避免逐个子元素做坐标换算
		if (m_children.size() >= kSpatialIndexThreshold)
		{
			RebuildSpatialIndexIfNeeded();

			// 转到 Panel 内容区本地坐标（子元素 m_bounds 的坐标系）：
			// 先切到 Panel 边框盒本地，再扣掉 border + padding
			const Point local = PointFromRoot(pointInRoot);
			const Point contentPoint{
				local.X - BorderThickness() - m_padding.Left,
				local.Y - BorderThickness() - m_padding.Top };

			m_hitCandidates.clear();
			m_spatialIndex.Query(contentPoint, m_hitCandidates);

			// 按 (ZIndex, 添加顺序) 升序重排候选，再从顶到底逐个确认
			std::sort(m_hitCandidates.begin(), m_hitCandidates.end(),
				[this](std::size_t a, std::size_t b)
				{
					const int za = m_children[a]->ZIndex();
					const int zb = m_children[b]->ZIndex();
					return za != zb ? za < zb : a < b;
				});
			for (auto it = m_hitCandidates.rbegin(); it != m_hitCandidates.rend(); ++it)
			{
				if (Control* hit = m_children[*it]->HitTest(pointInRoot))
				{
					return hit;
				}
			}
			return Control::HitTest(pointInRoot);
		}

		// 从顶层（命中顺序末尾）到底层逐个尝试
		const std::vector<std::size_t>& order = HitOrder();
		for (auto it = order.rbegin(); it != order.rend(); ++it)
		{
			if (Control* hit = m_children[*it]->HitTest(pointInRoot))
			{
				return hit;
			}
		}

		return Control::HitTest(pointInRoot);
	}

	const std::vector<std::size_t>& Panel::HitOrder()
	{
		if (!m_hitOrderDirty)
		{
			return m_hitOrder;
		}
		m_hitOrderDirty = false;

		m_hitOrder.resize(m_children.size());
		for (std::size_t i = 0; i < m_hitOrder.size(); ++i)
		{
			m_hitOrder[i] = i;
		}
		// 稳定排序：ZIndex 相同时保持添加顺序（后添加者在上层）
		std::stable_sort(m_hitOrder.begin(), m_hitOrder.end(),
			[this](std::size_t a, std::size_t b) {
				return m_children[a]->ZIndex() < m_children[b]->ZIndex();
			});
		return m_hitOrder;
	}

	//====================================================================
	// 命中测试四叉树
	//====================================================================

	void Panel::OnLayoutApplied()
	{
		// 子元素边框盒已在本次布局中更新完毕，命中索引失效
		m_spatialIndexDirty = true;
	}

	void Panel::OnChildZIndexChanged(Control& child)
	{
		InvalidateHitOrder();
		ContentControl::OnChildZIndexChanged(child);
	}

	void Panel::RebuildSpatialIndexIfNeeded()
	{
		if (!m_spatialIndexDirty)
		{
			return;
		}
		m_spatialIndexDirty = false;

		std::vector<Rect> rects;
		rects.reserve(m_children.size());
		for (const auto& child : m_children)
		{
			const Point offset = child->ActualOffset();
			rects.push_back(Rect{
				offset.X, offset.Y,
				static_cast<float>(child->ActualWidth()),
				static_cast<float>(child->ActualHeight()) });
		}
		m_spatialIndex.Build(rects);
	}

	bool Panel::ChildQuadTree::ContainsPoint(const Rect& rect, Point point) noexcept
	{
		return point.X >= rect.X && point.X <= rect.X + rect.Width &&
			point.Y >= rect.Y && point.Y <= rect.Y + rect.Height;
	}

	bool Panel::ChildQuadTree::ContainsRect(const Rect& outer, const Rect& inner) noexcept
	{
		return inner.X >= outer.X && inner.Y >= outer.Y &&
			inner.X + inner.Width <= outer.X + outer.Width &&
			inner.Y + inner.Height <= outer.Y + outer.Height;
	}

	void Panel::ChildQuadTree::Build(const std::vector<Rect>& rects)
	{
		m_rects = rects;
		m_root.reset();

		// 根节点取所有有效边框盒的并集
		bool hasAny = false;
		float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
		for (const Rect& rect : m_rects)
		{
			if (rect.Width <= 0.0f || rect.Height <= 0.0f)
			{
				continue;
			}
			if (!hasAny)
			{
				minX = rect.X;
				minY = rect.Y;
				maxX = rect.X + rect.Width;
				maxY = rect.Y + rect.Height;
				hasAny = true;
			}
			else
			{
				minX = std::min(minX, rect.X);
				minY = std::min(minY, rect.Y);
				maxX = std::max(maxX, rect.X + rect.Width);
				maxY = std::max(maxY, rect.Y + rect.Height);
			}
		}

		if (!hasAny)
		{
			return;
		}

		m_root = std::make_unique<Node>();
		m_root->bounds = Rect{ minX, minY, maxX - minX, maxY - minY };
		for (std::size_t i = 0; i < m_rects.size(); ++i)
		{
			if (m_rects[i].Width > 0.0f && m_rects[i].Height > 0.0f)
			{
				Insert(*m_root, i, 0);
			}
		}
	}

	void Panel::ChildQuadTree::Subdivide(Node& node)
	{
		const Rect bounds = node.bounds;
		const float halfWidth = bounds.Width * 0.5f;
		const float halfHeight = bounds.Height * 0.5f;

		const Rect quadrants[4] = {
			{ bounds.X, bounds.Y, halfWidth, halfHeight },                                      // 左上
			{ bounds.X + halfWidth, bounds.Y, halfWidth, halfHeight },                          // 右上
			{ bounds.X, bounds.Y + halfHeight, halfWidth, halfHeight },                         // 左下
			{ bounds.X + halfWidth, bounds.Y + halfHeight, halfWidth, halfHeight } };           // 右下

		for (int i = 0; i < 4; ++i)
		{
			node.children[i] = std::make_unique<Node>();
			node.children[i]->bounds = quadrants[i];
		}
		node.leaf = false;
	}

	void Panel::ChildQuadTree::Insert(Node& node, std::size_t index, int depth)
	{
		const Rect& rect = m_rects[index];

		// 已细分的节点：能完整放进某个象限就下放，否则留在本节点
		if (!node.leaf)
		{
			for (auto& child : node.children)
			{
				if (child && ContainsRect(child->bounds, rect))
				{
					Insert(*child, index, depth + 1);
					return;
				}
			}
			node.items.push_back(index);
			return;
		}

		node.items.push_back(index);

		// 叶子超容量则细分后重新分配
		if (node.items.size() > kLeafCapacity && depth < kMaxDepth &&
			node.bounds.Width >= kMinNodeSize && node.bounds.Height >= kMinNodeSize)
		{
			Subdivide(node);
			std::vector<std::size_t> moved = std::move(node.items);
			node.items.clear();
			for (std::size_t movedIndex : moved)
			{
				Insert(node, movedIndex, depth);
			}
		}
	}

	void Panel::ChildQuadTree::QueryNode(const Node& node, Point point,
	                                     const std::vector<Rect>& rects, std::vector<std::size_t>& out)
	{
		if (!ContainsPoint(node.bounds, point))
		{
			return;
		}

		for (std::size_t index : node.items)
		{
			if (ContainsPoint(rects[index], point))
			{
				out.push_back(index);
			}
		}

		if (node.leaf)
		{
			return;
		}
		for (const auto& child : node.children)
		{
			if (child)
			{
				QueryNode(*child, point, rects, out);
			}
		}
	}

	void Panel::ChildQuadTree::Query(Point point, std::vector<std::size_t>& out) const
	{
		if (m_root)
		{
			QueryNode(*m_root, point, m_rects, out);
		}
	}

	//====================================================================
	// Flex 容器属性
	//====================================================================

	void Panel::FlexDirection(gui::FlexDirection value)
	{
		if (m_flexDirection == value) return;
		m_flexDirection = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::Wrap(FlexWrap value)
	{
		if (m_wrap == value) return;
		m_wrap = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::JustifyContent(FlexJustify value)
	{
		if (m_justify == value) return;
		m_justify = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::AlignItems(FlexAlign value)
	{
		if (m_alignItems == value) return;
		m_alignItems = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::AlignContent(FlexAlign value)
	{
		if (m_alignContent == value) return;
		m_alignContent = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::RowGap(float value)
	{
		const float clamped = std::max(0.0f, value);
		if (m_rowGap == clamped) return;
		m_rowGap = clamped;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::ColumnGap(float value)
	{
		const float clamped = std::max(0.0f, value);
		if (m_columnGap == clamped) return;
		m_columnGap = clamped;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	void Panel::Overlay(bool value)
	{
		if (m_overlay == value) return;
		m_overlay = value;
		// 派生样式统一在 Control::OnPrepareLayout（布局前）写回 Yoga
		InvalidateMeasure();
	}

	std::span<const std::shared_ptr<Control>> Panel::Children() const
	{
		return std::span<const std::shared_ptr<Control>>{m_children};
	}

	void Panel::OnPrepareLayout()
	{
		const YGNodeRef node = YogaNode();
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
			case FlexAlign::SpaceEvenly:  return YGAlignSpaceEvenly;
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
