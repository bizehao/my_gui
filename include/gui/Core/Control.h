#pragma once

#include "Types.h"
#include "Style.h"
#include "DependencyObject.h"

#include <winrt/Windows.UI.Composition.h>
#include "UiHost.h"

#include <yoga/Yoga.h>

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

		// 尺寸约束（对齐 React Native 的 width / height / min* / max* / aspectRatio）
		static const DependencyProperty& WidthProperty();
		static const DependencyProperty& HeightProperty();
		static const DependencyProperty& MinWidthProperty();
		static const DependencyProperty& MinHeightProperty();
		static const DependencyProperty& MaxWidthProperty();
		static const DependencyProperty& MaxHeightProperty();
		static const DependencyProperty& WidthPercentProperty();
		static const DependencyProperty& HeightPercentProperty();
		static const DependencyProperty& MinWidthPercentProperty();
		static const DependencyProperty& MinHeightPercentProperty();
		static const DependencyProperty& MaxWidthPercentProperty();
		static const DependencyProperty& MaxHeightPercentProperty();
		static const DependencyProperty& AspectRatioProperty();
		static const DependencyProperty& FlexGrowProperty();
		static const DependencyProperty& FlexShrinkProperty();
		static const DependencyProperty& FlexBasisProperty();
		static const DependencyProperty& FlexBasisPercentProperty();
		static const DependencyProperty& AlignSelfProperty();

		// 定位（对齐 React Native 的 position / top / right / bottom / left）
		static const DependencyProperty& PositionProperty();
		static const DependencyProperty& TopProperty();
		static const DependencyProperty& RightProperty();
		static const DependencyProperty& BottomProperty();
		static const DependencyProperty& LeftProperty();
		static const DependencyProperty& TopPercentProperty();
		static const DependencyProperty& RightPercentProperty();
		static const DependencyProperty& BottomPercentProperty();
		static const DependencyProperty& LeftPercentProperty();

		// 对齐与外边距
		static const DependencyProperty& MarginProperty();
		static const DependencyProperty& MarginPercentProperty();

		// 视觉样式
		static const DependencyProperty& VisibilityProperty();
		static const DependencyProperty& IsEnabledProperty();
		static const DependencyProperty& IsHitTestVisibleProperty();
		static const DependencyProperty& OverflowProperty();
		static const DependencyProperty& ZIndexProperty();
		static const DependencyProperty& DirectionProperty();
		static const DependencyProperty& BoxSizingProperty();
		static const DependencyProperty& DisplayProperty();

		// 标识与内边距
		static const DependencyProperty& NameProperty();
		static const DependencyProperty& PaddingProperty();
		static const DependencyProperty& PaddingPercentProperty();
		static const DependencyProperty& BorderThicknessProperty();
		static const DependencyProperty& ClipToBoundsProperty();
		static const DependencyProperty& CornerRadiusProperty();

		//==================== 尺寸约束 ====================

		/// 宽度（DIP），NaN/0 表示 auto（RN 的 width: 'auto'，由内容 / 容器决定）
		void Width(double value);
		double Width() const;

		/// 宽度百分比（0..100，相对父内容区）；NaN 表示 auto。
		/// 与 Width() 共用同一个 Yoga 尺寸槽位：后设置的一方生效。
		void WidthPercent(double percent);
		double WidthPercent() const;

		/// 高度（DIP），NaN/0 表示 auto
		void Height(double value);
		double Height() const;

		/// 高度百分比（0..100）；NaN 表示 auto。后设置的一方生效
		void HeightPercent(double percent);
		double HeightPercent() const;

		/// 最小宽度，默认 0
		void MinWidth(double value);
		double MinWidth() const;

		/// 最小宽度百分比（0..100）；NaN 表示未设置
		void MinWidthPercent(double percent);
		double MinWidthPercent() const;

		/// 最小高度，默认 0
		void MinHeight(double value);
		double MinHeight() const;

		/// 最小高度百分比（0..100）；NaN 表示未设置
		void MinHeightPercent(double percent);
		double MinHeightPercent() const;

		/// 最大宽度，默认不限（PositiveInfinity）
		void MaxWidth(double value);
		double MaxWidth() const;

		/// 最大宽度百分比（0..100）；NaN 表示未设置
		void MaxWidthPercent(double percent);
		double MaxWidthPercent() const;

		/// 最大高度，默认不限（PositiveInfinity）
		void MaxHeight(double value);
		double MaxHeight() const;

		/// 最大高度百分比（0..100）；NaN 表示未设置
		void MaxHeightPercent(double percent);
		double MaxHeightPercent() const;

		/// 宽高比（width / height），NaN 表示不限制；与 RN 的 aspectRatio 等价。
		/// 只给一边尺寸时，另一边按该比例推导。
		void AspectRatio(double value);
		double AspectRatio() const;

		//==================== 外边距 ====================

		/// 外边距（控件与父容器或兄弟元素之间的距离），默认 0
		void Margin(Thickness value);
		Thickness Margin() const;

		/// 单边外边距（DIP），等价于 RN 的 marginLeft / marginTop / marginRight / marginBottom
		void MarginLeft(float value);
		float MarginLeft() const;
		void MarginTop(float value);
		float MarginTop() const;
		void MarginRight(float value);
		float MarginRight() const;
		void MarginBottom(float value);
		float MarginBottom() const;

		/// 左右外边距同时设置，等价于 RN 的 marginHorizontal
		void MarginHorizontal(float value);
		/// 上下外边距同时设置，等价于 RN 的 marginVertical
		void MarginVertical(float value);

		/// 单边 margin:auto（吃掉主轴剩余空间，例如 marginLeft auto 右推）
		void MarginLeftAuto();
		void MarginTopAuto();
		void MarginRightAuto();
		void MarginBottomAuto();
		/// 查询某边是否处于 margin:auto 状态（供代码生成使用）
		bool MarginLeftIsAuto() const;
		bool MarginTopIsAuto() const;
		bool MarginRightIsAuto() const;
		bool MarginBottomIsAuto() const;

		/// 外边距百分比（0..100，相对父内容区对应边长），各边独立。
		/// 与 Margin() 共用 Yoga 槽位；默认 0 表示未设置。
		void MarginPercent(gui::Thickness value);
		gui::Thickness MarginPercent() const;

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

		/// 溢出处理，默认 Visible。Hidden / Scroll 会打开视觉裁剪；Scroll 同时
		/// 告诉 Yoga 该节点是滚动容器（允许子节点溢出且不压缩）。
		void Overflow(gui::Overflow value);
		gui::Overflow Overflow() const;

		/// 叠放层级，默认 0。数值越大越靠上；同值按添加顺序，后添加者在上。
		/// 纯视觉 / 命中顺序属性，不影响布局。
		void ZIndex(int value);
		int ZIndex() const;

		/// 布局方向，默认 Inherit（跟随父节点）。
		void Direction(gui::Direction value);
		gui::Direction Direction() const;

		/// 盒模型，默认 BorderBox（width/height 含 padding + border）。
		void BoxSizing(gui::BoxSizing value);
		gui::BoxSizing BoxSizing() const;

		/// 显示方式，默认 Flex。None 不参与布局；Contents 自身不生成盒子。
		void Display(gui::DisplayMode value);
		gui::DisplayMode Display() const;

		//==================== 标识与内边距 ====================

		/// 控件名称（供父容器按名查找），默认空
		void Name(std::wstring value);
		std::wstring Name() const;

		/// 内边距（内容与控件边界之间的距离），默认 0
		void Padding(gui::Thickness value);
		gui::Thickness Padding() const;

		/// 内边距百分比（0..100，相对父内容区对应边长），各边独立。
		/// 与 Padding() 共用 Yoga 槽位；默认 0 表示未设置。
		void PaddingPercent(gui::Thickness value);
		gui::Thickness PaddingPercent() const;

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

		/// 主轴剩余空间的放大比例，默认 0（不放大）
		void FlexGrow(float value);
		float FlexGrow() const;

		/// 空间不足时的收缩比例，默认 0（Yoga / React Native 语义）。
		/// 只有显式设为可伸缩（flex:1 或 .Shrink(1)）的项才会被压缩；
		/// 否则文本、按钮等保持自身尺寸，超出部分由滚动容器或父级裁剪。
		void FlexShrink(float value);
		float FlexShrink() const;

		/// 主轴基准尺寸（像素）；NaN 表示 auto（由内容决定）
		void FlexBasis(double pixels);
		double FlexBasis() const;

		/// 主轴基准尺寸百分比（0..100，相对父内容区内主轴长度）；NaN 表示未设置。
		/// 与 FlexBasis() 共用同一个 Yoga 槽位：后设置的一方生效。
		void FlexBasisPercent(double percent);
		double FlexBasisPercent() const;

		/// 交叉轴对齐（对应 RN 的 alignSelf）；Auto 表示沿用容器的 AlignItems
		void AlignSelf(gui::FlexAlign value);
		gui::FlexAlign AlignSelf() const;

		//==================== 定位 ====================

		/// 定位方式，默认 Relative；Absolute 时脱离流式布局，按下面四个内偏移定位。
		void Position(gui::PositionType value);
		gui::PositionType Position() const;

		/// 相对父内容区的内偏移（DIP）；NaN 表示 auto（不参与定位）。
		/// 在 Absolute 下配合 right / bottom 可实现右 / 下对齐。
		void Top(double value);
		double Top() const;
		void Right(double value);
		double Right() const;
		void Bottom(double value);
		double Bottom() const;
		void Left(double value);
		double Left() const;

		/// 内偏移百分比（0..100，相对父内容区对应边长）；NaN 表示未设置。
		/// 与同名像素值共用 Yoga 槽位：后设置的一方生效。
		void TopPercent(double percent);
		double TopPercent() const;
		void RightPercent(double percent);
		double RightPercent() const;
		void BottomPercent(double percent);
		double BottomPercent() const;
		void LeftPercent(double percent);
		double LeftPercent() const;

		//==================== 测量与排列 ====================

		/// 最近一次布局的结果（Yoga 计算出的控件尺寸 + 外边距）。
		/// 语义沿用 WinUI：**包含 Margin**，可当作该控件在父容器中占用的槽位尺寸。
		/// 只在布局完成后有效。
		Size DesiredSize() const noexcept { return m_desiredSize; }

		/// 父控件；未挂载到父容器时为 nullptr
		Control* Parent() const noexcept { return m_parent; }

		/// 已排列的实际宽度（最近一次布局的结果），只读
		double ActualWidth() const noexcept { return m_bounds.Width; }
		/// 已排列的实际高度（最近一次布局的结果），只读
		double ActualHeight() const noexcept { return m_bounds.Height; }
		/// 已排列的实际位置（相对父容器，最近一次布局的结果），只读
		Point ActualOffset() const noexcept { return Point{ m_bounds.X, m_bounds.Y }; }

		/// 本控件本地坐标 → 根坐标：沿父链累加各控件相对父内容区的偏移、padding
		/// 以及滚动容器施加的视觉平移
		Point PointToRoot(Point local) const;
		/// 根坐标 → 本控件本地坐标（PointToRoot 的逆变换）
		Point PointFromRoot(Point pointInRoot) const;

		/// 控件在屏幕上的位置（左上角 + 实际尺寸）。
		/// 已挂到窗口宿主时返回物理像素屏幕矩形；未挂载（无宿主）时返回 DIP 根坐标矩形。
		Rect Bound() const;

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

		//==================== Yoga ====================

		/// 本控件对应的 Yoga 节点（构造时即创建）。布局与子元素挂接都基于它。
		YGNodeRef YogaNode() noexcept;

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

		//==================== Yoga 布局内部 ====================

		/// 标记 Yoga 节点需要重新测量（样式变化），并请求宿主重新布局
		void MarkMeasureDirty();
		/// 标记本控件自身需要重新 Render（D2D 自绘内容）；同时让祖先知道有后代脏
		void MarkRenderDirty();

		//---------------- 失效 ----------------

		/// 期望尺寸或布局相关属性变化，请求重新布局
		void InvalidateMeasure();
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

		/// 内在尺寸：Yoga measure 回调调用，availableSize 是**内容区**约束（已扣除
		/// border + padding），返回**内容区**尺寸。border / padding / min / max /
		/// Width / Height 及百分比均由 Yoga 统一处理，这里不要重复扣加。
		/// 只有叶子控件需要 override；容器由 Yoga 从子节点推导尺寸。
		virtual Size MeasureOverride(Size availableSize);

		/// 布局结果落地：本控件实际尺寸变化时调用（Yoga 求解后）。
		/// 用于需要按最终尺寸重建内部状态的控件（如 TextBox 的文本折行）。
		virtual void OnContentSizeChanged(Size contentSize) { (void)contentSize; }

		/// 每次 Yoga 求解并写回几何后调用（子节点已递归完成）。
		/// 滚动容器用它读取内容 extent、夹紧偏移并施加视觉平移。
		virtual void OnLayoutApplied() {}

		/// 子控件的 ZIndex 变化通知：容器据此重排视觉叠放与命中顺序。
		virtual void OnChildZIndexChanged(Control& child) { (void)child; }

		/// 容器扩展点：把容器自身的 flex 样式写入 Yoga 根节点。
		/// 容器类（Panel / ScrollView）override；叶子控件不需要。
		virtual void ApplyContainerFlex(YGNodeRef node) { (void)node; }

		/// 本控件是否是布局容器（可以有 Yoga 子节点）。容器不注册 measure 回调。
		virtual bool IsLayoutContainer() const noexcept { return false; }

		/// 把 Yoga 计算结果写回 m_bounds / 视觉，并递归子节点
		void ApplyLayout();

		/// Yoga measure 回调入口
		static YGSize YogaMeasureCallback(YGNodeConstRef node,
		                                  float width, YGMeasureMode widthMode,
		                                  float height, YGMeasureMode heightMode);

		/// 滚动容器使用的视觉平移：不改布局结果，只平移视觉与命中坐标
		void SetLayoutTranslation(Point value);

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
		friend class Dialog; // Dialog 与 Window 对齐，需要 Attach / MarkMeasureDirty 等受保护成员
		friend class CompositionHost; // Window / Dialog 共享的渲染宿主，需要 Attach / Layout
		friend class ScrollView; // 滚动容器直接给内容子元素施加视觉平移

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
		Rect m_bounds{}; // 相对父容器内容区（不含滚动平移）
		Thickness m_border{};
		Thickness m_padding{};
		Thickness m_margin{};

		Size m_desiredSize{};
		Control* m_parent = nullptr;

		// Yoga 布局
		YGNodeRef m_yogaNode = nullptr;
		Point m_layoutTranslation{}; // 滚动容器施加的视觉平移

		// Flex 子项属性已迁移为依赖属性（FlexGrowProperty 等），此处不再缓存成员

		// 伪类 / 样式
		ControlStyle m_style{};
		bool m_hasStyle = false;
		PseudoClass m_pseudoClasses = PseudoClass::None;
		/// 伪类变化观察者（附加行为使用，默认空）
		std::function<void(Control&, PseudoClass, bool)> m_pseudoClassObserver{};

		// Render 脏标记
		bool m_renderDirty = true;    // 自身 surface 需要重画
		bool m_renderSubtreeDirty = true; // 后代有脏；向祖先冒泡，决定容器是否遍历
	};
} // namespace gui
