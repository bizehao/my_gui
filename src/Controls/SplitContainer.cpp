#include "gui/Controls/SplitContainer.h"

// ShapeVisual.Shapes() 是 IVector，Append 需要集合头
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

#include "gui/Util/Colors.h"
#include "gui/Theme/Fluent.h"

#include <algorithm>
#include <cmath>

namespace gui
{
	RegisterControl(SplitContainer)
	namespace
	{
		/// 分隔条粗细：常态 1px 细线，悬停 / 拖动加粗到 2px（见 Fluent.h）
		float SplitterThickness(bool dragging, bool hovered)
		{
			if (dragging)
			{
				return fluent::SplitterThicknessPressed;
			}
			return hovered ? fluent::SplitterThicknessPointerOver : fluent::SplitterThickness;
		}

		/// 分隔条配色：常态描边色，悬停较强描边色，拖动使用强调色
		Color SplitterColor(bool dragging, bool hovered)
		{
			if (dragging)
			{
				return fluent::SplitterFillPressed;
			}
			return hovered ? fluent::SplitterFillPointerOver : fluent::SplitterFill;
		}
	} // namespace

	//====================================================================
	// 依赖属性
	//====================================================================
	// 值一律以依赖属性为准，不再另存成员副本；夹紧 / 派生逻辑写在变更回调里，
	// 这样通过标记语言、主题资源或 dsl 写入的路径行为一致。

	const DependencyProperty &SplitContainer::OrientationProperty =
		DependencyProperty::Register<gui::Orientation, SplitContainer>(L"Orientation", gui::Orientation::Horizontal,
			[](DependencyObject &d, const DependencyPropertyChangedEventArgs &)
			{
				auto &c = static_cast<SplitContainer &>(d);
				c.SyncLayoutStyle();
				c.ApplyPaneSizes();
				c.InvalidateLayout();
				c.UpdateSplitterVisual();
			});

	const DependencyProperty &SplitContainer::SplitOffsetProperty =
		DependencyProperty::Register<float, SplitContainer>(L"SplitOffset", 240.0f,
			[](DependencyObject &d, const DependencyPropertyChangedEventArgs &e)
			{
				auto &c = static_cast<SplitContainer &>(d);
				const float requested = std::any_cast<float>(e.NewValue);
				const float clamped = c.ClampOffset(requested);
				if (clamped != requested)
				{
					c.SetValue(SplitOffsetProperty, clamped);
					return;
				}
				c.ApplyPaneSizes();
				c.UpdateSplitterVisual();
				c.InvalidateLayout();
			});

	const DependencyProperty &SplitContainer::SplitterWidthProperty =
		DependencyProperty::Register<float, SplitContainer>(L"SplitterWidth", 4.0f,
			[](DependencyObject &d, const DependencyPropertyChangedEventArgs &e)
			{
				auto &c = static_cast<SplitContainer &>(d);
				const float requested = std::any_cast<float>(e.NewValue);
				const float clamped = std::max(1.0f, requested);
				if (clamped != requested)
				{
					c.SetValue(SplitterWidthProperty, clamped);
					return;
				}
				// 分隔条变粗后可用区间变窄，重新夹紧当前位置
				c.SetValue(SplitOffsetProperty, c.ClampOffset(c.SplitOffset()));
				c.ApplyPaneSizes();
				c.UpdateSplitterVisual();
				c.InvalidateLayout();
			});

	const DependencyProperty &SplitContainer::MinPane1LengthProperty =
		DependencyProperty::Register<float, SplitContainer>(L"MinPane1Length", 80.0f,
			[](DependencyObject &d, const DependencyPropertyChangedEventArgs &e)
			{
				auto &c = static_cast<SplitContainer &>(d);
				const float requested = std::any_cast<float>(e.NewValue);
				const float clamped = std::max(0.0f, requested);
				if (clamped != requested)
				{
					c.SetValue(MinPane1LengthProperty, clamped);
					return;
				}
				// 最小值变化后第一栏可能已经越界，重新夹紧
				c.SetValue(SplitOffsetProperty, c.ClampOffset(c.SplitOffset()));
			});

	const DependencyProperty &SplitContainer::MinPane2LengthProperty =
		DependencyProperty::Register<float, SplitContainer>(L"MinPane2Length", 80.0f,
			[](DependencyObject &d, const DependencyPropertyChangedEventArgs &e)
			{
				auto &c = static_cast<SplitContainer &>(d);
				const float requested = std::any_cast<float>(e.NewValue);
				const float clamped = std::max(0.0f, requested);
				if (clamped != requested)
				{
					c.SetValue(MinPane2LengthProperty, clamped);
					return;
				}
				c.SetValue(SplitOffsetProperty, c.ClampOffset(c.SplitOffset()));
			});

	SplitContainer::SplitContainer()
	{
		// 面板超出边界时由容器裁剪，避免拖动 / 缩小时画到外面
		ClipToBounds(true);
		SyncLayoutStyle();
	}

	SplitContainer::~SplitContainer() = default;

	//====================================================================
	// 面板
	//====================================================================

	bool SplitContainer::TryAddChild(std::shared_ptr<Control> child)
	{
		if (!child)
		{
			return false;
		}
		// 标记语言按文档顺序喂子元素：第一个进第一栏，第二个进第二栏
		if (!m_pane1 && child != m_pane2)
		{
			Pane1(std::move(child));
			return true;
		}
		if (!m_pane2 && child != m_pane1)
		{
			Pane2(std::move(child));
			return true;
		}
		return false;
	}

	void SplitContainer::Pane1(std::shared_ptr<Control> pane)
	{
		if (m_pane1 == pane)
		{
			return;
		}
		// 先摘掉旧面板，避免它仍挂在 Yoga / 视觉树上就被释放
		if (m_pane1)
		{
			UnlinkChild(*m_pane1);
		}
		m_pane1 = std::move(pane);
		RebuildPanes();
		ApplyPaneSizes();
		InvalidateLayout();
	}

	void SplitContainer::Pane2(std::shared_ptr<Control> pane)
	{
		if (m_pane2 == pane)
		{
			return;
		}
		if (m_pane2)
		{
			UnlinkChild(*m_pane2);
		}
		m_pane2 = std::move(pane);
		RebuildPanes();
		ApplyPaneSizes();
		InvalidateLayout();
	}

	void SplitContainer::RebuildPanes()
	{
		// Yoga 子列表是子控件的唯一来源：未挂载时也要先建关系，
		// 挂载后由 ContentControl::OnAttached 按该顺序统一挂接视觉。
		if (m_pane1)
		{
			UnlinkChild(*m_pane1);
		}
		if (m_pane2)
		{
			UnlinkChild(*m_pane2);
		}
		if (m_pane1)
		{
			LinkChild(*m_pane1);
		}
		if (m_pane2)
		{
			LinkChild(*m_pane2);
		}
	}

	//====================================================================
	// 方向 / 指标
	//====================================================================

	void SplitContainer::Orientation(gui::Orientation value)
	{
		SetValue(OrientationProperty, value);
	}

	void SplitContainer::SplitOffset(float value)
	{
		SetValue(SplitOffsetProperty, value);
	}

	void SplitContainer::SplitterWidth(float value)
	{
		SetValue(SplitterWidthProperty, value);
	}

	void SplitContainer::MinPane1Length(float value)
	{
		SetValue(MinPane1LengthProperty, value);
	}

	void SplitContainer::MinPane2Length(float value)
	{
		SetValue(MinPane2LengthProperty, value);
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
		return IsHorizontal() ? m_contentBounds.X : m_contentBounds.Y;
	}

	float SplitContainer::ClampOffset(float value) const
	{
		const float min1 = std::max(0.0f, MinPane1Length());
		const float total = ContentLength();
		if (total <= 0.0f)
		{
			return std::max(min1, value);
		}
		const float max1 = std::max(min1,
			total - SplitterWidth() - std::max(0.0f, MinPane2Length()));
		return std::clamp(value, min1, max1);
	}

	void SplitContainer::ApplyPaneSizes()
	{
		// 主方向尺寸通过子控件的依赖属性同步到 Yoga。
		if (m_pane1)
		{
			if (IsHorizontal())
			{
				m_pane1->Width(DimensionValue::Point(SplitOffset()));
				m_pane1->Height(DimensionValue::Auto());
			}
			else
			{
				m_pane1->Height(DimensionValue::Point(SplitOffset()));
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

	void SplitContainer::SyncLayoutStyle()
	{
		const YGNodeRef node = YogaNode();
		YGNodeStyleSetFlexDirection(node,
			IsHorizontal() ? YGFlexDirectionRow : YGFlexDirectionColumn);
		// 面板在交叉轴上铺满
		YGNodeStyleSetAlignItems(node, YGAlignStretch);
	}

	void SplitContainer::OnLayoutApplied()
	{
		// 容器尺寸变化后夹紧分隔位置（窗口缩小时不允许第一栏 / 第二栏被挤没）。
		// 写入同值时依赖属性不会触发变更回调，稳态下这里没有额外开销。
		SetValue(SplitOffsetProperty, ClampOffset(SplitOffset()));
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
		const float originX = DipToPx(m_contentBounds.X, scale);
		const float originY = DipToPx(m_contentBounds.Y, scale);
		const float thickness = SplitterThickness(m_dragging, m_hoverSplitter);

		m_splitterBrush.Color(SplitterColor(m_dragging, m_hoverSplitter));
		m_splitterVisual.Size({ static_cast<float>(ActualWidth()) * scale,
			static_cast<float>(ActualHeight()) * scale });

		const float radius = thickness * 0.5f * scale;
		if (IsHorizontal())
		{
			const float x = originX + (SplitOffset() - thickness * 0.5f) * scale;
			m_splitterGeometry.Size({ thickness * scale, static_cast<float>(content.Height) * scale });
			m_splitterGeometry.Offset({ x, originY });
		}
		else
		{
			const float y = originY + (SplitOffset() - thickness * 0.5f) * scale;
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
		const float center = ContentOriginMain() + SplitOffset();
		const float half = std::max(SplitterWidth() * 0.5f, fluent::SplitterHitSize * 0.5f);
		return std::abs(main - center) <= half;
	}

	Control *SplitContainer::HitTest(Point pointInRoot)
	{
		if (Visibility() == gui::Visibility::Collapsed || !IsHitTestVisible())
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

	void SplitContainer::OnPointerExited()
	{
		Control::OnPointerExited();

		// 指针离开（例如移到某一栏内容上）：分隔条悬停态复位，光标随之恢复
		if (m_hoverSplitter)
		{
			m_hoverSplitter = false;
			UpdateSplitterVisual();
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
