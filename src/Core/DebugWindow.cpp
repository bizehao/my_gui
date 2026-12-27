#include "gui/Core/DebugWindow.h"

#include "gui/Core/App.h"
#include "gui/Core/ContentControl.h"
#include "gui/Core/Control.h"
#include "gui/Core/Window.h"
#include "gui/Controls/Button.h"
#include "gui/Controls/ScrollView.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TreeView.h"
#include "gui/Core/Types.h"
#include "gui/Theme/Fluent.h"
#include "gui/Dsl.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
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
		constexpr float kToolbarHeight = 44.f;
		constexpr UINT_PTR kRefreshTimerId = 4001;
		constexpr const wchar_t* kHintText =
			L"左侧为当前窗口的控件树；点击节点或按住 Alt 悬浮控件，即可在此查看属性。";

		/// 把文本放进剪贴板（CF_UNICODETEXT）；失败时静默忽略
		void CopyText(const std::wstring& text)
		{
			if (!::OpenClipboard(nullptr))
			{
				return;
			}
			::EmptyClipboard();
			const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
			if (HGLOBAL handle = ::GlobalAlloc(GMEM_MOVEABLE, bytes))
			{
				if (void* dst = ::GlobalLock(handle))
				{
					std::memcpy(dst, text.c_str(), bytes);
					::GlobalUnlock(handle);
					if (::SetClipboardData(CF_UNICODETEXT, handle) != nullptr)
					{
						handle = nullptr; // 所有权已交给系统
					}
				}
				if (handle != nullptr)
				{
					::GlobalFree(handle);
				}
			}
			::CloseClipboard();
		}

		/// 把 typeid 名（MSVC: "class gui::Button"）整理成 "Button"，并附上 Name、
		/// 子节点数与状态标记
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
			if (ctl->Visibility() == Visibility::Collapsed)
			{
				label += L" [Collapsed]";
			}
			if (!ctl->IsEnabled())
			{
				label += L" [Disabled]";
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
						node->AddChild(BuildSubtree(child, byNode, byControl));
					}
				}
			}
			return node;
		}

		/// 比较「当前树节点」与「实时控件子树」（按 Control* 身份 + 子节点数）。
		/// 结构一致时顺带刷新节点标签——文本内容、实际尺寸、可见性会随交互变化而
		/// 结构不变；标签变化只会重绑可见行，不会重置树的滚动位置。
		bool SyncSubtree(Control* ctl, gui::TreeViewNode* node, const NodeMap& byNode)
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
			auto* cc = dynamic_cast<ContentControl*>(ctl);
			if (cc)
			{
				liveCount = static_cast<int>(cc->Children().size());
			}
			if (liveCount != static_cast<int>(node->Children().size()))
			{
				return false;
			}

			const std::wstring label = ControlLabel(ctl);
			if (node->Text() != label)
			{
				node->Text(label);
			}

			if (cc)
			{
				int i = 0;
				for (const auto& child : cc->Children())
				{
					if (!SyncSubtree(child, node->Children()[i].get(), byNode))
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

		// 内容：根面板 → 白底容器 → 工具条 + SplitContainer（上：控件树；下：详情，中间分隔条可拖动调整高度）
		auto tree = TreeView_().RowHeight(28).Indent(20);
		m_tree = tree.self;
		m_tree->SelectionChanged([this](gui::TreeViewNode* node) { OnNodeSelected(node); });

		auto details = Text_(kHintText).FontSize(12);
		m_text = details.self;
		m_contentText = kHintText;

		auto detailsScroll = ScrollView_()
			.Width(DimensionValue::Percent(100))
			.VerticalScrollMode(ScrollMode::Enabled)
			.HorizontalScrollMode(ScrollMode::Enabled)
			.Padding(8)
			.Content(details);
		m_scroll = detailsScroll.self;

		// 工具条：立即刷新 / 热重载界面 / 批量展开折叠 / 复制当前属性文本（便于贴给他人排查）
		auto toolbar = Flex_(gui::FlexDirection::Row, 8)
			.Height(kToolbarHeight)
			.Padding(6)
			.AlignItems(gui::FlexAlign::Center)
			.Children({
				Button_(L"刷新").FontSize(12).OnClick([this]() {
					RebuildTree();
					RefreshDetails();
					}),
				// 热重载：宿主注册了回调就用宿主的（整树重建），
				// 否则走库的默认实现：重新解析标记文件、就地把属性刷到现有控件上
				// （控件身份不变，事件与代码自建的子控件都保留）
				Button_(L"热重载").FontSize(12).OnClick([this]() {
					if (m_onReload)
					{
						m_onReload();
					}
					else
					{
						if (const std::wstring error = App::ReloadMarkup(); !error.empty())
						{
							SetContent(L"热重载失败：" + error);
							return; // 保留原树，便于对着错误定位
						}
					}
					RebuildTree();
					RefreshDetails();
					}),
				Button_(L"展开").FontSize(12).OnClick([this]() {
					if (m_tree) m_tree->ExpandAll();
					}),
				Button_(L"折叠").FontSize(12).OnClick([this]() {
					if (m_tree) m_tree->CollapseAll();
					}),
				Button_(L"复制").FontSize(12).OnClick([this]() {
					CopyText(m_contentText);
					}),
				Button_(L"取消选中").FontSize(12).OnClick([this]() {
					if (m_tree) m_tree->SelectedNode(nullptr);
					}),
			});
		toolbar.self->Background(PseudoClass::None, fluent::SolidBackgroundFillColorBase);
		toolbar.self->SetThemeBinding(L"Background", L"SolidBackgroundFillColorBase",
			ThemeResourceTarget::Background);

		// 主方向尺寸由 SplitContainer 接管，不再给 tree / detailsScroll 设固定高度。
		// 初始给详情区留 240（与改造前一致），两栏各保留 120 的最小高度。
		auto split = SplitContainer_()
			.Direction(gui::Orientation::Vertical)
			.SplitOffset(kWindowHeight - kToolbarHeight - 240.0f)
			.MinPane1Length(120.0f)
			.MinPane2Length(120.0f)
			.Pane1(tree.self)
			.Pane2(detailsScroll.self);

		auto bg = Flex_(gui::FlexDirection::Column, 0)
			.Width(DimensionValue::Percent(100))
			.Height(DimensionValue::Percent(100))
			.Children({ FlexItem(toolbar), FlexItem(split).Grow(1) });
		bg.self->Background(PseudoClass::None, fluent::LayerFillColorAlt);
		bg.self->SetThemeBinding(L"Background", L"LayerFillColorAlt", ThemeResourceTarget::Background);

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
		RefreshDetails();
	}

	void DebugWindow::SetInspectedRoot(Control* root, Control* overlay)
	{
		if (!m_tree)
		{
			return;
		}
		auto cur = m_root.lock();
		auto curOverlay = m_overlayRoot.lock();
		const bool sameRoot = (cur.get() == root) && (curOverlay.get() == overlay);
		if (sameRoot && !m_tree->Roots().empty())
		{
			return; // 同一窗口且树已构建，结构刷新交给定时器
		}
		m_root = root ? root->weak_from_this() : std::weak_ptr<Control>{};
		m_overlayRoot = overlay ? overlay->weak_from_this() : std::weak_ptr<Control>{};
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
		// 走到根，必要时切换检视窗口（会重建树并刷新映射）。
		// 命中当前两棵树根之一时不动，保留「内容根 + 覆盖层」的组合，
		// 否则 popup 里的控件会把覆盖层单独顶成唯一根。
		Control* root = ctl;
		while (root->Parent())
		{
			root = root->Parent();
		}
		if (root != m_root.lock().get() && root != m_overlayRoot.lock().get())
		{
			SetInspectedRoot(root);
		}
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
		m_contentText = text;
		m_text->Text(text);
		if (m_scroll)
		{
			m_scroll->ScrollTo(0.0f, 0.0f);
		}
	}

	void DebugWindow::RefreshDetails()
	{
		if (!m_text)
		{
			return;
		}
		auto ctl = m_selectedControl.lock();
		if (!ctl)
		{
			return; // 没有选中控件（或已被释放）：保留当前显示内容
		}
		std::wstring text = ctl->DebugInfo();
		if (text == m_contentText)
		{
			return; // 内容未变：不重设，避免无谓重排版
		}
		// 实时刷新保留滚动位置，方便观察布局 / 状态变化
		m_contentText = std::move(text);
		m_text->Text(m_contentText);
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
		auto overlay = m_overlayRoot.lock();
		if (!root && !overlay)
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
		const size_t wantRoots = (root ? 1u : 0u) + (overlay ? 1u : 0u);
		if (curRoots.size() == wantRoots
			&& (!root || SyncSubtree(root.get(), curRoots[0].get(), m_controlByNode))
			&& (!overlay || SyncSubtree(overlay.get(), curRoots.back().get(), m_controlByNode)))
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
			if (root) expanded.insert(root.get());
			if (overlay) expanded.insert(overlay.get());
		}
		auto selected = m_selectedControl.lock();

		// 构建新树并刷新映射
		NodeMap newByNode;
		std::unordered_map<Control*, gui::TreeViewNode*> newByControl;
		std::vector<std::shared_ptr<gui::TreeViewNode>> newRoots;
		if (root) newRoots.push_back(BuildSubtree(root.get(), newByNode, newByControl));
		if (overlay) newRoots.push_back(BuildSubtree(overlay.get(), newByNode, newByControl));

		// 恢复展开状态（按 Control* 身份匹配），并展开到当前选中节点
		for (const auto& newRoot : newRoots)
		{
			ApplyExpanded(newRoot.get(), newByNode, expanded);
		}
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
		m_tree->SetRoots(std::move(newRoots));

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
