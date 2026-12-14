#include "gui/Core/DebugWindow.h"

#include "gui/Core/App.h"
#include "gui/Core/ContentControl.h"
#include "gui/Core/Control.h"
#include "gui/Core/Window.h"
#include "gui/Controls/ScrollView.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TreeView.h"
#include "gui/Core/Types.h"
#include "gui/Dsl.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <typeinfo>
#include <unordered_set>

namespace gui
{
	using namespace gui::ui;

	namespace
	{
		constexpr float kWindowWidth = 460.f;
		constexpr float kWindowHeight = 720.f;
		constexpr UINT_PTR kRefreshTimerId = 4001;
		constexpr const wchar_t* kHintText =
			L"左侧为当前窗口的控件树；点击节点或按住 Alt 悬浮控件，即可在此查看属性。";

		/// 把 typeid 名（MSVC: "class gui::Button"）整理成 "Button"，并附上 Name（若有）和子节点数
		std::wstring ControlLabel(Control* ctl)
		{
			std::string raw = typeid(*ctl).name();
			const char* p = raw.c_str();
			if (raw.rfind("class ", 0) == 0)
			{
				p += 6;
			}
			else if (raw.rfind("struct ", 0) == 0)
			{
				p += 7;
			}
			std::string s(p);
			const auto pos = s.find_last_of("::");
			if (pos != std::string::npos)
			{
				s = s.substr(pos + 1);
			}
			std::wstring label(s.begin(), s.end());
			if (!ctl->Name().empty())
			{
				label += L" 「" + ctl->Name() + L"」";
			}
			int childCount = 0;
			if (auto* cc = dynamic_cast<ContentControl*>(ctl))
			{
				childCount = static_cast<int>(cc->Children().size());
			}
			if (childCount > 0)
			{
				label += L" (" + std::to_wstring(childCount) + L")";
			}
			return label;
		}

		using NodeMap = std::unordered_map<gui::TreeViewNode*, std::weak_ptr<Control>>;

		/// 递归构建控件树对应的 gui::TreeViewNode 树，并填充 node↔control 映射
		std::shared_ptr<gui::TreeViewNode> BuildSubtree(Control* ctl, NodeMap& byNode,
			std::unordered_map<Control*, gui::TreeViewNode*>& byControl)
		{
			auto node = gui::TreeViewNode::Create(ControlLabel(ctl));
			byNode[node.get()] = ctl->weak_from_this();
			byControl[ctl] = node.get();
			if (auto* cc = dynamic_cast<ContentControl*>(ctl))
			{
				for (const auto& child : cc->Children())
				{
					if (child)
					{
						node->AddChild(BuildSubtree(child.get(), byNode, byControl));
					}
				}
			}
			return node;
		}

		/// 比较「当前树节点」与「实时控件子树」是否结构一致（按 Control* 身份 + 子节点数）
		bool SameSubtree(Control* ctl, gui::TreeViewNode* node, const NodeMap& byNode)
		{
			if (!node)
			{
				return false;
			}
			auto it = byNode.find(node);
			if (it == byNode.end())
			{
				return false;
			}
			auto mapped = it->second.lock();
			if (!mapped || mapped.get() != ctl)
			{
				return false;
			}
			int liveCount = 0;
			if (auto* cc = dynamic_cast<ContentControl*>(ctl))
			{
				liveCount = static_cast<int>(cc->Children().size());
			}
			if (liveCount != static_cast<int>(node->Children().size()))
			{
				return false;
			}
			if (auto* cc = dynamic_cast<ContentControl*>(ctl))
			{
				int i = 0;
				for (const auto& child : cc->Children())
				{
					if (!SameSubtree(child.get(), node->Children()[i].get(), byNode))
					{
						return false;
					}
					++i;
				}
			}
			return true;
		}

		void CollectExpanded(gui::TreeViewNode* node, const NodeMap& byNode,
			std::unordered_set<Control*>& out)
		{
			auto it = byNode.find(node);
			if (it != byNode.end())
			{
				if (auto c = it->second.lock())
				{
					if (node->IsExpanded())
					{
						out.insert(c.get());
					}
				}
			}
			for (const auto& c : node->Children())
			{
				CollectExpanded(c.get(), byNode, out);
			}
		}

		void ApplyExpanded(gui::TreeViewNode* node, const NodeMap& byNode,
			const std::unordered_set<Control*>& expanded)
		{
			auto it = byNode.find(node);
			if (it != byNode.end())
			{
				if (auto c = it->second.lock())
				{
					if (expanded.count(c.get()))
					{
						node->IsExpanded(true);
					}
				}
			}
			for (const auto& c : node->Children())
			{
				ApplyExpanded(c.get(), byNode, expanded);
			}
		}
	} // namespace

	DebugWindow::DebugWindow() = default;

	DebugWindow::~DebugWindow()
	{
		Destroy();
	}

	bool DebugWindow::IsValid() const noexcept
	{
		return !m_destroyed && m_window && m_window->IsValid();
	}

	Control* DebugWindow::Root() const
	{
		return m_window ? m_window->RootPanel() : nullptr;
	}

	bool DebugWindow::Create()
	{
		if (m_window)
		{
			return true;
		}
		m_destroyed = false;

		// countTowardQuit=false：调试窗口不参与 App 的退出计数，也不被当作可检视窗口
		m_window = std::make_unique<Window>(
			L"my_gui 调试检视", nullptr, WS_OVERLAPPEDWINDOW, /*countTowardQuit*/ false);

		// 尺寸：DIP，由 Window 内部换算成物理像素
		m_window->SetSize(kWindowWidth, kWindowHeight);

		// 位置：主显示器工作区右上角
		RECT work{};
		if (::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0))
		{
			RECT wr{};
			::GetWindowRect(m_window->Handle(), &wr);
			m_window->SetPosition(work.right - (wr.right - wr.left), work.top);
		}

		// 置顶，但不抢占前台焦点（主窗口仍可直接接收 Alt / 鼠标消息）
		::SetWindowPos(m_window->Handle(), HWND_TOPMOST, 0, 0, 0, 0,
			SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

		// 内容：根面板 → 白底容器 → SplitContainer（上：控件树；下：详情，中间分隔条可拖动调整高度）
		auto tree = TreeView_().RowHeight(28).Indent(20);
		m_tree = tree.self;
		m_tree->SelectionChanged([this](gui::TreeViewNode* node) { OnNodeSelected(node); });

		auto details = Text_(kHintText).FontSize(12).Foreground("#FF111827");
		m_text = details.self;

		auto detailsScroll = ScrollView_()
			.Width(DimensionValue::Percent(100))
			.VerticalScrollMode(ScrollMode::Enabled)
			.HorizontalScrollMode(ScrollMode::Enabled)
			.Padding(8)
			.Content(details);
		m_scroll = detailsScroll.self;

		// 主方向尺寸由 SplitContainer 接管，不再给 tree / detailsScroll 设固定高度。
		// 初始给详情区留 240（与改造前一致），两栏各保留 120 的最小高度。
		auto split = SplitContainer_()
			.Direction(gui::Orientation::Vertical)
			.SplitOffset(kWindowHeight - 240.0f)
			.MinPane1Length(120.0f)
			.MinPane2Length(120.0f)
			.Pane1(tree.self)
			.Pane2(detailsScroll.self);

		auto bg = Flex_(gui::FlexDirection::Column, 0)
			.Background("#FFFFFFFF")
			.Width(DimensionValue::Percent(100))
			.Height(DimensionValue::Percent(100))
			.Children({ FlexItem(split).Grow(1) });

		m_window->RootPanel()->AddChild(bg);

		// 用户关闭窗口时通知 App 同步关闭调试开关。
		// 注意：必须把 cb() 投递到消息队列延后执行——它会触发 App 销毁
		// DebugWindow（进而销毁本 Window 对象），而此刻我们正处于
		// Window::OnDestroyMsg 的调用栈中；同步销毁会释放正在执行方法的
		// Window 对象，导致 OnDestroyMsg 后续访问 this 时 UAF 崩溃。
		m_destroyToken = m_window->Destroyed([this]() {
			if (m_destroyed)
			{
				return; // 由 DebugWindow::Destroy 触发的销毁，忽略
			}
			m_destroyed = true;
			StopRefreshTimer();
			m_tree.reset();
			m_text.reset();
			m_scroll.reset();
			m_controlByNode.clear();
			m_nodeByControl.clear();
			auto cb = std::move(m_onClose);
			m_onClose = nullptr;
			if (!cb)
			{
				return;
			}
			auto dq = App::Get().DispatcherQueue();
			if (dq)
			{
				// 不捕获 this：延后执行时 DebugWindow/Window 可能已被释放，
				// 只携带 cb 本身即可安全调用。
				dq.TryEnqueue([cb = std::move(cb)]() { cb(); });
			}
			else
			{
				cb();
			}
			});

		StartRefreshTimer();

		m_window->Show(SW_SHOWNOACTIVATE);
		return true;
	}

	void DebugWindow::Destroy()
	{
		if (m_destroyed)
		{
			return;
		}
		m_destroyed = true;
		StopRefreshTimer();
		m_tree.reset();
		m_text.reset();
		m_scroll.reset();
		m_controlByNode.clear();
		m_nodeByControl.clear();
		if (m_window)
		{
			// 先取消订阅，避免 m_window->Destroy() 触发回调导致重入
			if (m_destroyToken)
			{
				m_window->Destroyed(m_destroyToken);
				m_destroyToken = {};
			}
			m_window->Destroy();
			m_window.reset();
		}
		m_onClose = nullptr;
	}

	void DebugWindow::StartRefreshTimer()
	{
		if (!m_window || !m_window->IsValid())
		{
			return;
		}
		::SetTimer(m_window->Handle(), kRefreshTimerId, 500, nullptr);
		m_timerToken = m_window->Timer([this](UINT id) {
			if (id == static_cast<UINT>(kRefreshTimerId))
			{
				OnRefreshTick();
			}
			});
	}

	void DebugWindow::StopRefreshTimer()
	{
		if (m_window && m_window->IsValid())
		{
			::KillTimer(m_window->Handle(), kRefreshTimerId);
		}
		if (m_timerToken && m_window)
		{
			m_window->Timer(m_timerToken);
			m_timerToken = {};
		}
	}

	void DebugWindow::OnRefreshTick()
	{
		if (!IsValid() || !m_tree)
		{
			return;
		}
		// 检视的窗口若已关闭，尝试切到下一个可检视窗口
		if (m_root.expired())
		{
			if (Control* r = App::Get().InspectableRoot())
			{
				m_root = r->weak_from_this();
			}
		}
		RebuildTree();
	}

	void DebugWindow::SetInspectedRoot(Control* root)
	{
		if (!m_tree)
		{
			return;
		}
		auto cur = m_root.lock();
		const bool sameRoot = (cur.get() == root);
		if (sameRoot && !m_tree->Roots().empty())
		{
			return; // 同一窗口且树已构建，结构刷新交给定时器
		}
		m_root = root ? root->weak_from_this() : std::weak_ptr<Control>{};
		m_controlByNode.clear();
		m_nodeByControl.clear();
		RebuildTree();
	}

	void DebugWindow::ShowControl(Control* ctl)
	{
		if (!ctl || !m_tree)
		{
			return;
		}
		// 走到根，必要时切换检视窗口（会重建树并刷新映射）
		Control* root = ctl;
		while (root->Parent())
		{
			root = root->Parent();
		}
		SetInspectedRoot(root);
		RebuildTree(); // 确保映射是最新的（刚添加的控件也能命中）

		auto it = m_nodeByControl.find(ctl);
		if (it == m_nodeByControl.end())
		{
			return;
		}
		gui::TreeViewNode* node = it->second;
		for (gui::TreeViewNode* p = node->Parent(); p; p = p->Parent())
		{
			p->IsExpanded(true);
		}
		m_tree->SelectedNode(node);
		m_tree->ScrollIntoView(node);
	}

	void DebugWindow::SetContent(const std::wstring& text)
	{
		if (!m_text)
		{
			return;
		}
		m_text->Text(text);
		if (m_scroll)
		{
			m_scroll->ScrollTo(0.0f, 0.0f);
		}
	}

	void DebugWindow::OnNodeSelected(gui::TreeViewNode* node)
	{
		if (!node)
		{
			SetContent(kHintText);
			m_selectedControl.reset();
			App::Get().HighlightControl(nullptr);
			return;
		}
		auto it = m_controlByNode.find(node);
		if (it == m_controlByNode.end())
		{
			return;
		}
		auto ctl = it->second.lock();
		if (!ctl)
		{
			SetContent(L"（该控件已释放）");
			m_selectedControl.reset();
			App::Get().HighlightControl(nullptr);
			return;
		}
		m_selectedControl = ctl->weak_from_this();
		SetContent(ctl->DebugInfo());
		// 点亮该控件对应的红色高亮（m_debugHighlightVisual）
		App::Get().HighlightControl(ctl.get());
	}

	void DebugWindow::RebuildTree()
	{
		if (!m_tree)
		{
			return;
		}
		auto root = m_root.lock();
		if (!root)
		{
			if (!m_tree->Roots().empty())
			{
				m_controlByNode.clear();
				m_nodeByControl.clear();
				m_tree->SetRoots({});
			}
			return;
		}

		// 结构未变则跳过，保留展开 / 选择 / 滚动状态
		const auto& curRoots = m_tree->Roots();
		if (!curRoots.empty() && SameSubtree(root.get(), curRoots[0].get(), m_controlByNode))
		{
			return;
		}

		// 快照：当前树里展开的控件 + 当前选中控件
		std::unordered_set<Control*> expanded;
		for (const auto& r : curRoots)
		{
			CollectExpanded(r.get(), m_controlByNode, expanded);
		}
		// 首次构建（树为空）时默认展开根，避免一进来只看到一个折叠的根
		if (curRoots.empty())
		{
			expanded.insert(root.get());
		}
		auto selected = m_selectedControl.lock();

		// 构建新树并刷新映射
		NodeMap newByNode;
		std::unordered_map<Control*, gui::TreeViewNode*> newByControl;
		auto newRoot = BuildSubtree(root.get(), newByNode, newByControl);

		// 恢复展开状态（按 Control* 身份匹配），并展开到当前选中节点
		ApplyExpanded(newRoot.get(), newByNode, expanded);
		if (selected)
		{
			for (Control* p = selected.get(); p; )
			{
				auto it = newByControl.find(p);
				if (it != newByControl.end())
				{
					it->second->IsExpanded(true);
				}
				// 向上走父链：通过映射反查父节点不便，直接用控件的 Parent()
				p = p->Parent();
			}
		}

		m_controlByNode = std::move(newByNode);
		m_nodeByControl = std::move(newByControl);
		m_tree->SetRoots({ newRoot });

		// 恢复选择
		if (selected)
		{
			auto it = m_nodeByControl.find(selected.get());
			if (it != m_nodeByControl.end())
			{
				m_tree->SelectedNode(it->second);
				m_tree->ScrollIntoView(it->second);
			}
		}
	}
} // namespace gui
