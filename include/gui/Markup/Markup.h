#pragma once

//====================================================================
// gui::markup —— WinUI3 XAML 风格的运行时标记加载器（阶段 1）
//
// 职责：
//   * 解析 .xaml（XML 子集）→ 按元素名实例化控件（元素工厂表，见
//     src/Core/Reflection.cpp）
//   * 属性按名写入：统一走 rttr property（依赖属性与控件专属属性都在
//     src/Core/Reflection.cpp 注册，派生类型继承基类的属性表）；
//     Background / BorderColor / Opacity 三个样式属性走 ControlStyle。
//     查不到 → 加载报错（source:line 定位）
//   * 值转换：数字 / bool / 字符串 / 颜色 / DimensionValue / Thickness /
//     枚举（rttr enumeration 注册的名字）
//   * {StaticResource X}：查自身 / 祖先 Resources、LoadFile extraResources，
//     最后回退到 Fluent.xml 的全局 Resources；只在解析或标记热重载时求值
//   * {ThemeResource X}：查自身 / 祖先 ThemeDictionaries、Fluent.xml 全局主题字典，
//     最后回退到编译期 Fluent 令牌；主题切换时自动重放
//     两种引用各查各的表，跨表引用会报“资源不存在”
//   * 资源标签与 C++ 类型一一对应，Fluent 主题文件共用同一套解析：
//     Color / Double / Float / String / LengthValue / DimensionValue /
//     Thickness / LengthThickness / DimensionThickness
//     float 属性用 Float 或 Double；LengthValue 是数值或百分比，
//     DimensionValue 还接受 auto；两种 Thickness 的四边分别按这两种分量写。
//   * Dictionary 内可用 <StaticResource ResourceKey="Shared"/> 沿同一静态查找链引入资源；
//     加 Key="Alias" 可另起别名，只写 Key="Shared" 则是同名引用简写
//   * 任意控件都能声明资源；子控件沿 Parent() 链向上查找，局部资源遮蔽父级同名项：
//     <Panel>
//       <Resources><Color Key="CardBg">#FF202020</Color></Resources>
//       <ThemeDictionaries>
//         <Dictionary Theme="Default"><Color Key="CardBg">#FF808080</Color></Dictionary>
//         <Dictionary Theme="Light"><Color Key="CardBg">#FFFFFFFF</Color></Dictionary>
//         <Dictionary Theme="Dark"><Color Key="CardBg">#FF202020</Color></Dictionary>
//         <Dictionary Theme="HighContrast"><Color Key="CardBg">#FF000000</Color></Dictionary>
//       </ThemeDictionaries>
//       <Button Background="{ThemeResource CardBg}"/>
//     </Panel>
//     每级主题查找顺序：当前主题名 → Default → 父控件；主题名不限于 Light / Dark。
//     文档根节点直接是 Panel / TextBlock 等控件，资源作为控件子节点声明，无需 Page 包装。
//   * ThemeResource 在控件上登记「属性 + 资源键」绑定，切换主题只重放绑定：
//     Load(xml) 与 LoadFile(path) 都不重新解析 XML，控件身份与事件绑定保持不变。
//   * Name → Document::Find 按名取句柄（也写进 Control::Name）
//
// 明确不做（设计决定）：
//   * DataTemplate / 绑定引擎 —— 列表项在代码里构建并绑定
//   * Style 资源 / VisualState —— 外观由控件默认样式 + 元素属性覆盖
//   * 事件属性（Click="..."）—— 事件一律在 code-behind 订阅
//
// 用法：
//   auto doc = gui::markup::LoadFile(L"res/controls/SearchBar.xaml");
//   auto& search = doc.Find<gui::TextBox>(L"SearchBox");
//   search.TextChanged([&] { ... });
//   rootPanel->AddChild(doc.root);
//
//   热重载（改完 xml 不用重启）：
//   LoadFile 会自动登记来源文件，调试检视窗口的「热重载」按钮默认调用
//   ReloadAll()，也可以自己调 —— 属性就地刷新，控件身份与事件绑定都保留。
//
// 必须在 UI 线程使用（与底层控件一致）。
//====================================================================

#include "gui/Core/Types.h"

#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>

namespace gui
{
	class Control;

	namespace markup
	{
		/// 资源类型由 Core 提供，控件与标记加载器共用同一套字典。
		using ResourceValue = gui::ResourceValue;
		using ResourceMap = gui::ResourceMap;

		/// Fluent 主题令牌默认表（名字与 include/gui/Theme/Fluent.h 的常量一致）。
		/// LoadFile / Load 默认把这张表作为 ThemeResource 的全局兜底。
		ResourceMap FluentResources();

		/// 加载 / 查找失败。message 已带 "source:line" 前缀。
		class MarkupError : public std::runtime_error
		{
		public:
			explicit MarkupError(std::wstring message);
			const std::wstring &Message() const noexcept { return m_message; }

		private:
			std::wstring m_message;
		};

		/// 加载结果：根控件 + 命名表。
		struct Document
		{
			std::shared_ptr<Control> root;
			std::unordered_map<std::wstring, Control *> names;

			/// 按 Name 取控件；不存在返回 nullptr
			Control *Find(std::wstring_view name) const;
			bool TryFind(const std::wstring &name, Control *&out) const;

			/// 按名取控件并校验类型；名字不存在或类型不符时抛 MarkupError。
			/// 调用处需已 include 对应控件头（T 必须完整）。
			template <typename T>
			T &Find(const std::wstring &name) const
			{
				Control *found = Find(name);
				if (!found)
				{
					throw MarkupError(L"Find：名字 '" + name + L"' 不存在");
				}
				if (auto *typed = dynamic_cast<T *>(found))
				{
					return *typed;
				}
				throw MarkupError(L"Find：'" + name + L"' 的类型不符");
			}
		};

		/// 从字符串加载。sourceName 仅用于报错定位（通常是路径或逻辑名）。
		/// extraResources 并入根控件 Resources，覆盖根级同名静态资源。
		/// 注意不叫 LoadString —— windows.h 把 LoadString 定义成了宏。
		Document Load(const std::wstring &xml, const std::wstring &sourceName,
					  const ResourceMap &extraResources = {});

		/// 从文件加载（UTF-8 / UTF-8 BOM / UTF-16LE BOM 自动识别）。
		/// 加载成功会自动登记「根控件 ↔ 来源文件」，之后可直接调用 ReloadAll
		/// 热重载（调试检视窗口的「热重载」按钮就是这么用的）。
		Document LoadFile(const std::wstring &path, const ResourceMap &extraResources = {});

		///================================================================
		/// 热重载
		///
		/// 设计：不重建控件树，而是重新解析文件，把属性 / 文本就地刷到现有
		/// 控件上。控件身份（Control*）保持不变，因此代码里绑的事件回调、
		/// 代码创建的自绘子控件（挂进 XML 占位容器的那些）全都还在 ——
		/// 这正是「改颜色 / 字号 / 间距 / 文案 / 开关」这类调整最常用的场景。
		///
		/// 只刷新文件里改动过的属性（跟上一版解析结果逐项比对）：改值、新增属性、
		/// 删掉属性（恢复默认值）都算数，所以运行时写进控件的文案 / 状态不会被无辜冲掉；
		/// 元素被代码挪到别的父级时按 Name 递归找到，不会重复补建。
		///
		/// 边界（明确不做）：
		///   * 文件里新增的元素不会补建 —— 控件与事件绑定都在代码里，凭空插一份
		///     只会是「有画面没行为」，需要时请重跑加载逻辑；
		///   * 文件里删掉的元素不会被移除（代码可能还持有它）；
		///   * 需要整树重建（例如自定义容器重新接管子节点）时，宿主用
		///     App::SetMarkupReloadHandler 注册自己的回调覆盖默认行为。
		///================================================================

		/// 热重载结果
		struct ReloadReport
		{
			int documents = 0;	///< 重新解析成功的文档数
			int updated = 0;	///< 就地刷新的控件数
			int skipped = 0;	///< 文件里新增、但现有控件树里没有对应元素（不补建，仅计数）
			std::wstring error; ///< 首个失败信息（解析 / 属性写入），空 = 全部成功
		};

		/// 登记「文档根 ↔ 来源文件」。LoadFile 已自动登记；用 Load(xml, 路径)
		/// 或自己缓存根控件的宿主可以手动补一条（没有基线：刷新元素里写到的全部内容）。
		/// 同一对（root, path）重复登记只更新资源表。内部持有弱引用，控件释放后自动失效。
		void Track(const std::shared_ptr<Control> &root, std::wstring path,
				   ResourceMap extraResources = {});

		/// 热重载所有登记过的文档。
		ReloadReport ReloadAll();

		/// 只热重载某个根（必须来自 LoadFile / Track）。
		ReloadReport Reload(Control *root);
	} // namespace markup
} // namespace gui
