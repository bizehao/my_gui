#pragma once

#include "Types.h"
#include "Style.h"
#include "DependencyProperty.h"

#include <winrt/Windows.UI.Composition.h>
#include "UiHost.h"

#include <rttr/rttr_enable.h>

#include <yoga/Yoga.h>

#include <memory>
#include <functional>
#include <limits>
#include <optional>
#include <vector>

namespace gui
{
#define RegisterControlCat_(a, b) a##b
#define RegisterControlCat(a, b) RegisterControlCat_(a, b)

/// 把一个控件类登记为可反射、可默认构造的元素类型（标记语言按元素名创建）。
/// 登记名就是类名本身："Panel" ↔ 标记语言里的 <Panel>（见 gui::FindElementType）。
/// 与 RTTR_REGISTRATION 不同，本宏在同一个 TU 里可以重复使用：
/// rttr 的宏在匿名命名空间里定义的是固定名字，这里按 __LINE__ 消歧。
#define RegisterControl(control_type) \
	namespace \
	{ \
		struct RegisterControlCat(gui_register_control_, __LINE__) \
		{ \
			RegisterControlCat(gui_register_control_, __LINE__)() \
			{ \
				rttr::registration::class_<control_type>(#control_type) \
					.constructor<>()(rttr::policy::ctor::as_raw_ptr); \
			} \
		} RegisterControlCat(gui_register_control_instance_, __LINE__); \
	}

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
		/// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
		RTTR_ENABLE()

	public:
		using VisitTreeFun = std::function<void(Control&)>;
		Control();
		virtual ~Control();

		Control(const Control&) = delete;
		Control& operator=(const Control&) = delete;

		//==================== 依赖属性一览 ====================
		// 全部控件属性集中在这里，便于快速了解 Control 有哪些属性；
		// 注册、默认值与变化回调在 Control.cpp 末尾。

		// 尺寸约束（对齐 React Native 的 width / height / min* / max* / aspectRatio）
		static const DependencyProperty &WidthProperty;
		static const DependencyProperty &HeightProperty;
		static const DependencyProperty &MinWidthProperty;
		static const DependencyProperty &MinHeightProperty;
		static const DependencyProperty &MaxWidthProperty;
		static const DependencyProperty &MaxHeightProperty;
		static const DependencyProperty &AspectRatioProperty;
		static const DependencyProperty &FlexGrowProperty;
		static const DependencyProperty &FlexShrinkProperty;
		static const DependencyProperty &FlexBasisProperty;
		static const DependencyProperty &AlignSelfProperty;

		// 定位（对齐 React Native 的 position / top / right / bottom / left）
		static const DependencyProperty &PositionProperty;
		static const DependencyProperty &InsetProperty;

		// 对齐与外边距
		static const DependencyProperty &MarginProperty;

		// 视觉样式
		static const DependencyProperty &VisibilityProperty;
		static const DependencyProperty &IsEnabledProperty;
		static const DependencyProperty &IsHitTestVisibleProperty;
		static const DependencyProperty &ZIndexProperty;
		static const DependencyProperty &BoxSizingProperty;

		// 标识与内边距
		static const DependencyProperty &NameProperty;
		static const DependencyProperty &PaddingProperty;
		static const DependencyProperty &BorderThicknessProperty;
		static const DependencyProperty &CornerRadiusProperty;

		//==================== 尺寸约束 ====================

		/// 宽度：Auto（默认）/ 像素 / 百分比三态，对应 RN 的 width: auto | 100 | '50%'
		void Width(DimensionValue value);
		DimensionValue Width() const;

		/// 高度：Auto（默认）/ 像素 / 百分比三态，对应 RN 的 height: auto | 100 | '50%'
		void Height(DimensionValue value);
		DimensionValue Height() const;

		/// 最小宽度：Auto（不限制，默认）/ 像素 / 百分比
		void MinWidth(DimensionValue value);
		DimensionValue MinWidth() const;

		/// 最小高度：Auto（不限制，默认）/ 像素 / 百分比
		void MinHeight(DimensionValue value);
		DimensionValue MinHeight() const;

		/// 最大宽度：Auto（不限制，默认）/ 像素 / 百分比
		void MaxWidth(DimensionValue value);
		DimensionValue MaxWidth() const;

		/// 最大高度：Auto（不限制，默认）/ 像素 / 百分比
		void MaxHeight(DimensionValue value);
		DimensionValue MaxHeight() const;

		/// 宽高比（width / height），NaN 表示不限制；与 RN 的 aspectRatio 等价。
		/// 只给一边尺寸时，另一边按该比例推导。
		void AspectRatio(double value);
		double AspectRatio() const;

		//==================== 外边距 ====================

		/// 外边距：四边各自 Auto / 像素 / 百分比
		void Margin(DimensionThickness value);
		DimensionThickness Margin() const;

		/// 单边外边距：Point 像素 / Percent 百分比 / Auto 自动（吃掉主轴剩余空间）
		void Margin(gui::Edge edge, DimensionValue value);
		DimensionValue Margin(gui::Edge edge) const;

		//==================== 视觉样式 ====================

		/// 控件可见性；Collapsed 不参与布局、不显示也不命中测试（对应 YGDisplayNone）
		void Visibility(gui::Visibility value);
		gui::Visibility Visibility() const;

		/// 是否启用；禁用后不响应指针输入，默认 true
		void IsEnabled(bool value);
		bool IsEnabled() const;

		/// 是否参与命中测试，默认 true
		void IsHitTestVisible(bool value);
		bool IsHitTestVisible() const;

		/// 叠放层级，默认 0。数值越大越靠上；同值按添加顺序，后添加者在上。
		/// 纯视觉 / 命中顺序属性，不影响布局。
		void ZIndex(int value);
		int ZIndex() const;

		/// 盒模型，默认 BorderBox（width/height 含 padding + border）。
		void BoxSizing(gui::BoxSizing value);
		gui::BoxSizing BoxSizing() const;

		//==================== 标识与内边距 ====================

		/// 控件名称（供父容器按名查找），默认空
		void Name(std::wstring value);
		std::wstring Name() const;

		//==================== 控件级资源 ====================

		/// 静态资源与命名主题字典；子控件沿 Parent() 链查找。
		void Resources(ResourceMap value);
		const ResourceMap& Resources() const noexcept { return m_resources; }
		void ThemeDictionaries(ThemeDictionaryMap value);
		const ThemeDictionaryMap& ThemeDictionaries() const noexcept { return m_themes; }

		/// StaticResource 只查 Resources；ThemeResource 只查主题字典与 Fluent 令牌。
		/// 两种查找都在控件链之后回退到 Fluent.xml 的 App 顶层同名资源表。
		/// 主题字典每级的查找顺序为：当前主题名 → Default → 父控件。
		std::optional<ResourceValue> FindStaticResource(const std::wstring& key) const;
		std::optional<ResourceValue> FindThemeResource(const std::wstring& key) const;

		/// 按 rttr 属性名把资源值写入控件，类型不符返回 false。
		bool ApplyResourceValue(const std::wstring& property, const ResourceValue& value);

		/// 登记 / 更新一条 ThemeResource 绑定；初始值由调用方写入，之后主题切换自动重放。
		void SetThemeBinding(std::wstring property, std::wstring key);
		void ClearThemeBinding(const std::wstring& property);

		/// 内边距：四边各自 像素 / 百分比（0..100，相对父内容区对应边长）
		void Padding(gui::LengthThickness value);
		gui::LengthThickness Padding() const;

		/// 边框厚度（等边，默认 0）。参与布局：扣入内容区、加回期望尺寸，
		/// 与 padding 同流，属于布局属性所以不放进伪类切换。
		void BorderThickness(float value);
		float BorderThickness() const;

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

		/// 主轴基准尺寸：Auto（默认，由内容决定）/ 像素 / 百分比（相对父内容区主轴长度）
		void FlexBasis(DimensionValue value);
		DimensionValue FlexBasis() const;

		/// 交叉轴对齐（对应 RN 的 alignSelf）；Auto 表示沿用容器的 AlignItems
		void AlignSelf(gui::FlexAlign value);
		gui::FlexAlign AlignSelf() const;

		//==================== 定位 ====================

		/// 定位方式，默认 Relative；Absolute 时脱离流式布局，按下面四个内偏移定位。
		void Position(gui::PositionType value);
		gui::PositionType Position() const;

		/// 定位偏移可按四边或单边设置，支持 Auto（默认）、像素和百分比。
		/// 在 Absolute 下配合 right / bottom 可实现右 / 下对齐。
		void Inset(DimensionThickness value);
		DimensionThickness Inset() const;
		void Inset(gui::Edge edge, DimensionValue value);
		DimensionValue Inset(gui::Edge edge) const;

		//==================== 测量与排列 ====================

		/// 最近一次布局中占用的尺寸，包含 Margin。
		Size LayoutSlotSize() const noexcept { return m_layoutSlotSize; }

		/// 父控件；未挂载到父容器时为 nullptr
		Control* Parent() const noexcept { return m_parent; }

		/// 已排列的实际宽度（最近一次布局的结果），只读
		double ActualWidth() const noexcept { return m_bounds.Width; }
		/// 已排列的实际高度（最近一次布局的结果），只读
		double ActualHeight() const noexcept { return m_bounds.Height; }
		/// 已排列的实际位置（相对父容器，最近一次布局的结果），只读
		Point ActualOffset() const noexcept { return Point{ m_bounds.X, m_bounds.Y }; }

		///Begin Test
		/// 自身绘制内容是否待重画（诊断用：下一次 Render 会执行 RenderOverride）
		bool IsRenderDirty() const noexcept { return m_renderDirty; }
		/// 是否有后代待重画（诊断用：下一次 Render 会继续向下遍历子元素）
		bool IsRenderSubtreeDirty() const noexcept { return m_renderSubtreeDirty; }
		///End Test

		/// 本控件本地坐标 → 根坐标：沿父链累加各控件相对父内容区的偏移、padding
		/// 以及滚动容器施加的视觉平移
		Point PointToRoot(Point local) const;
		/// 根坐标 → 本控件本地坐标（PointToRoot 的逆变换）
		Point PointFromRoot(Point pointInRoot) const;

		/// 控件在父控件的位置（左上角 + 尺寸）。
		Rect Bound() const;

		//==================== 伪类与样式 ====================

		/// 当前伪类状态集合（PointerOver / Pressed / Disabled 的组合）
		PseudoClass PseudoClasses() const noexcept { return m_pseudoClasses; }

		/// 是否处于指定伪类
		bool HasPseudoClass(PseudoClass value) const noexcept
		{
			return PseudoClassContains(m_pseudoClasses, value);
		}

		/// 是否有任一状态属性有值（主题默认值或本地值）
		bool HasStyle() const;

		//==================== 四态样式属性 ====================

		/// 样式属性：background / borderColor / opacity × 四态。
		/// state 取 None（normal）/ PointerOver / Pressed / Disabled；
		/// 组合位标志按 Disabled > Pressed > PointerOver 归一化。
		static const DependencyProperty& BackgroundProperty(PseudoClass state);
		static const DependencyProperty& BorderColorProperty(PseudoClass state);
		static const DependencyProperty& OpacityProperty(PseudoClass state);

		/// 写单项本地值：只影响该状态该属性，其余项继续跟随主题。
		void Background(Color value);
		void BackgroundPointerOver(Color value);
		void BackgroundPressed(Color value);
		void BackgroundDisabled(Color value);

		void BorderColor(Color value);
		void BorderColorPointerOver(Color value);
		void BorderColorPressed(Color value);
		void BorderColorDisabled(Color value);

		void Opacity(float value);
		void OpacityPointerOver(float value);
		void OpacityPressed(float value);
		void OpacityDisabled(float value);

		/// 读有效值：命中状态有值用该值，否则回落到 Normal，仍无则内置默认。
		Color Background() const;
		Color BackgroundPointerOver() const;
		Color BackgroundPressed() const;
		Color BackgroundDisabled() const;

		Color BorderColor() const;
		Color BorderColorPointerOver() const;
		Color BorderColorPressed() const;
		Color BorderColorDisabled() const;

		float Opacity() const;
		float OpacityPointerOver() const;
		float OpacityPressed() const;
		float OpacityDisabled() const;

		/// 批量设置四态样式：逐项转调 Background / BorderColor / Opacity，
		/// 只写非空项，未提供（optional 为空）的项继续跟随主题默认值。
		void Style(ControlStyle style);

		/// 当前各状态的有效样式快照：每项是该状态自身有值的结果（含主题默认值），
		/// 未设置项为空。注意：把整张表写回 Style() 会把主题值固化成用户本地值，
		/// 只想改某一项时请用 Background / BorderColor / Opacity。
		ControlStyle Style() const;

		//==================== Yoga ====================

		/// 本控件对应的 Yoga 节点（构造时即创建）。布局与子元素挂接都基于它。
		YGNodeRef YogaNode() noexcept;

		/// 命中测试：传入相对根控件的坐标，命中返回 this（或递归命中的子元素），否则 nullptr。
		/// 容器类（Panel / ScrollView / Card）override 以递归命中子元素。
		virtual Control* HitTest(Point pointInRoot);

		/// 鼠标位于本控件上时希望显示的光标（如 SplitContainer 分隔条的双向箭头）。
		/// pointInRoot 是光标的根坐标（由宿主在 WM_SETCURSOR 时按当前位置即时命中后传入），
		/// 控件内部用 PointFromRoot 转本地坐标判断，不要依赖 hover 缓存 ——
		/// WM_SETCURSOR 先于 WM_MOUSEMOVE 到达，hover 状态此时可能还没更新。
		/// 返回 nullptr 表示不指定：宿主沿父链继续找，都没有则交回系统默认光标。
		virtual HCURSOR CursorOverride(Point pointInRoot) const { (void)pointInRoot; return nullptr; }

		//==================== 调试高亮 ====================
		/// 给元素视觉叠加 / 移除一层半透明红色覆盖，用于检视控件边界。
		/// 宿主在 Alt + 鼠标悬浮时驱动；也可手动调用。
		void SetDebugHighlight(bool on);

		/// 导出当前控件的可读属性摘要（类型 / 名称 / 布局 / 约束 / 状态 / 盒模型 /
		/// Flex / 视觉 / 有效样式 / Yoga 计算值 / 本地依赖属性），供调试检视窗口显示。
		std::wstring DebugInfo() const;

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
		Size ContentSize() const noexcept { return { m_contentBounds.Width, m_contentBounds.Height }; }

		/// 滚动容器施加的滚动偏移：不改布局结果，只平移视觉与命中坐标。
		void Scroll(Point offset);

	protected:

		/// 渲染：入口点。自身脏则画自己的 surface，子树脏则遍历子元素，
		/// 两者互相独立——容器自己是否有自绘内容，不影响它是否要遍历子元素。
		void Render();

		/// 把 Yoga 计算结果写回 m_bounds / 视觉，并递归子节点
		void ApplyLayout(bool dpiChanged = false, bool parentContentOriginChanged = false);

		//==================== 挂载 ====================

		/// 挂到宿主上：创建视觉并触发首次布局/绘制
		void Attach(UiHost* host, Control* parent, winrt::Windows::UI::Composition::ContainerVisual visualParent);
		/// 从宿主摘除：释放视觉
		void Detach();

		bool IsAttached() const noexcept { return m_uiHost != nullptr; }


		//---------------- 失效 ----------------

		/// 期望尺寸或布局相关属性变化，请求重新布局
		void InvalidateMeasure();
		/// 布局属性或树结构变化，请求宿主布局，无需手动标记叶子测量失效。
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

		/// 指针进入本控件（成为悬停目标）时由宿主触发一次
		void RaisePointerEntered();
		/// 指针离开本控件（不再是悬停目标）时由宿主触发一次
		void RaisePointerExited();

		//==================== 样式解析 ====================

		/// 设置 / 清除一个伪类，自动重新解析样式并请求重绘。
		/// IsEnabled(false) 会自动维护 Disabled；PointerOver / Pressed 由具体控件维护。
		void SetPseudoClass(PseudoClass value, bool on);

		/// 应用「类型默认样式」：把表展开写入依赖属性的实例默认值层。
		/// 控件构造函数用它套上 fluent:: 的默认四态样式表；用户通过 Background() /
		/// BorderColor() / Opacity() 写入的本地值仍然优先，主题切换只更新默认值。
		void ApplyTypeDefaultStyle(ControlStyle style);

		/// 把当前主题值写入依赖属性的「实例默认值」层。
		/// 控件挂载和主题切换时都会调用；本地值仍然优先，因此不会覆盖用户显式设置的属性。
		/// 子类在这里写主题色，也要用 ApplyTypeDefaultStyle 写入四态样式默认值。
		virtual void ApplyThemeDefaults() {}

		//---------------- 子类实现 ----------------

		enum class MeasureMode { Undefined, Exactly, AtMost };
		struct MeasureConstraints
		{
			Size Available;
			MeasureMode WidthMode;
			MeasureMode HeightMode;
		};

		/// 布局结果落地：内容区尺寸变化时调用（Yoga 求解后）。
		/// 用于需要按最终尺寸重建内部状态的控件（如 TextBox 的文本折行）。
		virtual void OnContentSizeChanged(Size contentSize) { (void)contentSize; }

		/// 控件边框盒尺寸或视觉缩放变化后调用。
		virtual void OnVisualSizeChanged() {}

		/// 每次 Yoga 求解并写回几何后调用（子节点已递归完成）。
		/// 滚动容器用它读取内容 extent、夹紧偏移并施加视觉平移。
		virtual void OnLayoutApplied() {}

		/// 子控件的 ZIndex 变化通知：容器据此重排视觉叠放与命中顺序。
		virtual void OnChildZIndexChanged(Control& child) { (void)child; }

		/// 本控件是否是布局容器（可以有 Yoga 子节点）。容器不注册 measure 回调。
		virtual bool IsLayoutContainer() const noexcept { return false; }

		/// 是否需要测量内在尺寸：为 true 时挂载阶段注册 Yoga measure 回调，
		/// 尺寸由 MeasureOverride 决定；纯装饰叶子（尺寸只由 Width/Height /
		/// 父级约束决定）返回 false，可省掉每次布局的测量调用。
		virtual bool HasIntrinsicSize() const noexcept { return false; }

		/// Yoga measure 回调入口
		static YGSize YogaMeasureCallback(YGNodeConstRef node,
			float width, YGMeasureMode widthMode,
			float height, YGMeasureMode heightMode);

		/// 内在尺寸：Yoga measure 回调调用，Available 是**内容区**约束（已扣除
		/// border + padding），返回**内容区**尺寸。WidthMode / HeightMode 描述约束
		/// 强度。border / padding / min / max / Width / Height 及百分比均由 Yoga
		/// 统一处理，这里不要重复扣加。只有叶子控件需要 override。
		virtual Size MeasureOverride(const MeasureConstraints& constraints);

		/// 渲染扩展点：只画本控件自己的 D2D 自绘内容（容器通常没有自绘内容）。
		///   * 基类默认空实现
		virtual void RenderOverride();

		/// 子元素渲染扩展点：容器 override 这里，遍历需要渲染的子元素。
		/// 与 RenderOverride 分开，容器即使自己也有 surface 绘制，
		/// 也能独立判断「自己要不要画」和「子孙要不要遍历」。
		virtual void DispatchRender() {}

		/// 按父 → 子的先序访问逻辑子树。
		virtual void VisitTree(const VisitTreeFun& visitor);

		/// 合成特效扩展点：SyncVisual 末尾调用，供子类同步额外的合成视觉（如 Card 的投影 / 毛玻璃）。
		virtual void SyncVisualEffectsOverride() {}

		virtual void OnAttached() {}
		virtual void OnDetached() {}

		/// 伪类状态变化通知。样式（背景 / 描边 / 圆角 / 透明度 / 裁剪）已由基类
		/// 同步到合成视觉，不触发 Render；若控件自绘内容依赖伪类（如文字 / 标记颜色），
		/// override 这里并自行调用 InvalidateRender。
		virtual void OnPseudoClassChanged(PseudoClass value, bool on) { (void)value; (void)on; }

		/// 主题切换通知：fluent:: 的颜色变量已经被主题模块改写完毕。
		/// 基类依次重放 ThemeResource 绑定、调用 ApplyThemeDefaults、同步样式并标脏。
		/// 子类通常只 override ApplyThemeDefaults 写依赖属性与四态样式默认值。
		virtual void OnThemeChanged();

		virtual void OnPointerPressed(PointerArgs& args) { (void)args; }
		/// 默认按本地坐标维护 PointerOver 伪类（容器可覆盖，但建议调用基类实现）
		virtual void OnPointerMoved(PointerArgs& args);
		/// 指针进入本控件（本控件成为悬停目标）：只在命中的那个控件上触发一次，
		/// 不遍历子控件、不向父级冒泡。时序为 进入 → 首次移动。
		virtual void OnPointerEntered() {}
		/// 指针离开本控件（不再是悬停目标）：与 OnPointerEntered 成对出现。
		/// 指针捕获（拖动）期间不触发，避免拖动中误清悬停态。
		virtual void OnPointerExited() {}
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

	private:

		/// 标记 Yoga 节点需要重新测量（样式变化），并请求宿主重新布局
		void MarkMeasureDirty();
		/// 标记本控件自身需要重新 Render（D2D 自绘内容）；同时让祖先知道有后代脏
		void MarkRenderDirty();

		/// 按 CornerRadius 与当前视觉尺寸设置圆角（超过短边一半时钳制）
		void SyncCornerRadius();
		void RaisePointer(PointerArgs& args, void (Control::* handler)(PointerArgs&));

		struct ThemeBinding
		{
			std::wstring property;
			std::wstring key;
		};

		/// 重放本控件的 ThemeResource 绑定；未挂载控件由自己的主题订阅触发。
		void ApplyThemeBindings();
		void EnsureThemeBindingSubscription();

		/// 样式槽：四态 × 三属性映射到 12 个依赖属性
		enum class StyleSlot { Background, BorderColor, Opacity };

		/// 四态 × 三属性共 12 个样式依赖属性：行 = None / PointerOver / Pressed / Disabled，
		/// 列按 StyleSlot 顺序；在 Control.cpp 里静态注册。
		static const DependencyProperty *const StyleProperties[4][3];

		/// 取某个状态某个样式属性的依赖属性描述符
		static const DependencyProperty& StyleProperty(PseudoClass state, StyleSlot slot);
		/// 组合位标志归一化成单个状态（Disabled > Pressed > PointerOver > None）
		static PseudoClass NormalizeStyleState(PseudoClass state) noexcept;
		/// 当前命中的状态
		PseudoClass ActiveStyleState() const noexcept;
		/// 样式属性变化回调：已挂载时同步到合成图元
		static void OnStylePropertyChanged(DependencyObject& sender, const DependencyPropertyChangedEventArgs& args);

		/// 按「命中状态 > Normal > 元数据默认值」解析颜色 / 透明度。
		/// 「某个状态有没有设过值」由依赖属性自身的本地值 / 实例默认值两层判断。
		Color ResolveStyleColor(PseudoClass state, StyleSlot slot) const;
		float ResolveStyleOpacity(PseudoClass state) const;

		/// 把样式表的非空项展开写入实例默认值
		void WriteDefaultStyle(PseudoClass state, const PseudoStyle& style);

		/// 重新解析样式并同步到合成图元
		void ApplyStyle();

	protected:

		friend class ContentControl; // 内容容器基类：挂接子元素时需设置子控件的父指针并挂载其视觉
		friend class Panel; // AddChild 需要检查子控件是否已经挂载
		friend class Window;
		friend class Dialog; // Dialog 与 Window 对齐，需要 Attach / MarkMeasureDirty 等受保护成员
		friend class CompositionHost; // Window / Dialog 共享的渲染宿主，需要 Attach / Layout
		friend class Popup; // 弹窗需要取锚点所在宿主（m_uiHost）后转交给 CompositionHost
		friend class ScrollView; // 滚动容器直接给内容子元素施加视觉平移

		UiHost* m_uiHost = nullptr;
		// 控件视觉。用 ShapeVisual 而不是 SpriteVisual：底色和边框是合成层图元，
		// 改颜色只改画刷，不需要重绘位图。

		winrt::Windows::UI::Composition::ShapeVisual m_elementVisual{ nullptr };
		winrt::Windows::UI::Composition::CompositionSpriteShape m_chromeShape{ nullptr };
		winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_chromeGeometry{ nullptr };
		winrt::Windows::UI::Composition::CompositionColorBrush m_backgroundBrush{ nullptr };
		winrt::Windows::UI::Composition::CompositionColorBrush m_borderBrush{ nullptr };
		winrt::Windows::UI::Composition::SpriteVisual m_contentVisual{ nullptr };
		winrt::Windows::UI::Composition::SpriteVisual m_childrenVisual{ nullptr };
		// 调试高亮：半透明红色覆盖视觉（Alt+悬浮时显示），挂在 m_elementVisual 最上层
		winrt::Windows::UI::Composition::SpriteVisual m_debugHighlightVisual{ nullptr };
		bool m_debugHighlightOn = false;

		// 布局结果
		Rect m_bounds{}; // 相对父控件边框盒（Yoga.Top/Left，已含父级 border + padding）
		Thickness m_border{};
		Thickness m_padding{};
		Thickness m_margin{};

		Rect m_contentBounds{}; // 相对自身边框盒的内容区
		Size m_layoutSlotSize{};
		Control* m_parent = nullptr;
		bool m_hasAppliedLayout = false;

		// Yoga 布局
		YGNodeRef m_yogaNode = nullptr;
		Point m_scrollOffset{}; // 滚动容器施加的滚动偏移

		// Flex 子项属性已迁移为依赖属性（FlexGrowProperty 等），此处不再缓存成员

		// 控件级资源与 ThemeResource 绑定
		ResourceMap m_resources;
		ThemeDictionaryMap m_themes;
		std::vector<ThemeBinding> m_themeBindings;
		winrt::event_token m_themeBindingToken{};
		bool m_themeBindingSubscribed = false;

		// 伪类 / 样式
		PseudoClass m_pseudoClasses = PseudoClass::None;
		/// 伪类变化观察者（附加行为使用，默认空）
		std::function<void(Control&, PseudoClass, bool)> m_pseudoClassObserver{};

		// Render 脏标记
		bool m_renderDirty = true;    // 自身 surface 需要重画
		bool m_renderSubtreeDirty = false; // 后代有脏；向祖先冒泡，决定容器是否遍历
	};
} // namespace gui
