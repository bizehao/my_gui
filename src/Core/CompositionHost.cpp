#include <windowsx.h>
#include <dwmapi.h>
#include "gui/Core/CompositionHost.h"
#include "gui/Core/Control.h"
#include "gui/Core/App.h"
#include "gui/Core/Panel.h"
#include "gui/Controls/Popup.h"
#include "gui/Controls/ContextMenu.h"
#include "gui/Controls/ToolTip.h"
#include <windows.ui.composition.interop.h>
#include "gui/Rendering/D2D.h"
#include "gui/Theme/ThemeResources.h"
#include "gui/Util/Util.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace gui
{
	namespace
	{
		/// 子树 UiHost 代理的公共部分：把控件侧的调用原样转给 CompositionHost。
		/// 布局 / 渲染这类"脏哪棵树"的请求留给 RootHost / OverlayHost 各自实现。
		class UiHostImpl : public UiHost
		{
		public:
			explicit UiHostImpl(CompositionHost &proxy) : m_proxy{ proxy } {}

			Point ClientToScreen(Point point) const noexcept override
			{
				return m_proxy.ClientToScreen(point);
			}

			HWND HostHandle() const noexcept override { return m_proxy.HostHandle(); }

			void SetKeyboardTarget(Control *ctl) override { m_proxy.SetKeyboardTarget(ctl); }

			void OnControlDetached(Control &control) override { m_proxy.OnControlDetached(control); }

			CompositionHost *WindowHost() const noexcept override { return &m_proxy; }

			float GetDpiScale() const noexcept override { return m_proxy.GetDpiScale(); }

			UINT LogicalToPhysicalMap(UINT value) const noexcept override
			{
				return m_proxy.LogicalToPhysicalMap(value);
			}

		protected:
			CompositionHost &m_proxy;
		};

		/// 主内容树的宿主代理：布局请求重排主树（浮层随之一起解）。
		class RootHost final : public UiHostImpl
		{
		public:
			using UiHostImpl::UiHostImpl;

			void RequestLayout() override { m_proxy.RequestLayoutRoot(); }

			void RequestRender() override { m_proxy.RequestRenderRoot(); }
		};

		/// 浮层（popup / tooltip）的宿主代理：布局请求只重排浮层，不碰主树。
		class OverlayHost final : public UiHostImpl
		{
		public:
			using UiHostImpl::UiHostImpl;

			void RequestLayout() override { m_proxy.RequestOverlayLayout(); }

			void RequestRender() override { m_proxy.RequestRenderOverlay(); }
		};

		/// popup 的关闭时机是否包含 mode
		bool DismissOn(const Popup &popup, PopupDismissMode mode) noexcept
		{
			return (static_cast<std::uint32_t>(popup.DismissMode()) &
				static_cast<std::uint32_t>(mode)) != 0;
		}

		/// node 是否在 root 子树里（含 root 自身）
		bool IsInSubtree(const Control *node, const Control *root) noexcept
		{
			for (const Control *c = node; c != nullptr; c = c->Parent())
			{
				if (c == root)
				{
					return true;
				}
			}
			return false;
		}
	} // namespace
	//====================================================================
	// 构造 / 析构
	//====================================================================

	CompositionHost::CompositionHost() = default;
	CompositionHost::~CompositionHost()
	{
		// 主题订阅：窗口路径下 HandleDestroy 已注销；这里兜底无窗口 / 异常退出路径
		ThemeResources::Instance().ThemeChanged(m_themeChangedToken);

		// 窗口路径下 HandleDestroy 已清理；这里兜底无窗口 / 异常退出路径
		CancelToolTipTimers();

		// popup 已打开但宿主先销毁：断开反向指针，避免业务侧后续 Close() 访问悬空宿主
		for (auto &popup : m_popups)
		{
			popup->m_open = false;
			popup->m_host = nullptr;
			popup->m_root.reset();
		}
		m_popups.clear();

		// 浮层里的 tooltip 由 overlay Panel 持有，先断开引用再释放根面板
		m_toolTipView.reset();
		m_contextMenu.reset();
		m_overlayPanel = nullptr;
		m_panel = nullptr;
	}

	Panel* CompositionHost::RootPanel() const noexcept
	{
		return m_panel.get();
	}

	//====================================================================
	// Composition 管线初始化
	//====================================================================

	void CompositionHost::InitComposition(HWND hwnd)
	{
		m_hwnd = hwnd;

		if (!m_compositor)
		{
			m_compositor = winrt::Windows::UI::Composition::Compositor();
		}

		// Determine the DPI to use, according to the DPI awareness mode
		DPI_AWARENESS dpiAwareness = GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext());
		switch (dpiAwareness)
		{
			// Scale the window to the system DPI
		case DPI_AWARENESS_SYSTEM_AWARE:
			m_dpi = GetDpiForSystem();
			break;

			// Scale the window to the monitor DPI
		case DPI_AWARENESS_PER_MONITOR_AWARE:
			m_dpi = GetDpiForWindow(m_hwnd);
			break;
		}

		auto interop = m_compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
		auto r = reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(
			winrt::put_abi(m_winTarget));
		interop->CreateDesktopWindowTarget(hwnd, false, r);

		RECT rc{};
		::GetClientRect(hwnd, &rc);
		m_clientSize = Size{ static_cast<float>(rc.right - rc.left),
							 static_cast<float>(rc.bottom - rc.top) };

		m_rootVisual = m_compositor.CreateSpriteVisual();
		m_rootVisual.RelativeSizeAdjustment({ 1.0f, 1.0f });
		m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0x00, 0xFF, 0xFF, 0xFF }));
		m_winTarget.Root(m_rootVisual);

		// 背景层：默认铺不透明白，垫在根 Panel 之下（无 Acrylic 时的窗口底色）。
		// 开启 Acrylic 后由 SetBackdrop 换成 HostBackdropBrush + 色调，或保持透明交给 DWM。
		m_backdropTint = m_compositor.CreateSpriteVisual();
		m_backdropTint.RelativeSizeAdjustment({ 1.0f, 1.0f });
		m_backdropTint.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0xCC, 0xF3, 0xF3, 0xF3 }));
		m_backdropTint.IsVisible(false);
		// 先插色调、再插底色：InsertAtBottom 插到索引 0，最终顺序为 [底色, 色调, 内容...]
		m_rootVisual.Children().InsertAtBottom(m_backdropTint);

		// 主树 / 浮层各挂一个 UiHost 代理：控件沿 Panel 拿到的是代理，
		// 代理把请求转回本宿主，并按所属子树决定重排哪棵树。
		m_rootHost = std::make_unique<RootHost>(*this);
		m_overlayHost = std::make_unique<OverlayHost>(*this);

		m_panel = std::make_shared<Panel>();
		m_panel->Name(L"RootPanel");
		// 根面板没有父控件：传 nullptr，否则 Parent() 自指会让所有沿父链的遍历死循环
		m_panel->Attach(m_rootHost.get(), nullptr, m_rootVisual);

		// 浮层：主内容之上，独立 Yoga 根，专门承载 tooltip 等不参与主布局 / 命中的元素。
		m_overlayPanel = std::make_shared<Panel>();
		m_overlayPanel->Name(L"OverlayPanel");
		m_overlayPanel->Attach(m_overlayHost.get(), nullptr, m_rootVisual);

		// 主题变更：每个窗口 / 对话框各订阅一次，各自刷新自己的控件树与标题栏
		m_themeChangedToken = ThemeResources::Instance().ThemeChanged(
			[this](const std::wstring &themeName) { OnThemeChanged(themeName); });
	}

	//====================================================================
	// 主题：控件树重解析 + 窗口层外观
	//====================================================================

	void CompositionHost::OnThemeChanged(const std::wstring &themeName)
	{
		// fluent:: 的颜色变量已经是新主题的值：逐控件通知，让控件刷新
		// 构造期缓存的颜色 / 样式快照，并按新颜色重画。
		// 主树与浮层是两棵独立的树（popup / tooltip 在浮层），都要走一遍。
		const Control::VisitTreeFun notify = [](Control &control)
		{
			control.OnThemeChanged();
		};
		if (m_panel)
		{
			m_panel->VisitTree(notify);
		}
		if (m_overlayPanel)
		{
			m_overlayPanel->VisitTree(notify);
		}

		ApplyWindowTheme(themeName);
		RequestRenderRoot();
		RequestRenderOverlay();
	}

	void CompositionHost::ApplyWindowTheme(const std::wstring &themeName)
	{
		const bool dark = themeName == L"Dark";

		if (m_hwnd)
		{
			// 标题栏明暗：Win11 起按 caption color 走，Win10 20H1+ 用这个属性
			BOOL immersiveDark = dark ? TRUE : FALSE;
			::DwmSetWindowAttribute(m_hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE,
				&immersiveDark, sizeof(immersiveDark));
			// 标题栏底色：浅色 RGB(243,243,243) / 深色 RGB(32,32,32)
			const COLORREF caption = dark ? RGB(32, 32, 32) : RGB(243, 243, 243);
			::DwmSetWindowAttribute(m_hwnd, DWMWA_CAPTION_COLOR,
				&caption, sizeof(caption));
		}

		// 根视觉底色（无 Acrylic 时的窗口底色）跟随主题。
		// Acrylic（系统背景 / HostBackdropBrush）下这层要留给 DWM 或色调层，不动。
		if (m_rootVisual && !m_acrylic)
		{
			const winrt::Windows::UI::Color background = dark
				? winrt::Windows::UI::Color{ 0xFF, 0x20, 0x20, 0x20 }
				: winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF };
			m_rootVisual.Brush(m_compositor.CreateColorBrush(background));
		}
	}

	void CompositionHost::SetBackdrop(bool acrylic, bool systemAcrylic)
	{
		if (!m_rootVisual)
		{
			return;
		}
		m_acrylic = acrylic;
		m_systemAcrylic = systemAcrylic;

		if (!acrylic)
		{
			// 恢复默认的不透明白底
			m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0xFF, 0xFF, 0xFF, 0xFF }));
			m_backdropTint.IsVisible(false);
			return;
		}

		if (systemAcrylic)
		{
			// DWM 系统背景已经在窗口后面做模糊和色调，这层保持透明避免叠两层
			m_rootVisual.Brush(m_compositor.CreateColorBrush(winrt::Windows::UI::Color{ 0x00, 0x00, 0x00, 0x00 }));
			m_backdropTint.IsVisible(false);
			return;
		}

		// Win10 回退：HostBackdropBrush 采样窗口背后的内容做模糊，再盖一层浅色色调
		m_rootVisual.Brush(m_compositor.CreateHostBackdropBrush());
		m_backdropTint.IsVisible(true);
	}

	//====================================================================
	// 子树的脏请求（控件 → RootHost / OverlayHost 代理 → 本宿主）
	//====================================================================

	void CompositionHost::RequestLayoutRoot()
	{
		// 主树与浮层是两棵独立的 Yoga 树，但主树脏时浮层必须跟着解：
		// popup / tooltip 的位置每帧按锚点坐标重算，锚点随主树移动。
		m_layoutDirty = true;
		ScheduleFrame();
	}

	void CompositionHost::RequestOverlayLayout()
	{
		// 浮层上的控件（popup / tooltip 内容）重排时不必连带主树
		m_overlayLayoutDirty = true;
		ScheduleFrame();
	}

	void CompositionHost::RequestRenderRoot()
	{
		m_rootRenderDirty = true;
		ScheduleFrame();
	}

	void CompositionHost::RequestRenderOverlay()
	{
		m_overlayRenderDirty = true;
		ScheduleFrame();
	}

	Point CompositionHost::ClientToScreen(Point point) const noexcept
	{
		// 控件根坐标是 DIP，Win32 ClientToScreen 的输入/输出均为物理像素
		const float scale = GetDpiScale();
		POINT pt{ static_cast<LONG>(std::lround(point.X * scale)),
			static_cast<LONG>(std::lround(point.Y * scale)) };
		if (m_hwnd)
		{
			::ClientToScreen(m_hwnd, &pt);
		}
		return Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) };
	}

	//====================================================================
	// UiHost：键盘目标登记
	//====================================================================

	void CompositionHost::OnControlDetached(Control& control)
	{
		// 宿主的这些目标都是裸指针：目标可能就在被摘下的子树里
		// （虚拟列表回收滚出视口的行时，悬停 / 按下 / 键盘目标会被一起摘掉并销毁）
		const auto inside = [&control](Control* target)
		{
			for (Control* c = target; c != nullptr; c = c->Parent())
			{
				if (c == &control)
				{
					return true;
				}
			}
			return false;
		};

		if (inside(m_hoverTarget))
		{
			m_hoverTarget = nullptr;
		}

		if (inside(m_pointerTarget))
		{
			m_pointerTarget = nullptr;
			// 按下目标没了：一并释放指针捕获，避免后续抬起被派发给无关控件
			if (m_hwnd && ::GetCapture() == m_hwnd)
			{
				::ReleaseCapture();
			}
		}

		if (inside(m_keyboardTarget))
		{
			m_keyboardTarget = nullptr;
		}

		if (inside(m_debugHighlightTarget))
		{
			m_debugHighlightTarget = nullptr;
		}

		// tooltip 目标被摘下：立即收起，否则后续计时器会拿到悬空指针
		if (inside(m_toolTipTarget))
		{
			HideToolTip();
		}

		// 右键菜单注册项同样存的是裸指针：被摘子树里的条目一并清掉
		ContextMenu::Forget(control);

		// popup 的锚点被摘下：定位依赖锚点，必须立即关闭（先收集再关，避免遍历中改容器）
		if (!m_popups.empty())
		{
			std::vector<Popup *> toClose;
			for (const auto &popup : m_popups)
			{
				const auto anchor = popup->m_anchor.lock();
				if (anchor && inside(anchor.get()))
				{
					toClose.push_back(popup.get());
				}
			}
			for (Popup *popup : toClose)
			{
				ClosePopup(*popup);
			}
		}
	}

	void CompositionHost::SetKeyboardTarget(Control* ctl)
	{
		if (m_keyboardTarget == ctl) return;

		// 先把指针摘下来，再通知旧目标失焦：
		// 旧控件在失焦处理里会反过来调 SetKeyboardTarget(nullptr)（TextBox::Blur 就是这样），
		// 若此时 m_keyboardTarget 仍指向它，就会递归回到这里。
		Control* old = m_keyboardTarget;
		m_keyboardTarget = nullptr;
		if (old)
		{
			// 焦点视觉、光标、选区都由控件自己在 OnHostBlur 里清理。
			old->OnHostBlur();
		}

		m_keyboardTarget = ctl;
	}

	void CompositionHost::ScheduleFrame()
	{
		// 帧内的请求留到当前帧结束后统一排队。
		if (!m_hwnd || m_inFrame || m_frameScheduled)
		{
			return;
		}
		m_frameScheduled = true;
		// 标记整个客户区无效并请求重绘；FALSE = 不擦背景（避免 GDI 擦除与 Composition 合成竞争闪烁）
		::InvalidateRect(m_hwnd, nullptr, FALSE);
	}

	void CompositionHost::RunFrame()
	{
		// 主题热重载：内部已按 300ms 节流，检测到文件变化会重新加载并广播 ThemeChanged
		ThemeResources::Instance().Poll();

		if (!m_panel || !m_rootVisual)
		{
			return;
		}

		// 布局回调里控件可能再次 RequestLayout，那次请求排到下一帧，避免本帧递归
		if (m_inFrame)
		{
			return;
		}
		m_inFrame = true;

		const bool layoutRequested = std::exchange(m_layoutDirty, false);
		const bool overlayLayoutRequested = std::exchange(m_overlayLayoutDirty, false);
		const bool dpiChanged = std::exchange(m_dpiChanged, false);
		if (layoutRequested)
		{
			// Win32 客户区尺寸是物理像素，进入布局前统一转换为 DIP
			const auto clientSizeDip = PhysicalToLogicalMap(m_clientSize);

			// 根节点锁定为窗口客户区，Yoga 一次求解整棵树
			YGNodeStyleSetWidth(m_panel->m_yogaNode, clientSizeDip.Width);
			YGNodeStyleSetHeight(m_panel->m_yogaNode, clientSizeDip.Height);

			YGNodeCalculateLayout(m_panel->m_yogaNode, clientSizeDip.Width, clientSizeDip.Height, YGDirectionLTR);
			m_panel->ApplyLayout(dpiChanged);
		}

		// 浮层与主树各自求解：主树脏时浮层必须跟着解（锚点坐标变了），
		// 只有浮层脏（popup / tooltip 内容变化）时不碰主树。
		if (m_overlayPanel && (layoutRequested || overlayLayoutRequested))
		{
			// 浮层单独求解：与主树同尺寸、同 DPI，但布局 / 命中完全隔离。
			// 先只求解、不写回视觉：popup 的尺寸只有求解后才知道，用这次结果
			// 算好位置，位置有变化再求解一次，最后统一写回一次视觉。
			SolveOverlay();
			bool overlayRelayout = false;
			if (!m_popups.empty())
			{
				// 否则打开后的第一帧会短暂出现在 (0,0) 再跳到锚点旁边。
				overlayRelayout = UpdatePopupPlacements();
				if (overlayRelayout)
				{
					SolveOverlay();
				}
			}
			if (overlayRelayout)
			{
				// 写位置（Inset）会触发浮层重排请求：本帧已按新位置求解过，作废。
				m_overlayLayoutDirty = false;
			}
			m_overlayPanel->ApplyLayout(dpiChanged);
		}

		// Render pass：主树与浮层是两棵独立的树，各自只看自己的脏标记，
		// 每个控件自己的 IsRenderDirty 决定是否重画 D2D surface
		const bool rootRenderRequested = std::exchange(m_rootRenderDirty, false);
		const bool overlayRenderRequested = std::exchange(m_overlayRenderDirty, false);
		const bool rootRender = rootRenderRequested ||
			m_panel->IsRenderDirty() || m_panel->IsRenderSubtreeDirty();
		const bool overlayRender = m_overlayPanel &&
			(overlayRenderRequested || m_overlayPanel->IsRenderDirty() ||
				m_overlayPanel->IsRenderSubtreeDirty());
		if (rootRender)
		{
			m_panel->Render();
		}
		if (overlayRender)
		{
			m_overlayPanel->Render();
		}

		m_inFrame = false;
		if (m_layoutDirty || m_overlayLayoutDirty || m_rootRenderDirty || m_overlayRenderDirty)
		{
			ScheduleFrame();
		}
	}

	//====================================================================
	// Popup：浮层弹窗栈
	//====================================================================

	void CompositionHost::SolveOverlay()
	{
		if (!m_overlayPanel)
		{
			return;
		}
		const auto clientSizeDip = PhysicalToLogicalMap(m_clientSize);
		YGNodeStyleSetWidth(m_overlayPanel->m_yogaNode, clientSizeDip.Width);
		YGNodeStyleSetHeight(m_overlayPanel->m_yogaNode, clientSizeDip.Height);
		YGNodeCalculateLayout(m_overlayPanel->m_yogaNode,
			clientSizeDip.Width, clientSizeDip.Height, YGDirectionLTR);
	}

	void CompositionHost::RefreshPopupZOrder()
	{
		// 栈底在下、栈顶在上；基准值低于 ToolTipView 的 1000，tooltip 永远盖在 popup 之上
		constexpr int base = 100;
		for (std::size_t i = 0; i < m_popups.size(); ++i)
		{
			if (Control *root = m_popups[i]->m_root.get())
			{
				root->ZIndex(base + static_cast<int>(i));
			}
		}
	}

	bool CompositionHost::OpenPopup(Popup &popup, Control * /*anchor*/)
	{
		if (m_hostDestroying || !m_overlayPanel)
		{
			return false;
		}
		if (popup.m_open)
		{
			RequestOverlayLayout();
			return true;
		}
		if (!popup.EnsureRoot() || !popup.m_root || popup.m_root->Parent() != nullptr)
		{
			// 内容为空 / 已挂在别处：宁可不开，也不要和一个已有父容器的控件抢视觉
			return false;
		}

		std::shared_ptr<Popup> keeper;
		try
		{
			keeper = popup.shared_from_this();
		}
		catch (const std::bad_weak_ptr &)
		{
			// popup 不是由 shared_ptr 管理：宿主无法保证生命周期，拒绝打开
			return false;
		}

		popup.m_host = this;
		popup.m_open = true;
		popup.m_positionApplied = false;
		popup.m_appliedOverlay = false;

		m_overlayPanel->AddChild(popup.m_root);
		m_popups.push_back(std::move(keeper));
		RefreshPopupZOrder();
		RequestOverlayLayout();
		return true;
	}

	void CompositionHost::ClosePopup(Popup &popup)
	{
		const auto it = std::find_if(m_popups.begin(), m_popups.end(),
			[&popup](const std::shared_ptr<Popup> &item) { return item.get() == &popup; });
		if (it == m_popups.end())
		{
			return;
		}

		// 先摘栈再摘视觉：摘视觉会触发 Detach → OnControlDetached，重入时栈里不该还有它
		const std::shared_ptr<Popup> keep = std::move(*it);
		m_popups.erase(it);

		keep->m_open = false;
		keep->m_host = nullptr;
		keep->m_positionApplied = false;
		keep->m_appliedOverlay = false;
		if (m_overlayPanel && keep->m_root && keep->m_root->Parent() == m_overlayPanel.get())
		{
			m_overlayPanel->RemoveChild(keep->m_root.get());
		}
		RefreshPopupZOrder();
		RequestOverlayLayout();
		RequestRenderOverlay();

		// 收尾通知放在最后：回调里可以安全地重新打开 / 操作控件
		keep->RaiseClosed();
	}

	void CompositionHost::CloseAllPopups()
	{
		// 拷贝一份：Closed 回调里可能又打开新的 popup
		const std::vector<std::shared_ptr<Popup>> snapshot = m_popups;
		for (const auto &popup : snapshot)
		{
			if (popup->m_open)
			{
				ClosePopup(*popup);
			}
		}
	}

	bool CompositionHost::UpdatePopupPlacements()
	{
		if (m_popups.empty())
		{
			return false;
		}

		const std::vector<std::shared_ptr<Popup>> snapshot = m_popups;
		const Size client = PhysicalToLogicalMap(m_clientSize);
		bool changed = false;
		for (const auto &popup : snapshot)
		{
			if (!popup->m_open)
			{
				continue;
			}
			// 锚点已被销毁：直接关闭，避免按悬空锚点算位置
			if (!popup->AnchorAlive())
			{
				ClosePopup(*popup);
				// 浮层树少了节点，同样需要再求解一次
				changed = true;
				continue;
			}
			if (popup->UpdatePlacement(client))
			{
				changed = true;
			}
		}
		return changed;
	}

	Control *CompositionHost::HitTestPopup(Point pointInRoot)
	{
		// 栈顶优先：后打开的 popup 盖住先打开的
		for (auto it = m_popups.rbegin(); it != m_popups.rend(); ++it)
		{
			Control *root = (*it)->m_root.get();
			if (root && root->Parent() == m_overlayPanel.get())
			{
				if (Control *hit = root->HitTest(pointInRoot))
				{
					return hit;
				}
			}
		}
		return nullptr;
	}

	void CompositionHost::DispatchPointerDown(Control *target, PointerArgs &args)
	{
		// 只有实际派发的按下才转移焦点，弹窗关闭时吞掉的点击不影响编辑。
		if (m_keyboardTarget && !IsInSubtree(target, m_keyboardTarget))
		{
			SetKeyboardTarget(nullptr);
		}
		m_pointerTarget = target;
		if (!target)
		{
			return;
		}

		// 捕获鼠标：拖出窗口后仍能收到 move / up，避免拖动状态卡死
		if (m_hwnd)
		{
			::SetCapture(m_hwnd);
		}

		// 沿父链冒泡（与滚轮一致）：命中的子控件不处理时交给祖先，
		// 列表（VirtualListView）等容器才能感知落在项内容 / 项内控件上的按下
		for (Control *t = target; t; t = t->Parent())
		{
			t->RaisePointerPressed(args);
			if (args.Handled)
			{
				break;
			}
		}
	}

	int CompositionHost::PhysicalToLogicalMap(int value) const noexcept
	{
		// 物理像素 → DIP：布局统一 DIP，消息里的物理坐标要换算后再参与命中/布局
		return static_cast<int>(std::lround(value * 96.0 / static_cast<double>(m_dpi)));
	}

	float CompositionHost::PhysicalToLogicalMap(float value) const noexcept
	{
		return value * (96.0f / static_cast<float>(m_dpi));
	}

	Point CompositionHost::PhysicalToLogicalMap(Point value) const noexcept
	{
		return Point{ PhysicalToLogicalMap(value.X), PhysicalToLogicalMap(value.Y) };
	}

	Size CompositionHost::PhysicalToLogicalMap(Size value) const noexcept
	{
		return Size{ PhysicalToLogicalMap(value.Width), PhysicalToLogicalMap(value.Height) };
	}

	//====================================================================
	// 消息侧公共处理
	//====================================================================

	void CompositionHost::HandleSize(int w, int h)
	{
		const Size size{ static_cast<float>(w), static_cast<float>(h) };
		if (m_clientSize.Width != size.Width || m_clientSize.Height != size.Height)
		{
			m_clientSize = size;
			// 尺寸变化后 tooltip 的贴边位置已经失效，先收起
			HideToolTip();
			RequestLayoutRoot();
		}
	}

	LRESULT CompositionHost::HandleEraseBkgnd()
	{
		// Composition 窗口背景由 DWM 合成，不需要 GDI 擦除。
		// 返回非零告诉系统"背景已擦好"，避免默认用 COLOR_WINDOW 擦掉可见内容导致闪烁
		return 1;
	}

	void CompositionHost::HandlePaint()
	{
		// Composition 渲染不走 GDI，但必须消费 WM_PAINT：
		// BeginPaint 会把无效区域校验掉，否则系统下次消息循环还会再发 WM_PAINT。
		PAINTSTRUCT ps{};
		::BeginPaint(m_hwnd, &ps);

		m_frameScheduled = false;
		RunFrame();

		::EndPaint(m_hwnd, &ps);
	}

	void CompositionHost::HandleDestroy()
	{
		// 窗口即将销毁：拒绝新 popup，并把已打开的都关掉（Closed 回调此刻仍能访问控件树）
		m_hostDestroying = true;
		CloseAllPopups();

		// 注销主题订阅：之后的主题切换不再回调到正在销毁的控件树
		ThemeResources::Instance().ThemeChanged(m_themeChangedToken);
		m_themeChangedToken = {};

		// 先断开 tooltip 状态，避免随后 Detach 控件树时再触发失效
		CancelToolTipTimers();
		m_toolTipTarget = nullptr;
		m_toolTipHoverTarget = nullptr;
		m_toolTipVisible = false;
		// 右键菜单已随 CloseAllPopups 关闭，这里只释放宿主持有的那份引用
		m_contextMenu.reset();

		if (m_panel)
		{
			m_panel->Detach();
		}
		if (m_overlayPanel)
		{
			m_overlayPanel->Detach();
		}
		m_toolTipView.reset();
		m_overlayPanel.reset();

		m_pointerTarget = nullptr;
		m_hoverTarget = nullptr;
		m_keyboardTarget = nullptr;
		m_debugHighlightTarget = nullptr;
	}

	//====================================================================
	// 键盘 / IME / 窗口焦点
	//====================================================================

	bool CompositionHost::HandleKeyDown(UINT vk)
	{
		if (vk == VK_MENU)
		{
			UpdateDebugHighlight(m_hoverTarget);
		}

		// Esc 先关栈顶 popup：返回 true 让调用方吞掉消息，
		// 对话框路径下也就不会触发 DefDlgProc 的"Esc = IDCANCEL"。
		if (vk == VK_ESCAPE && !m_popups.empty())
		{
			const std::shared_ptr<Popup> top = m_popups.back();
			if (DismissOn(*top, PopupDismissMode::Escape))
			{
				ClosePopup(*top);
				return true;
			}
		}

		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnKeyDown(vk);
		}
		return false;
	}

	void CompositionHost::HandleKeyUp(UINT vk)
	{
		if (vk == VK_MENU)
		{
			UpdateDebugHighlight(m_hoverTarget);
		}
	}

	void CompositionHost::UpdateDebugHighlight(Control* candidate)
	{
		Control* target = nullptr;
		if (App::Get().DebugHighlightEnabled() && candidate &&
			(::GetAsyncKeyState(VK_MENU) & 0x8000) != 0)
		{
			target = candidate;
		}
		if (target == m_debugHighlightTarget)
		{
			return;
		}
		m_debugHighlightTarget = target;

		// 高亮的点亮 / 熄灭统一由 App 负责（悬浮优先，其次树选中项），
		// App 同时刷新调试检视窗口的属性文本（target 为空时保留上次显示）。
		App::Get().UpdateDebugHighlightTarget(target);
	}

	void CompositionHost::HandleCharInput(UINT code)
	{
		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnChar(code);
		}
	}

	void CompositionHost::HandleImeStart()
	{
		if (m_keyboardTarget)
		{
			m_keyboardTarget->OnImeStart();
		}
	}

	void CompositionHost::HandleHostBlur()
	{
		// 窗口失焦：tooltip 不能再停留在屏幕上
		HideToolTip();

		// popup 按 DismissMode 决定是否失焦即关（菜单默认关，None 的常驻面板可保留）
		const std::vector<std::shared_ptr<Popup>> snapshot = m_popups;
		for (const auto &popup : snapshot)
		{
			if (popup->m_open && DismissOn(*popup, PopupDismissMode::HostBlur))
			{
				ClosePopup(*popup);
			}
		}

		// 窗口失焦时键盘目标一并失焦 —— 让它清光标 / 关闪烁。
		// 先解绑再通知，避免控件失焦处理里回调 SetKeyboardTarget(nullptr) 时重入。
		if (Control* target = m_keyboardTarget)
		{
			m_keyboardTarget = nullptr;
			target->OnHostBlur();
		}
	}

	//====================================================================
	// 指针输入分发
	//====================================================================

	void CompositionHost::HandleMouseMove(WPARAM wParam, LPARAM lParam)
	{
		if (!m_panel) return;

		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = (wParam & MK_LBUTTON) != 0;
		args.IsRightButtonPressed = (wParam & MK_RBUTTON) != 0;

		// 命中测试得到当前指针下的控件（未按下时的分发目标）：popup 栈在浮层里，优先命中
		Control* hit = HitTestPopup(args.PositionInRoot);
		if (!hit)
		{
			hit = m_panel->HitTest(args.PositionInRoot);
		}
		UpdateDebugHighlight(hit);

		// 悬停目标变化：先让旧目标收到 leave（清 PointerOver 与各控件自己的悬停态），
		// 再让新目标收到 enter。若旧目标正是按下捕获目标，则跳过 leave——
		// 它仍在接收真实 move，自己会按坐标退出 hover。
		if (hit != m_hoverTarget)
		{
			if (m_hoverTarget && m_hoverTarget != m_pointerTarget)
			{
				m_hoverTarget->RaisePointerExited();
			}
			if (hit)
			{
				hit->RaisePointerEntered();
			}
			m_hoverTarget = hit;
		}

		// tooltip：目标变化时重排延迟计时；拖动 / 按键期间保持隐藏。
		// 放在指针派发之前，避免控件回调改动树后拿到失效的命中指针。
		UpdateToolTipHover(hit, args.PositionInRoot);

		// 派发到指针下的控件；按着键拖动期间固定发给按下目标（相当于指针捕获）
		Control* target = m_pointerTarget ? m_pointerTarget : hit;
		if (target)
		{
			target->RaisePointerMoved(args);
		}
	}

	void CompositionHost::HandleMouseLeave()
	{
		if (!m_panel)
		{
			return;
		}

		// 拖动（指针捕获）期间不动按下目标，只复位未被按住的悬停目标
		if (m_hoverTarget && m_hoverTarget != m_pointerTarget)
		{
			m_hoverTarget->RaisePointerExited();
		}
		m_hoverTarget = nullptr;
		UpdateDebugHighlight(nullptr);
		HideToolTip();
	}

	bool CompositionHost::HandleSetCursor()
	{
		if (!m_panel)
		{
			return false;
		}

		// 拖动期间以按下目标为准：拖出分隔条热区后光标仍保持双向箭头，
		// 否则拖到面板上光标会在箭头与双向箭头之间来回跳
		Control* target = m_pointerTarget;
		Point root{};
		if (!target)
		{
			// 不用 m_hoverTarget：WM_SETCURSOR 先于 WM_MOUSEMOVE 到达，
			// hover 缓存还是上一个位置的控件，按当前光标位置即时命中才准确
			POINT pt{};
			::GetCursorPos(&pt);
			::ScreenToClient(m_hwnd, &pt);
			root = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
			// popup 在浮层里，优先于主树
			target = HitTestPopup(root);
			if (!target)
			{
				target = m_panel->HitTest(root);
			}
		}
		for (Control* c = target; c; c = c->Parent())
		{
			if (const HCURSOR cursor = c->CursorOverride(root))
			{
				::SetCursor(cursor);
				return true;
			}
		}
		return false;
	}

	void CompositionHost::HandleMouseDown(UINT uMsg, LPARAM lParam)
	{
		if (!m_panel) return;

		// 上一次"点击外部关闭"没有收到抬起（松开在窗口外）：清掉残留的吞点击标记
		m_swallowClickUp = false;

		// 按下即收起 tooltip（原生 tooltip 同样在点击时消失）
		HideToolTip();

		// 左键 / 右键共用本处理函数，按消息号区分（暂不区分中键）
		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONDOWN);

		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = !right;
		args.IsRightButtonPressed = right;

		// popup 优先：命中内容树时按普通控件分发
		if (Control* popupHit = HitTestPopup(args.PositionInRoot))
		{
			DispatchPointerDown(popupHit, args);
			return;
		}

		Control* mainHit = m_panel->HitTest(args.PositionInRoot);

		if (!m_popups.empty())
		{
			// 点在某个 popup 的锚点上：等价于 toggle —— 关闭并吞掉这次点击，
			// 这样锚点自己的 OnClick 不会再把它打开一次。
			Popup* anchorPopup = nullptr;
			for (auto it = m_popups.rbegin(); it != m_popups.rend(); ++it)
			{
				const auto anchor = (*it)->m_anchor.lock();
				if (anchor && mainHit && IsInSubtree(mainHit, anchor.get()))
				{
					anchorPopup = it->get();
					break;
				}
			}

			if (anchorPopup)
			{
				if (DismissOn(*anchorPopup, PopupDismissMode::OutsideClick))
				{
					ClosePopup(*anchorPopup);
					m_swallowClickUp = true;
					return;
				}
			}
			else
			{
				// 点在 popup 之外：所有允许外部点击关闭的 popup 一起关，
				// 这次按下 + 抬起都不再传给下面的控件（不做穿透）。
				bool closed = false;
				const std::vector<std::shared_ptr<Popup>> snapshot = m_popups;
				for (const auto &popup : snapshot)
				{
					if (popup->m_open && DismissOn(*popup, PopupDismissMode::OutsideClick))
					{
						ClosePopup(*popup);
						closed = true;
					}
				}
				if (closed)
				{
					m_swallowClickUp = true;
					return;
				}
			}
			// DismissMode 不允许关闭（例如常驻面板）：按普通点击继续往下走
		}

		// 右键：命中控件（或祖先）注册了右键菜单时，就地打开浮层菜单并吞掉这次按下
		// —— 控件不该同时收到右键按下（不设按下目标、不抓捕获、不派发）
		if (right && mainHit)
		{
			if (const std::vector<ContextMenuItem> *items = ContextMenu::Find(*mainHit))
			{
				// 关掉上一次打开的右键菜单
				if (m_contextMenu)
				{
					const std::shared_ptr<Popup> previous = std::move(m_contextMenu);
					m_contextMenu.reset();
					previous->Close();
				}

				auto popup = std::make_shared<Popup>();
				// 弱引用：菜单内容持有 onClose，直接捕获 popup 会形成 shared_ptr 环
				std::weak_ptr<Popup> weakPopup = popup;
				auto menu = std::make_shared<ContextMenuView>(*items, [weakPopup]
				{
					if (const auto owner = weakPopup.lock())
					{
						owner->Close();
					}
				});
				// 菜单宽度由视图按最长一项算好；Bottom 是水平居中对齐锚点矩形，
				// 锚点又是零宽矩形，所以右移半个菜单宽，让菜单左上角正好落在光标处
				const DimensionValue menuWidth = menu->Width();
				const float anchorShift =
					(menuWidth.IsAuto() || menuWidth.IsPercent()) ? 0.0f : menuWidth.Value() * 0.5f;
				popup->Content(menu);
				popup->Placement(PopupPlacement::Bottom);
				popup->Offset(anchorShift, 0.0f);
				popup->DismissMode(PopupDismissMode::Default);
				// 以点击点为锚（零尺寸矩形）：Bottom + 零偏移 → 菜单贴着点击点下方展开
				if (popup->OpenAt(*mainHit,
					Rect{ args.PositionInRoot.X, args.PositionInRoot.Y, 0.0f, 0.0f }))
				{
					m_contextMenu = popup;
				}
				return;
			}
		}

		DispatchPointerDown(mainHit, args);
	}

	void CompositionHost::HandleCaptureChanged()
	{
		// 捕获被抢走（Alt+Tab 等）时 tooltip 一并收起
		HideToolTip();

		if (!m_pointerTarget)
		{
			return;
		}

		// 捕获被系统收回：用界外坐标补一次抬起，取消子控件的按下 / 拖动状态
		PointerArgs args{};
		args.IsCanceled = true;
		args.PositionInRoot = Point{ -1.0e6f, -1.0e6f };
		m_pointerTarget->RaisePointerReleased(args);
		m_pointerTarget = nullptr;
	}

	void CompositionHost::HandleMouseUp(UINT uMsg, LPARAM lParam)
	{
		if (!m_panel) return;

		// 该次点击是"关闭 popup"的那一下：抬起也要吞掉，不能穿透给下面的控件
		if (m_swallowClickUp)
		{
			m_swallowClickUp = false;
			if (m_hwnd && ::GetCapture() == m_hwnd)
			{
				::ReleaseCapture();
			}
			return;
		}

		const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		const bool right = (uMsg == WM_RBUTTONUP);

		PointerArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.IsLeftButtonPressed = false;
		args.IsRightButtonPressed = false;

		// 有按下目标就发给它（拖出控件后也能收到抬起），否则按当前位置命中
		Control* target = m_pointerTarget ? m_pointerTarget
			: m_panel->HitTest(args.PositionInRoot);
		m_pointerTarget = nullptr;
		if (m_hwnd && ::GetCapture() == m_hwnd)
		{
			// 先清空按下目标再释放捕获，避免 WM_CAPTURECHANGED 重复发抬起
			::ReleaseCapture();
		}
		if (target)
		{
			target->RaisePointerReleased(args);
		}
	}

	void CompositionHost::HandleMouseWheel(WPARAM wParam, LPARAM lParam)
	{
		if (!m_panel) return;

		// 滚动会让 tooltip 与目标位置脱节，直接收起
		HideToolTip();

		// 滚轮消息的坐标是屏幕坐标
		POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
		::ScreenToClient(m_hwnd, &pt);

		PointerWheelArgs args{};
		args.PositionInRoot = PhysicalToLogicalMap(Point{ static_cast<float>(pt.x), static_cast<float>(pt.y) });
		args.Delta = GET_WHEEL_DELTA_WPARAM(wParam);

		// popup 优先（内容里可能有自己的 ScrollView），其次主树
		Control* hit = HitTestPopup(args.PositionInRoot);
		if (!hit)
		{
			hit = m_panel->HitTest(args.PositionInRoot);
		}

		// 沿父链冒泡：命中的子控件不处理时交给祖先，ScrollView 等容器才能收到滚轮
		for (Control* target = hit; target; target = target->Parent())
		{
			target->RaisePointerWheel(args);
			if (args.Handled)
			{
				break;
			}
		}
	}

	void CompositionHost::HandleDpiChanged(UINT dpi)
	{
		if (m_dpi != dpi)
		{
			// 旧的 DIP 定位已失效，收起后由下一次悬停重新展示
			HideToolTip();
			m_dpi = dpi;
			m_dpiChanged = true;
			RequestLayoutRoot();
		}
	}

	float CompositionHost::GetDpiScale() const noexcept
	{
		return m_dpi / 96.0f;
	}

	UINT CompositionHost::LogicalToPhysicalMap(UINT value) const noexcept
	{
		return MulDiv(value, m_dpi, 96);
	}

	//====================================================================
	// ToolTip：悬停计时 / 浮层定位
	//====================================================================

	void CompositionHost::CancelToolTipTimers()
	{
		m_toolTipShowTimer.Stop();
		m_toolTipHideTimer.Stop();
	}

	void CompositionHost::HideToolTip()
	{
		CancelToolTipTimers();
		m_toolTipTarget = nullptr;
		m_toolTipHoverTarget = nullptr;

		if (!m_toolTipVisible)
		{
			return;
		}
		m_toolTipVisible = false;
		if (m_toolTipView)
		{
			m_toolTipView->Visibility(gui::Visibility::Collapsed);
		}
	}

	void CompositionHost::UpdateToolTipHover(Control *target, Point pointerRoot)
	{
		// 拖动 / 鼠标按键期间不显示 tooltip，与原生行为一致
		const bool buttonDown =
			(::GetKeyState(VK_LBUTTON) & 0x8000) != 0 ||
			(::GetKeyState(VK_RBUTTON) & 0x8000) != 0;
		if (m_pointerTarget || buttonDown)
		{
			HideToolTip();
			return;
		}

		m_toolTipPointer = pointerRoot;

		// 鼠标大多数移动都没有跨控件，先短路，避免每次都沿父链查侧表
		if (target == m_toolTipHoverTarget)
		{
			return;
		}

		// 沿父链找第一个声明了 tooltip 的控件：
		// 这样悬停控件内部的子元素时，tooltip 仍归属于外层控件，不会来回闪。
		Control *owner = nullptr;
		for (Control *c = target; c != nullptr; c = c->Parent())
		{
			if (ToolTip::Get(*c))
			{
				owner = c;
				break;
			}
		}

		if (owner == m_toolTipTarget)
		{
			m_toolTipHoverTarget = target;
			return;
		}

		// 归属变化：取消旧计时器并收起旧的浮层
		HideToolTip();
		m_toolTipHoverTarget = target;
		m_toolTipTarget = owner;

		if (!owner)
		{
			return;
		}

		const auto options = ToolTip::Get(*owner);
		if (!options || options->text.empty())
		{
			m_toolTipTarget = nullptr;
			return;
		}

		if (options->showDelayMs <= 0)
		{
			ShowToolTip();
			return;
		}

		m_toolTipShowTimer.Start(
			static_cast<uint32_t>(options->showDelayMs),
			[this]()
			{
				ShowToolTip();
			},
			false);
	}

	void CompositionHost::ShowToolTip()
	{
		m_toolTipShowTimer.Stop();
		if (!m_overlayPanel || !m_toolTipTarget)
		{
			return;
		}

		const auto options = ToolTip::Get(*m_toolTipTarget);
		if (!options || options->text.empty())
		{
			HideToolTip();
			return;
		}

		if (!m_toolTipView)
		{
			m_toolTipView = std::make_shared<ToolTipView>();
			m_overlayPanel->AddChild(m_toolTipView);
		}

		const Size client = PhysicalToLogicalMap(m_clientSize);
		constexpr float margin = 4.0f;
		const float maxWidth = std::min(options->maxWidth,
			std::max(1.0f, client.Width - margin * 2.0f));

		// 先按最大宽度生成文本布局并算出实际尺寸，再决定位置
		const Size size = m_toolTipView->Prepare(options->text, maxWidth);

		float x = m_toolTipPointer.X + options->offsetX;
		float y = m_toolTipPointer.Y + options->offsetY;

		// 右侧 / 下方越界时翻转，避免浮层跑到窗口外
		if (x + size.Width > client.Width - margin)
		{
			x = client.Width - margin - size.Width;
		}
		if (y + size.Height > client.Height - margin)
		{
			y = m_toolTipPointer.Y - options->offsetY - size.Height;
		}
		x = std::max(margin, x);
		y = std::max(margin, y);

		m_toolTipView->Inset(DimensionThickness{
			DimensionValue::Point(x), DimensionValue::Point(y),
			DimensionValue::Auto(), DimensionValue::Auto() });
		m_toolTipView->Visibility(gui::Visibility::Visible);
		m_toolTipVisible = true;

		if (options->durationMs > 0)
		{
			m_toolTipHideTimer.Start(
				static_cast<uint32_t>(options->durationMs),
				[this]()
				{
					HideToolTip();
				},
				false);
		}
	}

} // namespace gui
