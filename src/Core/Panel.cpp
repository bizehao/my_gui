#include "gui/Core/Panel.h"
#include "YogaFlex.h"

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
		// Yoga 默认间距未定义，显式对齐依赖属性的零间距默认值。
		YGNodeStyleSetGap(YogaNode(), YGGutterRow, 0.0f);
		YGNodeStyleSetGap(YogaNode(), YGGutterColumn, 0.0f);
	}

	//====================================================================
	// 子元素
	//====================================================================

	void Panel::AddChild(std::shared_ptr<Control> child)
	{
		if (!child || child.get() == this || child->IsAttached())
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

		AttachChild(*m_children.back());
		InvalidateLayout();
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

				InvalidateLayout();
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
		InvalidateLayout();
	}

	std::span<const std::shared_ptr<Control>> Panel::Children() const
	{
		return std::span<const std::shared_ptr<Control>>{m_children};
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
		if (EffectiveDisplay() == gui::DisplayMode::None || !IsHitTestVisible())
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
				local.X - m_contentBounds.X,
				local.Y - m_contentBounds.Y };

			m_hitCandidates.clear();
			m_spatialIndex.Query(contentPoint, m_hitCandidates);
			m_hitCandidates.insert(m_hitCandidates.end(), m_contentsChildren.begin(), m_contentsChildren.end());

			// 按 (ZIndex, 添加顺序) 升序重排候选，再从顶到底逐个确认
			std::sort(m_hitCandidates.begin(), m_hitCandidates.end(),
				[this](std::size_t a, std::size_t b)
				{
					const int za = m_children[a]->ZIndex();
					const int zb = m_children[b]->ZIndex();
					return za != zb ? za < zb : a < b;
				});
			m_hitCandidates.erase(std::unique(m_hitCandidates.begin(), m_hitCandidates.end()), m_hitCandidates.end());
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
		m_contentsChildren.clear();
		for (const auto& child : m_children)
		{
			if (child->EffectiveDisplay() == gui::DisplayMode::Contents)
			{
				m_contentsChildren.push_back(rects.size());
			}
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
	// 容器属性
	//====================================================================

	const DependencyProperty& Panel::OverflowProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Overflow, Panel>(
			L"Overflow", gui::Overflow::Hidden, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				const gui::Overflow overflow = panel.Overflow();
				YGNodeStyleSetOverflow(panel.YogaNode(), detail::ToYogaOverflow(overflow));
				panel.InvalidateLayout();
				panel.ClipToBounds(overflow != gui::Overflow::Visible);
			});
		return p;
	}

	void Panel::Overflow(gui::Overflow value) { SetValue(OverflowProperty(), value); }
	gui::Overflow Panel::Overflow() const { return GetValue<gui::Overflow>(OverflowProperty()); }

	//====================================================================
	// Flex 容器属性
	//====================================================================

	const DependencyProperty& Panel::FlexDirectionProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::FlexDirection, Panel>(
			L"FlexDirection", gui::FlexDirection::Column, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetFlexDirection(panel.YogaNode(), detail::ToYogaFlexDirection(panel.FlexDirection()));
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::FlexDirection(gui::FlexDirection value)
	{
		SetValue(FlexDirectionProperty(), value);
	}
	gui::FlexDirection Panel::FlexDirection() const { return GetValue<gui::FlexDirection>(FlexDirectionProperty()); }

	const DependencyProperty& Panel::WrapProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<FlexWrap, Panel>(
			L"Wrap", FlexWrap::NoWrap, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetFlexWrap(panel.YogaNode(), detail::ToYogaWrap(panel.Wrap()));
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::Wrap(FlexWrap value)
	{
		SetValue(WrapProperty(), value);
	}
	FlexWrap Panel::Wrap() const { return GetValue<FlexWrap>(WrapProperty()); }

	const DependencyProperty& Panel::JustifyContentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<FlexJustify, Panel>(
			L"JustifyContent", FlexJustify::Start, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetJustifyContent(panel.YogaNode(), detail::ToYogaJustify(panel.JustifyContent()));
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::JustifyContent(FlexJustify value)
	{
		SetValue(JustifyContentProperty(), value);
	}
	FlexJustify Panel::JustifyContent() const { return GetValue<FlexJustify>(JustifyContentProperty()); }

	const DependencyProperty& Panel::AlignItemsProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<FlexAlign, Panel>(
			L"AlignItems", FlexAlign::Stretch, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetAlignItems(panel.YogaNode(), detail::ToYogaAlign(panel.AlignItems()));
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::AlignItems(FlexAlign value)
	{
		SetValue(AlignItemsProperty(), value);
	}
	FlexAlign Panel::AlignItems() const { return GetValue<FlexAlign>(AlignItemsProperty()); }

	const DependencyProperty& Panel::AlignContentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<FlexAlign, Panel>(
			L"AlignContent", FlexAlign::Start, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetAlignContent(panel.YogaNode(), detail::ToYogaAlign(panel.AlignContent()));
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::AlignContent(FlexAlign value)
	{
		SetValue(AlignContentProperty(), value);
	}
	FlexAlign Panel::AlignContent() const { return GetValue<FlexAlign>(AlignContentProperty()); }

	const DependencyProperty& Panel::RowGapProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Panel>(
			L"RowGap", 0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetGap(panel.YogaNode(), YGGutterRow, panel.RowGap());
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::RowGap(float value)
	{
		SetValue(RowGapProperty(), std::max(0.0f, value));
	}
	float Panel::RowGap() const { return std::max(0.0f, GetValue<float>(RowGapProperty())); }

	const DependencyProperty& Panel::ColumnGapProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Panel>(
			L"ColumnGap", 0.0f, [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& panel = static_cast<Panel&>(sender);
				YGNodeStyleSetGap(panel.YogaNode(), YGGutterColumn, panel.ColumnGap());
				panel.InvalidateLayout();
			});
		return p;
	}

	void Panel::ColumnGap(float value)
	{
		SetValue(ColumnGapProperty(), std::max(0.0f, value));
	}
	float Panel::ColumnGap() const { return std::max(0.0f, GetValue<float>(ColumnGapProperty())); }
} // namespace gui
