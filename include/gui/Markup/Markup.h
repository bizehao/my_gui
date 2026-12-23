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
//   * {ThemeResource X} / {StaticResource X} 资源引用（Fluent 令牌）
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
		/// 资源值：颜色 / 浮点（字号、长度）/ 字符串
		using ResourceValue = std::variant<Color, float, std::wstring>;
		using ResourceMap = std::unordered_map<std::wstring, ResourceValue>;

		/// Fluent 主题令牌默认表（名字与 include/gui/Theme/Fluent.h 的常量一致）。
		/// LoadFile / LoadString 默认把这张表并进查找集。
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
		/// extraResources 会覆盖同名 Fluent 令牌。
		/// 注意不叫 LoadString —— windows.h 把 LoadString 定义成了宏。
		Document Load(const std::wstring &xml, const std::wstring &sourceName,
					  const ResourceMap &extraResources = {});

		/// 从文件加载（UTF-8 / UTF-8 BOM / UTF-16LE BOM 自动识别）。
		Document LoadFile(const std::wstring &path, const ResourceMap &extraResources = {});
	} // namespace markup
} // namespace gui
