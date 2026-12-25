#pragma once

//====================================================================
// 标记语言用的 XML 子集解析器（零依赖实现细节，不进公开头）。
//
// 支持：元素 / 属性（单双引号）/ 自闭合 / 文本内容 / 注释 / 处理指令
//       实体：&amp; &lt; &gt; &quot; &apos; &#dd; &#xhh;
// 不支持：DTD、CDATA、命名空间语义（冒号只是名字字符）——
//       标记方言用不到这些。
//
// 输入必须是 UTF-16（调用方负责文件读取与编码转换）。
//====================================================================

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace gui::markup
{
	/// 解析出的节点树。text 是"直接文本内容"（实体已展开，含空白；
	/// 加载器负责 trim 与合法性判断），children 是子元素。
	struct XmlNode
	{
		std::wstring name;
		int line = 0;
		std::vector<std::pair<std::wstring, std::wstring>> attrs;
		std::vector<XmlNode> children;
		std::wstring text;
	};

	/// 解析失败。message 已含行号。
	class ParseError : public std::runtime_error
	{
	public:
		ParseError(std::wstring message)
			: std::runtime_error("XML parse error"), m_message(std::move(message)) {}
		const std::wstring &Message() const noexcept { return m_message; }

	private:
		std::wstring m_message;
	};

	/// 解析整个文档，返回所有顶层元素。常规文件只有 1 个；
	/// 允许「<Resources> + 布局根」这种两段式写法（顺序不限）。
	std::vector<XmlNode> ParseXmlDocument(const std::wstring &source);

	/// 解析整个文档（要求恰有一个根元素）。
	XmlNode ParseXml(const std::wstring &source);
} // namespace gui::markup
