#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include <winrt/base.h>

namespace gui
{
	class Window;
	class ScrollView;
	class TextBlock;
	class Control;
	class TreeView;
	class TreeViewNode;

	/// 调试检视窗口：用 TreeView 展示某个顶级窗口的完整控件树，
	/// 选中（或 Alt+悬浮）某个节点时，在下方显示该控件的 DebugInfo。
	///
	/// 不计入 App 的窗口计数（关闭它不会退出进程，也不阻塞主窗口关闭后退出）；
	/// 用户点关闭按钮即同步关闭调试开关。
	class DebugWindow
	{
	public:
		DebugWindow();
		~DebugWindow();

		DebugWindow(const DebugWindow&) = delete;
		DebugWindow& operator=(const DebugWindow&) = delete;

		/// 创建并显示窗口（置顶、不抢前台焦点）。已创建则空跑成功。
		bool Create();
		/// 销毁窗口（幂等，可重入）。
		void Destroy();
		bool IsValid() const noexcept;

		/// 设置要检视的窗口根控件；切换窗口时会重建树。传 nullptr 清空。
		/// overlay 是该窗口的覆盖层（popup / tooltip 挂在上面，与根面板平级），
		/// 非空时作为第二棵树根一起显示。
		void SetInspectedRoot(Control* root, Control* overlay = nullptr);
		/// 选中并展开到指定控件，同时显示其属性（供 Alt+悬浮使用）。
		void ShowControl(Control* ctl);
		/// 替换下方详情面板的文本，并把滚动条复位到顶部。仅 UI 线程调用。
		void SetContent(const std::wstring& text);

		/// 调试窗口自身的根控件；App 用它过滤「悬浮目标落在调试窗口内部」的情况。
		Control* Root() const;

		/// 窗口被用户关闭时的回调（App 用来同步关闭调试开关）。
		void SetOnClose(std::function<void()> cb) { m_onClose = std::move(cb); }

		/// 热重载回调：工具条的「热重载」按钮点击时调用。
		/// 宿主在里面重新读取界面描述文件并重建界面树，回调返回后本窗口刷新控件树。
		void SetOnReload(std::function<void()> cb) { m_onReload = std::move(cb); }

	private:
		void RebuildTree();
		void OnNodeSelected(TreeViewNode* node);
		void OnRefreshTick();
		/// 按当前选中控件重算属性文本；内容未变化时不重设，避免无谓重排版
		void RefreshDetails();
		void StartRefreshTimer();
		void StopRefreshTimer();

		std::unique_ptr<Window> m_window;
		std::shared_ptr<TreeView> m_tree;
		std::shared_ptr<ScrollView> m_scroll;
		std::shared_ptr<TextBlock> m_text;
		/// 详情面板当前显示的文本（用于判断实时刷新是否需要更新）
		std::wstring m_contentText;
		std::function<void()> m_onClose;
		std::function<void()> m_onReload;
		winrt::event_token m_destroyToken{};
		winrt::event_token m_timerToken{};
		bool m_destroyed = false;

		std::weak_ptr<Control> m_root;
		/// 覆盖层（popup / tooltip 的挂载面板），作为第二棵树根
		std::weak_ptr<Control> m_overlayRoot;
		std::weak_ptr<Control> m_selectedControl;
		// node → 对应控件（weak，防止控件被释放后悬垂）
		std::unordered_map<TreeViewNode*, std::weak_ptr<Control>> m_controlByNode;
		// control → 对应节点（重建时刷新，仅当次有效）
		std::unordered_map<Control*, TreeViewNode*> m_nodeByControl;
	};
} // namespace gui
