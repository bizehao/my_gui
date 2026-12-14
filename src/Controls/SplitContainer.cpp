#include "gui/Controls/SplitContainer.h"

// ShapeVisual.Shapes() 是 IVector，Append 需要集合头
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

#include "gui/Util/Colors.h"

#include <algorithm>
#include <cmath>

namespace gui
{
	namespace
	{
		// 分隔条外观：静止是一条细线，悬停 / 拖动时加粗变深
		constexpr float kRestThickness = 1.0f;
		constexpr float kActiveThickness = 4.0f;
		/// 命中容差（DIP）：即使静止时只有 1px，也留出足够的抓取区域
		constexpr float kHitSlop = 4.0f;

		Color SplitterColor(bool dragging, bool hovered)
		{
			if (dragging)
			{
				return Color{ 0x59, 0x00, 0x00, 0x00 };
			}
			if (hovered)
			{
				return Color{ 0x33, 0x00, 0x00, 0x00 };
			}
			return Color{ 0x14, 0x00, 0x00, 0x00 };
		}
	} // namespace

	SplitContainer::SplitContainer()
	{
		// 面板超出边界时由容器裁剪，避免拖动 / 缩小时画到外面
		ClipToBounds(true);
	}

	SplitContainer::~SplitContainer() = default;

	//====================================================================
	// 面板
	//====================================================================

	void SplitContainer::Pane1(std::shared_ptr<Control> pane)
	{
		if (m_pane1 == pane)
		{
			return;
		}
		// 先摘掉旧面板，避免它仍挂在 Yoga / 视觉树上就被释放
		if (IsAttached() && m_pane1 && m_pane1->Parent() == this)
		{
			DetachChild(*m_pane1);
		}
		m_pane1 = std::move(pane);
		SyncChildren();
		RebuildPanes();
		ApplyPaneSizes();
		InvalidateMeasure();
	}

	void SplitContainer::Pane2(std::shared_ptr<Control> pane)
	{
		if (m_pane2 == pane)
		{
			return;
		}
		if (IsAttached() && m_pane2 && m_pane2->Parent() == this)
		{
			DetachChild(*m_pane2);
		}
		m_pane2 = std::move(pane);
		SyncChildren();
		RebuildPanes();
		ApplyPaneSizes();
		InvalidateMeasure();
	}

	void SplitContainer::SyncChildren()
	{
		m_childrenCache.clear();
		if (m_pane1)
		{
			m_childrenCache.push_back(m_pane1);
		}
		if (m_pane2)
		{
			m_childrenCache.push_back(m_pane2);
		}
	}

	void SplitContainer::RebuildPanes()
	{
		if (!IsAttached())
		{
			// 未挂载时由 ContentControl::OnAttached 按 Children() 顺序统一挂接
			return;
		}
		// 保证 Yoga 子节点顺序固定为 pane1 → pane2
		if (m_pane1 && m_pane1->Parent() == this)
		{
			DetachChild(*m_pane1);
		}
		if (m_pane2 && m_pane2->Parent() == this)
		{
			DetachChild(*m_pane2);
		}
		if (m_pane1)
		{
			AttachChild(*m_pane1);
		}
		if (m_pane2)
		{
			AttachChild(*m_pane2);
		}
	}

	std::span<const std::shared_ptr<Control>> SplitContainer::Children() const
	{
		return std::span<const std::shared_ptr<Control>>{ m_childrenCache };
	}

	//====================================================================
	// 方向 / 指标
	//====================================================================

	void SplitContainer::Orientation(gui::Orientation value)
	{
		if (m_orientation == value)
		{
			return;
		}
		m_orientation = value;
		ApplyPaneSizes();
		InvalidateMeasure();
		UpdateSplitterVisual();
	}

	void SplitContainer::SplitOffset(float value)
	{
		const float clamped = ClampOffset(value);
		if (std::abs(clamped - m_splitOffset) < 0.01f)
		{
			return;
		}
		m_splitOffset = clamped;
		ApplyPaneSizes();
		UpdateSplitterVisual();
		InvalidateMeasure();
	}

	void SplitContainer::SplitterWidth(float value)
	{
		const float clamped = std::max(1.0f, value);
		if (std::abs(clamped - m_splitterWidth) < 0.01f)
		{
			return;
		}
		m_splitterWidth = clamped;
		m_splitOffset = ClampOffset(m_splitOffset);
		ApplyPaneSizes();
		UpdateSplitterVisual();
		InvalidateMeasure();
	}

	void SplitContainer::MinPane1Length(float value)
	{
		m_minPane1Length = std::max(0.0f, value);
		SplitOffset(m_splitOffset);
	}

	void SplitContainer::MinPane2Length(float value)
	{
		m_minPane2Length = std::max(0.0f, value);
		SplitOffset(m_splitOffset);
	}

	//====================================================================
	// 布局
	//====================================================================

	float SplitContainer::ContentLength() const
	{
		const Size content = ContentSize();
		const float length = IsHorizontal()
			? static_cast<float>(content.Width)
			: static_cast<float>(content.Height);
		return std::max(0.0f, length);
	}

	float SplitContainer::ContentOriginMain() const
	{
		const float border = BorderThickness();
		return border + (IsHorizontal() ? m_padding.Left : m_padding.Top);
	}

	float SplitContainer::ClampOffset(float value) const
	{
		const float min1 = std::max(0.0f, m_minPane1Length);
		const float total = ContentLength();
		if (total <= 0.0f)
		{
			return std::max(min1, value);
		}
		const float max1 = std::max(min1,
			total - m_splitterWidth - std::max(0.0f, m_minPane2Length));
		return std::clamp(value, min1, max1);
	}

	void SplitContainer::ApplyPaneSizes()
	{
		// 主方向尺寸写在子控件的依赖属性上：Yoga 样式由子控件自己的
		// OnPrepareLayout 落盘（宿主是父先子后的先序遍历，直接写子 Yoga 节点会被覆盖）
		if (m_pane1)
		{
			if (IsHorizontal())
			{
				m_pane1->Width(DimensionValue::Point(m_splitOffset));
				m_pane1->Height(DimensionValue::Auto());
			}
			else
			{
				m_pane1->Height(DimensionValue::Point(m_splitOffset));
				m_pane1->Width(DimensionValue::Auto());
			}
			m_pane1->FlexGrow(0.0f);
			m_pane1->FlexShrink(0.0f);
			m_pane1->FlexBasis(DimensionValue::Auto());
		}
		if (m_pane2)
		{
			m_pane2->FlexGrow(1.0f);
			m_pane2->FlexShrink(1.0f);
			m_pane2->FlexBasis(DimensionValue::Auto());
			if (IsHorizontal())
			{
				m_pane2->Width(DimensionValue::Auto());
			}
			else
			{
				m_pane2->Height(DimensionValue::Auto());
			}
		}
	}

	void SplitContainer::OnPrepareLayout()
	{
		Control::OnPrepareLayout();
		const YGNodeRef node = YogaNode();
		YGNodeStyleSetFlexDirection(node,
			IsHorizontal() ? YGFlexDirectionRow : YGFlexDirectionColumn);
		// 面板在交叉轴上铺满
		YGNodeStyleSetAlignItems(node, YGAlignStretch);
	}

	void SplitContainer::OnLayoutApplied()
	{
		// 容器尺寸变化后夹紧分隔位置（窗口缩小时不允许第一栏 / 第二栏被挤没）
		const float clamped = ClampOffset(m_splitOffset);
		if (std::abs(clamped - m_splitOffset) > 0.01f)
		{
			m_splitOffset = clamped;
			ApplyPaneSizes();
		}
		EnsureSplitterVisual();
		UpdateSplitterVisual();
	}

	void SplitContainer::OnAttached()
	{
		ContentControl::OnAttached();
		ApplyPaneSizes();
		EnsureSplitterVisual();
		UpdateSplitterVisual();
	}

	void SplitContainer::OnDetached()
	{
		// 视觉随宿主一起释放，这里只清掉引用，再次挂载时会重建
		m_splitterVisual = nullptr;
		m_splitterGeometry = nullptr;
		m_splitterBrush = nullptr;
		ContentControl::OnDetached();
	}

	//====================================================================
	// 分隔条视觉（叠在内容之上的合成图元）
	//====================================================================

	void SplitContainer::EnsureSplitterVisual()
	{
		if (m_splitterVisual || !m_elementVisual)
		{
			return;
		}
		auto compositor = m_elementVisual.Compositor();
		m_splitterVisual = compositor.CreateShapeVisual();
		m_splitterGeometry = compositor.CreateRoundedRectangleGeometry();
		m_splitterBrush = compositor.CreateColorBrush(SplitterColor(false, false));

		auto shape = compositor.CreateSpriteShape(m_splitterGeometry);
		shape.FillBrush(m_splitterBrush);
		m_splitterVisual.Shapes().Append(shape);

		// 必须盖在两个面板之上：插到 elementVisual 顶层（内容视觉是它的子视觉）
		m_elementVisual.Children().InsertAtTop(m_splitterVisual);
	}

	void SplitContainer::UpdateSplitterVisual()
	{
		if (!m_splitterVisual || !m_splitterGeometry || !m_splitterBrush)
		{
			return;
		}
		// 布局是 DIP，合成视觉是物理像素
		const float scale = DpiScale();
		const Size content = ContentSize();
		const float originX = (BorderThickness() + m_padding.Left) * scale;
		const float originY = (BorderThickness() + m_padding.Top) * scale;
		const float thickness = (m_dragging || m_hoverSplitter) ? kActiveThickness : kRestThickness;

		m_splitterBrush.Color(SplitterColor(m_dragging, m_hoverSplitter));
		m_splitterVisual.Size({ static_cast<float>(ActualWidth()) * scale,
			static_cast<float>(ActualHeight()) * scale });

		const float radius = thickness * 0.5f * scale;
		if (IsHorizontal())
		{
			const float x = originX + (m_splitOffset - thickness * 0.5f) * scale;
			m_splitterGeometry.Size({ thickness * scale, static_cast<float>(content.Height) * scale });
			m_splitterGeometry.Offset({ x, originY });
		}
		else
		{
			const float y = originY + (m_splitOffset - thickness * 0.5f) * scale;
			m_splitterGeometry.Size({ static_cast<float>(content.Width) * scale, thickness * scale });
			m_splitterGeometry.Offset({ originX, y });
		}
		m_splitterGeometry.CornerRadius({ radius, radius });
	}

	//====================================================================
	// 命中测试 / 指针
	//====================================================================

	bool SplitContainer::IsOnSplitter(const Point &local) const
	{
		const float main = IsHorizontal() ? local.X : local.Y;
		const float center = ContentOriginMain() + m_splitOffset;
		const float half = std::max(m_splitterWidth * 0.5f, kHitSlop);
		return std::abs(main - center) <= half;
	}

	Control *SplitContainer::HitTest(Point pointInRoot)
	{
		if (Visibility() != gui::Visibility::Visible || !IsHitTestVisible())
		{
			return nullptr;
		}

		const Point local = PointFromRoot(pointInRoot);
		const bool inside = local.X >= 0.0f && local.Y >= 0.0f &&
			local.X <= static_cast<float>(ActualWidth()) &&
			local.Y <= static_cast<float>(ActualHeight());
		if (!inside)
		{
			return nullptr;
		}

		// 分隔条优先由自身接收，否则按下会被下面的面板抢走
		if (IsOnSplitter(local))
		{
			return this;
		}

		// 后添加的 pane2 在上层，先测
		if (m_pane2)
		{
			if (Control *hit = m_pane2->HitTest(pointInRoot))
			{
				return hit;
			}
		}
		if (m_pane1)
		{
			if (Control *hit = m_pane1->HitTest(pointInRoot))
			{
				return hit;
			}
		}
		return Control::HitTest(pointInRoot);
	}

	HCURSOR SplitContainer::CursorOverride(Point pointInRoot) const
	{
		// 拖动中始终保持；悬停按传入的当前位置判断（不依赖 hover 缓存）
		if (!m_dragging && !IsOnSplitter(PointFromRoot(pointInRoot)))
		{
			return nullptr;
		}
		// 左右两栏拖宽度用 ↔，上下两栏拖高度用 ↕；系统共享光标句柄无需释放
		return ::LoadCursorW(nullptr, IsHorizontal() ? IDC_SIZEWE : IDC_SIZENS);
	}

	void SplitContainer::OnPointerPressed(PointerArgs &args)
	{
		if (IsOnSplitter(args.Position))
		{
			m_dragging = true;
			m_hoverSplitter = true;
			UpdateSplitterVisual();
			args.Handled = true;
		}
	}

	void SplitContainer::OnPointerMoved(PointerArgs &args)
	{
		Control::OnPointerMoved(args);

		if (m_dragging)
		{
			// 指针位置换算成第一栏长度（扣掉边框 + 内边距）
			const float main = IsHorizontal() ? args.Position.X : args.Position.Y;
			SplitOffset(main - ContentOriginMain());
			args.Handled = true;
			return;
		}

		const bool on = IsOnSplitter(args.Position);
		if (on != m_hoverSplitter)
		{
			m_hoverSplitter = on;
			UpdateSplitterVisual();
		}
	}

	void SplitContainer::OnPointerReleased(PointerArgs &args)
	{
		if (!m_dragging)
		{
			return;
		}
		m_dragging = false;
		m_hoverSplitter = IsOnSplitter(args.Position);
		UpdateSplitterVisual();
	}
} // namespace gui
