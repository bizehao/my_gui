#pragma once

#include "Types.h"
#include "Style.h"
#include "DependencyObject.h"

#include <winrt/Windows.UI.Composition.h>
#include "UiHost.h"
#include <memory>
#include <functional>
#include <limits>
#include <optional>

namespace gui
{
	/// 表示“未设置”，用于期望尺寸（等同 WinUI 的 Auto / NaN）
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	/// 表示“不限”，用于最大尺寸
	constexpr double PositiveInfinity = std::numeric_limits<double>::infinity();


	/// 控件基类，参考 WinUI3 的 Control。
	///
	/// 只描述“一个元素自身”：
	///   * 期望尺寸与尺寸约束（由父容器测量时读取）
	///   * Composition 视觉（呈现与合成）
	///   * 样式、命中测试、指针输入、失效调度
	///
	/// 不持有子元素，也不依赖任何布局引擎；实际位置/大小由父容器 Arrange 进来。
	/// 必须在 UI 线程使用。
	///
	/// 控件属性全部是依赖属性：值存放在 DependencyObject 的本地值表里，
	/// 描述符与元数据在 Control.cpp 末尾注册，变化回调负责触发布局/视觉失效。
	class Control : public DependencyObject, public std::enable_shared_from_this<Control>
	{
	public:
		Control();
		virtual ~Control();

		Control(const Control&) = delete;
		Control& operator=(const Control&) = delete;

		//==================== 依赖属性一览 ====================
		// 全部控件属性集中在这里，便于快速了解 Control 有哪些属性；
		// 注册、默认值与变化回调在 Control.cpp 末尾。

		// 尺寸约束
		static const DependencyProperty& PreferredWidthProperty();
		static const DependencyProperty& PreferredHeightProperty();
		static const DependencyProperty& MinWidthProperty();
		static const DependencyProperty& MinHeightProperty();
		static const DependencyProperty& MaxWidthProperty();
		static const DependencyProperty& MaxHeightProperty();

		// 对齐与外边距
		static const DependencyProperty& HorizontalAlignmentProperty();
		static const DependencyProperty& VerticalAlignmentProperty();
		static const DependencyProperty& MarginProperty();

		// 视觉样式
		static const DependencyProperty& VisibilityProperty();
		static const DependencyProperty& IsEnabledProperty();
		static const DependencyProperty& IsHitTestVisibleProperty();

		// 标识与内边距
		static const DependencyProperty& NameProperty();
		static const DependencyProperty& PaddingProperty();
		static const DependencyProperty& BorderThicknessProperty();
		static const DependencyProperty& ClipToBoundsProperty();
		static const DependencyProperty& CornerRadiusProperty();

		//==================== 尺寸约束 ====================

		/// 期望宽度，NaN/0 表示 Auto（由 MeasureOverride / 父容器决定）
		void PreferredWidth(double value);
		double PreferredWidth() const;

		/// 期望高度，NaN/0 表示 Auto（由 MeasureOverride / 父容器决定）
		void PreferredHeight(double value);
		double PreferredHeight() const;

		/// 最小宽度，默认 0
		void MinWidth(double value);
		double MinWidth() const;

		/// 最小高度，默认 0
		void MinHeight(double value);
		double MinHeight() const;

		/// 最大宽度，默认不限（PositiveInfinity）
		void MaxWidth(double value);
		double MaxWidth() const;

		/// 最大高度，默认不限（PositiveInfinity）
		void MaxHeight(double value);
		double MaxHeight() const;

		//==================== 对齐与外边距 ====================

		/// 水平对齐方式（在父容器分配的空间内如何对齐），默认 Stretch
		void HorizontalAlignment(gui::HorizontalAlignment value);
		gui::HorizontalAlignment HorizontalAlignment() const;

		/// 垂直对齐方式，默认 Stretch
		void VerticalAlignment(gui::VerticalAlignment value);
		gui::VerticalAlignment VerticalAlignment() const;

		/// 外边距（控件与父容器或兄弟元素之间的距离），默认 0
		void Margin(Thickness value);
		Thickness Margin() const;

		//==================== 视觉样式 ====================

		/// 控件可见性；Collapsed 不参与布局也不命中测试
		void Visibility(gui::Visibility value);
		gui::Visibility Visibility() const;

		/// 是否启用；禁用后不响应指针输入，默认 true
		void IsEnabled(bool value);
		bool IsEnabled() const;

		/// 是否参与命中测试，默认 true
		void IsHitTestVisible(bool value);
		bool IsHitTestVisible() const;

		//==================== 伪类与样式 ====================

		/// 当前伪类状态集合（PointerOver / Pressed / Disabled 的组合）
		PseudoClass PseudoClasses() const noexcept { return m_pseudoClasses; }

		/// 是否处于指定伪类
		bool HasPseudoClass(PseudoClass value) const noexcept
		{
			return PseudoClassContains(m_pseudoClasses, value);
		}

		/// 应用四态样式表。所有外观值只从样式解析：
		/// 命中状态 > Normal > 类型默认值，不保留独立属性或历史基线。
		void Style(ControlStyle style);
		const ControlStyle& Style() const noexcept { return m_style; }

		/// 是否已应用样式表
		bool HasStyle() const noexcept { return m_hasStyle; }

		//==================== 标识与内边距 ====================

		/// 控件名称（供父容器按名查找），默认空
		void Name(std::wstring value);
		std::wstring Name() const;

		/// 内边距（内容与控件边界之间的距离），默认 0
		void Padding(gui::Thickness value);
		gui::Thickness Padding() const;

		/// 边框厚度（等边，默认 0）。参与布局：扣入内容区、加回期望尺寸，
		/// 与 padding 同流，属于布局属性所以不放进伪类切换。
		void BorderThickness(float value);
		float BorderThickness() const;

		/// 是否把超出控件边界的内容裁掉，默认 false。
		/// 纯视觉属性，不影响布局；单独作为控件属性，不进伪类样式。
		void ClipToBounds(bool value);
		bool ClipToBounds() const;

		/// 圆角半径（DIP，默认 0）。纯视觉属性，不进伪类样式；超过短边一半会按一半钳制。
		void CornerRadius(float value);
		float CornerRadius() const;

		//==================== 测量与排列 ====================

		/// 最近一次测量的结果（Measure 阶段算出的期望尺寸）。
		/// 语义对齐 WinUI：**包含 Margin**，可直接当作该控件在父容器中占用的槽位尺寸。
		Size DesiredSize() const noexcept { return m_desiredSize; }

		/// 父控件；未挂载到父容器时为 nullptr
		Control* Parent() const noexcept { return m_parent; }

		/// 已排列的实际宽度（最近一次 Arrange 的结果），只读
		double ActualWidth() const noexcept { return m_bounds.Width; }
		/// 已排列的实际高度（最近一次 Arrange 的结果），只读
		double ActualHeight() const noexcept { return m_bounds.Height; }
		/// 已排列的实际位置（相对父容器，最近一次 Arrange 的结果），只读
		Point ActualOffset() const noexcept { return Point{ m_bounds.X, m_bounds.Y }; }

		/// 本控件本地坐标 → 根坐标：沿父链累加各控件相对父内容区的偏移与 padding
		Point PointToRoot(Point local) const;
		/// 根坐标 → 本控件本地坐标（PointToRoot 的逆变换）
		Point PointFromRoot(Point pointInRoot) const;

		/// 控件在屏幕上的位置（左上角 + 实际尺寸）。
		/// 已挂到窗口宿主时返回物理像素屏幕矩形；未挂载（无宿主）时返回 DIP 根坐标矩形。
		Rect Bound() const;

		/// 测量：把期望尺寸换算成约束，调用 MeasureOverride，返回期望尺寸。
		/// availableSize 是父容器分配的可用空间（含 margin 占位）；Margin 计入返回值。
		Size Measure(Size availableSize);

		/// 排列：finalRect 是父容器分配的槽位（含 margin）。
		/// 内部先扣掉 margin，再按 HorizontalAlignment / VerticalAlignment 在槽内定位，
		/// 最后以元素自身矩形调用 ArrangeBounds —— 语义对齐 WinUI FrameworkElement.ArrangeCore。
		/// 父容器只需按内容算法分配槽位，无需自己处理 margin 与对齐。
		void Arrange(Rect finalRect);

		/// 直接以 finalRect 作为控件自身（边框盒）矩形放置，不再应用 margin / 对齐。
		/// 供已自行完成外部定位的算法（如 FlexLayout 的 Yoga）使用。
		void ArrangeBounds(Rect finalRect);

		/// 渲染：入口点。自身脏则画自己的 surface，子树脏则遍历子元素，
		/// 两者互相独立——容器自己是否有自绘内容，不影响它是否要遍历子元素。
		void Render();

		/// 命中测试：传入相对根控件的坐标，命中返回 this（或递归命中的子元素），否则 nullptr。
		/// 容器类（Panel / ScrollView / Card）override 以递归命中子元素。
		virtual Control* HitTest(Point pointInRoot);

		//==================== 附加属性 / 行为 ====================

		/// 控件内容层的合成视觉；未挂载时为空。
		/// 附加属性可以通过它拿到视觉做动画，无需访问 Control 私有成员。
		const winrt::Windows::UI::Composition::ContainerVisual GetVisual() const
		{
			return m_contentVisual;
		}

		/// 伪类变化观察者（供附加属性 / 行为监听，例如悬停缩放）。
		/// 单槽位：后设置会覆盖前一个；传 nullptr 清除。
		void SetPseudoClassObserver(std::function<void(Control&, PseudoClass, bool)> observer);

		/// 内容区尺寸（DIP）：控件尺寸扣除 border 与 padding，与 contentVisual 一致。
		/// 自绘控件画到 contentVisual 时，坐标原点 (0,0) 即内容区左上角，直接用它做尺寸。
		Size ContentSize() const noexcept
		{
			const Thickness padding = Padding();
			const float border2 = BorderThickness() * 2.0f;
			return Size{
				std::max(0.0f, m_bounds.Width - border2 - padding.Left - padding.Right),
				std::max(0.0f, m_bounds.Height - border2 - padding.Top - padding.Bottom) };
		}

	protected:

		//==================== 挂载 ====================

		/// 挂到宿主上：创建视觉并触发首次布局/绘制
		void Attach(UiHost* host, winrt::Windows::UI::Composition::ContainerVisual visual);
		/// 从宿主摘除：释放视觉
		void Detach();

		bool IsAttached() const noexcept { return m_uiHost != nullptr; }

		//==================== Dirty 剪枝（性能优化）================

		/// 标记本控件需要重新 Measure，并冒泡到父容器
		void MarkMeasureDirty();
		/// 标记本控件需要重新 Arrange，并冒泡到父容器
		void MarkArrangeDirty();
		/// 标记本控件自身需要重新 Render（D2D 自绘内容）；同时让祖先知道有后代脏
		void MarkRenderDirty();

		/// 本控件或子树是否需要重新 Measure
		bool IsMeasureDirty() const noexcept { return m_measureDirty; }
		/// 本控件或子树是否需要重新 Arrange
		bool IsArrangeDirty() const noexcept { return m_arrangeDirty; }

		//---------------- 失效 ----------------

		/// 期望尺寸或布局相关属性变化，请求重新布局
		void InvalidateMeasure();
		/// 仅请求重新布局（Measure/Arrange），不触发 Render
		void InvalidateLayout();
		/// 仅请求重绘
		void InvalidateRender();

		/// 当前宿主的 DPI 缩放系数（dpi/96）；未挂载返回 1。
		/// 布局统一 DIP，绘制位图按物理像素，控件 Render 时把它传给 SurfaceDrawScope。
		float DpiScale() const noexcept;

		//==================== 命中测试与输入 ====================

		void RaisePointerPressed(PointerArgs& args);
		void RaisePointerMoved(PointerArgs& args);
		void RaisePointerReleased(PointerArgs& args);
		void RaisePointerWheel(PointerWheelArgs& args);

		//==================== 样式解析 ====================

		/// 设置 / 清除一个伪类，自动重新解析样式并请求重绘。
		/// IsEnabled(false) 会自动维护 Disabled；PointerOver / Pressed 由具体控件维护。
		void SetPseudoClass(PseudoClass value, bool on);

		//---------------- 子类实现 ----------------

		/// 根据可用空间计算期望尺寸；父容器通过 Measure 调用
		virtual Size MeasureOverride(Size availableSize);

		/// 排列传递的扩展点：在 finalSize（内容区尺寸，已扣除 padding）内定位子元素，
		/// 返回实际使用的内容尺寸。默认实现直接返回 finalSize；容器类（Panel）override
		/// 以驱动 Layout 排列子元素。
		virtual Size ArrangeOverride(Size finalSize);

		/// 渲染扩展点：只画本控件自己的 D2D 自绘内容（容器通常没有自绘内容）。
		///   * 基类默认空实现
		virtual void RenderOverride();

		/// 子元素渲染扩展点：容器 override 这里，遍历需要渲染的子元素。
		/// 与 RenderOverride 分开，容器即使自己也有 surface 绘制，
		/// 也能独立判断「自己要不要画」和「子孙要不要遍历」。
		virtual void DispatchRender();


		/// 递归操作整棵子树（Measure/Arrange/Render/InvalidateRenderSubtree），供宿主在 DPI 变化时调用。
		virtual void VisitTree(const std::function<void(Control&)>& visitor);


		/// 合成特效扩展点：SyncVisual 末尾调用，供子类同步额外的合成视觉（如 Card 的投影 / 毛玻璃）。
		virtual void SyncVisualEffectsOverride() {}

		virtual void OnAttached() {}
		virtual void OnDetached() {}

		/// 伪类状态变化通知。样式（背景 / 描边 / 圆角 / 透明度 / 裁剪）已由基类
		/// 同步到合成视觉，不触发 Render；若控件自绘内容依赖伪类（如文字 / 标记颜色），
		/// override 这里并自行调用 InvalidateRender。
		virtual void OnPseudoClassChanged(PseudoClass value, bool on) { (void)value; (void)on; }

		virtual void OnPointerPressed(PointerArgs& args) { (void)args; }
		/// 默认按本地坐标维护 PointerOver 伪类（容器可覆盖，但建议调用基类实现）
		virtual void OnPointerMoved(PointerArgs& args);
		virtual void OnPointerReleased(PointerArgs& args) { (void)args; }
		virtual void OnPointerWheel(PointerWheelArgs& args) { (void)args; }

		//==================== 键盘 / IME / 窗口焦点 ====================
		// 仅当控件通过 UiHost::SetKeyboardTarget 登记为键盘目标时才会收到这些回调；
		// TextBox 等输入控件在 focus() 里登记、blur() 里解除。
		virtual void OnKeyDown(UINT vk) { (void)vk; }
		virtual void OnChar(UINT code) { (void)code; }
		virtual void OnImeStart() {}
		/// 宿主窗口失焦时键盘目标一并失焦；控件自己要清掉选区、关光标闪烁。
		virtual void OnHostBlur() {}

		/// 样式属性统一解析：命中状态 > Normal > 类型默认值。
		template <typename T>
		T ResolveStyleProperty(std::optional<T> PseudoStyle::* property, T defaultValue) const noexcept
		{
			if (m_hasStyle)
			{
				if (const auto& value = ActivePseudoStyle().*property)
				{
					return *value;
				}
				if (const auto& value = m_style.normal.*property)
				{
					return *value;
				}
			}
			return defaultValue;
		}

	private:

		/// 按 ClipToBounds 与当前视觉尺寸设置 / 清除 elementVisual 的裁剪
		void SyncClip();
		/// 按 CornerRadius 与当前视觉尺寸设置圆角（超过短边一半时钳制）
		void SyncCornerRadius();
		void RaisePointer(PointerArgs& args, void (Control::* handler)(PointerArgs&));

		/// 按 Disabled > Pressed > PointerOver > Normal 取当前命中的样式
		const PseudoStyle& ActivePseudoStyle() const noexcept;

		/// 重新解析样式并同步到合成图元
		void ApplyStyle();

	protected:

		friend class ContentControl; // 内容容器基类：挂接子元素时需设置子控件的父指针并挂载其视觉
		friend class Window;
		friend class Dialog; // Dialog 与 Window 对齐，需要 Attach / MarkMeasureDirty / IsMeasureDirty 等受保护成员
		friend class CompositionHost; // Window / Dialog 共享的渲染宿主，需要 Attach / IsMeasureDirty / IsArrangeDirty

		UiHost* m_uiHost = nullptr;
		// 控件视觉。用 ShapeVisual 而不是 SpriteVisual：底色和边框是合成层图元，
		// 改颜色只改画刷，不需要重绘位图。
		winrt::Windows::UI::Composition::ContainerVisual m_parentVisual{ nullptr };

		winrt::Windows::UI::Composition::ShapeVisual m_elementVisual{ nullptr };
		winrt::Windows::UI::Composition::CompositionSpriteShape m_chromeShape{ nullptr };
		winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_chromeGeometry{ nullptr };
		winrt::Windows::UI::Composition::CompositionColorBrush m_backgroundBrush{ nullptr };
		winrt::Windows::UI::Composition::CompositionColorBrush m_borderBrush{ nullptr };
		winrt::Windows::UI::Composition::SpriteVisual m_contentVisual{ nullptr };

		// 布局结果
		Rect m_bounds{}; // 相对父容器内容区
		Size m_desiredSize{};
		// 最近一次 Measure 使用的可用空间。Measure 结果依赖它：约束变了（Grid / Flex
		// 多趟测量：先宽松约束探测内容，再按最终约束重测）即使属性没变也必须重跑。
		Size m_lastMeasureAvailable{};
		bool m_hasMeasured = false;
		Control* m_parent = nullptr;

		// 伪类 / 样式
		ControlStyle m_style{};
		bool m_hasStyle = false;
		PseudoClass m_pseudoClasses = PseudoClass::None;
		/// 伪类变化观察者（附加行为使用，默认空）
		std::function<void(Control&, PseudoClass, bool)> m_pseudoClassObserver{};

		// Dirty 标志（剪枝用）
		bool m_measureDirty = true;   // 构造后首次布局必须 Measure
		bool m_arrangeDirty = true;   // 构造后首次布局必须 Arrange
		bool m_renderDirty = true;    // 自身 surface 需要重画
		bool m_renderSubtreeDirty = true; // 后代有脏；向祖先冒泡，决定容器是否遍历
	};
} // namespace gui
