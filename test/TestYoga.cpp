//====================================================================
//  TestYoga：最小复现 —— node 400x400 → node1 600x600 → node2 900x900（逐层子比父大）
//
//  用来观察 Yoga 布局下：当后代节点比祖先更大时，各层计算后的尺寸是否会被撑开，
//  以及 overflow 对裁剪的影响。提供 Visible / Hidden / Scroll 三个按钮实时切换
//  node 的 overflow（ClipToBounds 由 Overflow 联动）；点击"打印尺寸"可在调试输出
//  / 窗口内看到三者的计算后尺寸。
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <gui/Util/Util.h>

#include <cwchar>
#include <string>
#include <iostream>

#if 0
namespace
{
	using namespace gui::ui;

	void PrintSizes(gui::Control* node, gui::Control* node1, gui::Control* node2, gui::TextBlock* status)
	{
		std::wstring s;
		auto add = [&](const std::wstring& line)
		{
			s += line;
			s += L'\n';
		};

		auto dump = [&](const wchar_t* name, gui::Control* c)
		{
			if (!c)
			{
				add(std::wstring(name) + L": (null)");
				return;
			}
			const gui::Point o = c->PointToRoot(gui::Point{ 0.0f, 0.0f });
			wchar_t buf[160];
			swprintf_s(buf, L"%-22s origin=(%6.1f, %6.1f)  actual=(%.1f x %.1f)",
				name, o.X, o.Y, c->ActualWidth(), c->ActualHeight());
			add(buf);
		};

		add(L"======== 计算后尺寸 ========");
		dump(L"node  (ScrollView 400x400)", node);
		dump(L"node1 (Auto x Auto, 子)", node1);
		dump(L"node2 (设 900x900, 孙)", node2);
		{
			auto* sv = dynamic_cast<gui::ScrollView*>(node);
			if (sv)
			{
				wchar_t buf[160];
				swprintf_s(buf, L"%-22s extent=(%.1f x %.1f)  viewport=(%.1f x %.1f)  scrollable=(%.1f x %.1f)",
					L"ScrollView 指标",
					sv->ExtentWidth(), sv->ExtentHeight(),
					sv->ViewportWidth(), sv->ViewportHeight(),
					sv->ScrollableWidth(), sv->ScrollableHeight());
				add(buf);
			}
		}
		add(L"============================");

		// 调试器输出（VS 输出窗口 / DebugView 可见）
		OutputDebugStringW(s.c_str());
		// 同时显示在窗口内
		if (status)
		{
			status->Text(s.c_str());
		}
	}

	// 探针：直接对 node1 调 YGNodeCalculateLayout，看它脱离父约束后的自然尺寸。
	void ProbeDirectCalculate(gui::Control* node, gui::Control* node1, gui::Control* node2, gui::TextBlock* status)
	{
		std::wstring s;
		auto add = [&](const std::wstring& line) { s += line; s += L'\n'; };

		auto yogaSize = [&](const wchar_t* name, YGNodeRef n)
		{
			wchar_t buf[180];
			swprintf_s(buf, L"%-24s layout=(%6.1f x %6.1f)  pos=(%6.1f, %6.1f)",
				name,
				n ? (double)YGNodeLayoutGetWidth(n) : -1.0,
				n ? (double)YGNodeLayoutGetHeight(n) : -1.0,
				n ? (double)YGNodeLayoutGetLeft(n) : -1.0,
				n ? (double)YGNodeLayoutGetTop(n) : -1.0);
			add(buf);
		};

		YGNodeRef nNode = node ? node->YogaNode() : nullptr;
		YGNodeRef n1 = node1 ? node1->YogaNode() : nullptr;
		YGNodeRef n2 = node2 ? node2->YogaNode() : nullptr;

		add(L"======== 探针：直接 YGNodeCalculateLayout ========");
		if (auto* sv = dynamic_cast<gui::ScrollView*>(node))
		{
			wchar_t buf[180];
			swprintf_s(buf, L"%-26s extent=(%.1f x %.1f)  viewport=(%.1f x %.1f)  scrollable=(%.1f x %.1f)",
				L"ScrollView 指标",
				sv->ExtentWidth(), sv->ExtentHeight(),
				sv->ViewportWidth(), sv->ViewportHeight(),
				sv->ScrollableWidth(), sv->ScrollableHeight());
			add(buf);
		}
		add(L"--- 树内（受父 node 约束的当前布局）---");
		yogaSize(L"node  (树内)", nNode);
		yogaSize(L"node1 (树内)", n1);
		yogaSize(L"node2 (树内)", n2);

		// 直接把 node1 当根，availableWidth/Height = YGUndefined（无任何约束）
		if (n1)
		{
			YGNodeCalculateLayout(n1, YGUndefined, YGUndefined, YGDirectionLTR);
		}

		add(L"--- 直接计算后：YGNodeCalculateLayout(node1, NaN, NaN, LTR) ---");
		yogaSize(L"node1 (直接计算)", n1);
		yogaSize(L"node2 (直接计算)", n2);

		// 注：这里只改了 node1 子树的 yoga 布局字段，视觉 m_bounds 未变；
		// 下次根布局会按父约束重算并覆盖，无需手动恢复。
		add(L"（视觉不变；下次根布局会按父约束重算覆盖）");

		OutputDebugStringW(s.c_str());
		if (status) status->Text(s.c_str());

		// 写日志文件，便于无调试器时查看
		wchar_t tmp[MAX_PATH];
		DWORD len = ::GetTempPathW(MAX_PATH, tmp);
		if (len > 0 && len < MAX_PATH)
		{
			const std::wstring path = std::wstring(tmp) + L"TestYoga_probe.log";
			HANDLE h = ::CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
				nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h != INVALID_HANDLE_VALUE)
			{
				int sz = ::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
				if (sz > 0)
				{
					std::string utf8(sz, '\0');
					::WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, utf8.data(), sz, nullptr, nullptr);
					DWORD written = 0;
					::WriteFile(h, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
				}
				::CloseHandle(h);
			}
		}
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App& app = gui::App::Get();

	gui::Window wnd(L"TestYoga —— 400 → 600 → 900 逐层嵌套");
	wnd.SetMinSize(600, 600);
	wnd.SetSize(1040, 980);
	wnd.SetCenter();

	// node1：node 的内容（绿），保持 Auto×Auto。
	//  - 高度是 ScrollView 的主轴（Column），Auto 随内容长到 900；
	//  - 宽度是交叉轴：修复后 ScrollView::OnLayoutApplied 会把内容子树当根、
	//    用 YGUndefined 直接重测，拿到真实宽度 900（+border），所以无需手动给
	//    Width(900) 即可横向滚动。
	auto node1 = Panel_()
		.Width(gui::DimensionValue::Auto())
		.Height(gui::DimensionValue::Auto())
		.Background("#FF86EFAC")
		.Border(2, "#FF16A34A");
	node1.self->Name(L"node1");

	// node2：900x900，node1 的子节点（黄）
	auto node2 = Panel_()
		.Width(900)
		.Height(900)
		.Background("#FFFCD34D")
		.Border(2, "#FFCA8A04");
	node2.self->Name(L"node2");
	node1->AddChild(node2);

	// node：ScrollView，400x400 视口（蓝）。横向 + 纵向都开启。
	// node1 是 Auto×Auto，靠库内对 Content 的直接测量撑开交叉轴，无需手动设宽。
	auto node = ScrollView_()
		.Width(400)
		.Height(400)
		.Background("#FF93B4FA")
		.Border(2, "#FF2563EB")
		.HorizontalScrollMode(gui::ScrollMode::Enabled)
		.VerticalScrollMode(gui::ScrollMode::Enabled)
		.Content(node1.self);
	node.self->Name(L"node");

	auto status = Text_(L"").FontSize(12).Foreground("#FF0F172A");

	auto* nodePtr = node.self.get();
	auto* node1Ptr = node1.self.get();
	auto* node2Ptr = node2.self.get();
	auto* statusPtr = status.self.get();

	auto printBtn = Button_(L"打印尺寸").Height(32).Corner(6).FontSize(12);
	printBtn.OnClick([nodePtr, node1Ptr, node2Ptr, statusPtr] { PrintSizes(nodePtr, node1Ptr, node2Ptr, statusPtr); });

	auto probeBtn = Button_(L"直接 YG 计算").Height(32).Corner(6).FontSize(12);
	probeBtn.OnClick([nodePtr, node1Ptr, node2Ptr, statusPtr] { ProbeDirectCalculate(nodePtr, node1Ptr, node2Ptr, statusPtr); });

	// 实时切换 node 的 overflow，观察裁剪差异（ClipToBounds 由 Overflow 联动）
	auto makeOverflowBtn = [&](const wchar_t* label, gui::Overflow value)
	{
		auto btn = Button_(label).Height(32).Corner(6).FontSize(12);
		btn.OnClick([nodePtr, node1Ptr, node2Ptr, statusPtr, value]
		{
			nodePtr->Overflow(value);
			PrintSizes(nodePtr, node1Ptr, node2Ptr, statusPtr);
		});
		return btn;
	};
	auto overflowRow = Panel_()
		.FlexDirection(gui::FlexDirection::Row)
		.ColumnGap(8)
		.Children({ makeOverflowBtn(L"Visible", gui::Overflow::Visible),
					makeOverflowBtn(L"Hidden", gui::Overflow::Hidden),
					makeOverflowBtn(L"Scroll", gui::Overflow::Scroll) });

	auto hint = Text_(
		L"node = ScrollView 400x400（蓝）→ node1 Auto×Auto（绿）→ node2 900x900（黄）。"
		L"修复后：node1 保持 Auto 即可，交叉轴（横向）由库内直接测量内容真实尺寸撑开，"
		L"无需手动给 Width(900)。拖动滚动条 / 滚轮，应能横向 + 纵向滚到完整 900x900；"
		L"点“打印尺寸”查看 extent 是否为 904x904（900 + node1 两侧 border 各 2）。")
		.FontSize(12)
		.Foreground("#FF475569");

	auto root = Panel_()
		.Grow(1).Basis(0)
		.FlexDirection(gui::FlexDirection::Column)
		.Padding(24)
		.RowGap(12)
		.Background("#FFF1F5F9")
		.Children({ hint, printBtn, probeBtn, overflowRow, status, node });

	wnd.RootPanel()->AddChild(root);

	// 清掉上次的探针日志
	{
		wchar_t tmp[MAX_PATH];
		DWORD len = ::GetTempPathW(MAX_PATH, tmp);
		if (len > 0 && len < MAX_PATH)
			::DeleteFileW((std::wstring(tmp) + L"TestYoga_probe.log").c_str());
	}
	// 启动 300ms 后自动跑一次探针（确保首帧布局已完成），结果写入 %TEMP%\TestYoga_probe.log
	constexpr UINT_PTR kProbeTimerId = 2;
	const HWND hwnd = wnd.Handle();
	wnd.Timer([hwnd, nodePtr, node1Ptr, node2Ptr, statusPtr](UINT id)
	{
		if (id == kProbeTimerId)
		{
			::KillTimer(hwnd, kProbeTimerId);
			ProbeDirectCalculate(nodePtr, node1Ptr, node2Ptr, statusPtr);
		}
	});
	::SetTimer(hwnd, kProbeTimerId, 300, nullptr);

	// 启动后先打印一次，便于直接看到初始布局结果
	PrintSizes(node.self.get(), node1.self.get(), node2.self.get(), status.self.get());

	wnd.Show(nCmdShow);
	return app.Run();
}
#else

// 递归打印布局树
void printTree(YGNodeRef node, int depth, const std::wstring& name)
{
	std::wstring indent(depth * 2, L' ');
	float x = YGNodeLayoutGetLeft(node);
	float y = YGNodeLayoutGetTop(node);
	float w = YGNodeLayoutGetWidth(node);
	float h = YGNodeLayoutGetHeight(node);

	std::wcout << indent << name
		<< L" pos=(" << x << ", " << y << ")"
		<< L" size=(" << w << " x " << h << ")\n";

	for (size_t i = 0; i < YGNodeGetChildCount(node); ++i) {
		printTree(YGNodeGetChild(node, i), depth + 1, name + L"_child" + std::to_wstring(i));
	}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::hook_wcout_to_debug();

	// ============ 根节点 ============
	YGNodeRef root = YGNodeNew();
	YGNodeStyleSetWidth(root, 800);
	YGNodeStyleSetHeight(root, 600);
	YGNodeStyleSetFlexDirection(root, YGFlexDirectionRow);

	// ============ NodeA: 水平滚动容器 ============
	// 实现方式：宽度固定(视口)，overflow=scroll，flexDirection=row
	YGNodeRef nodeA = YGNodeNew();
	YGNodeStyleSetWidth(nodeA, 800);
	YGNodeStyleSetHeight(nodeA, 600);
	YGNodeStyleSetFlexDirection(nodeA, YGFlexDirectionRow);
	YGNodeStyleSetOverflow(nodeA, YGOverflowScroll);  // 关键：水平滚动
	YGNodeInsertChild(root, nodeA, 0);

	// ============ NodeC: 内容容器（有 10 个子节点） ============
	//YGNodeRef nodeT = YGNodeNew();
	//YGNodeStyleSetFlexDirection(nodeT, YGFlexDirectionColumn);
	//YGNodeStyleSetWidthAuto(nodeT);                    // 宽度由子节点决定
	//YGNodeStyleSetHeightAuto(nodeT);                   // 高度由子节点决定
	//YGNodeStyleSetFlexShrink(nodeT, 0);                // 不因父级空间不足而收缩
	//YGNodeInsertChild(nodeA, nodeT, 0);

	// ============ NodeC: 内容容器（有 10 个子节点） ============
	YGNodeRef nodeC = YGNodeNew();
	YGNodeStyleSetFlexDirection(nodeC, YGFlexDirectionColumn);
	YGNodeStyleSetPadding(nodeC, YGEdgeAll, 10);
	YGNodeStyleSetGap(nodeC, YGGutterAll, 8);
	YGNodeStyleSetWidthAuto(nodeC);                    // 宽度由子节点决定
	YGNodeStyleSetHeightAuto(nodeC);                   // 高度由子节点决定
	YGNodeStyleSetFlexShrink(nodeC, 0);                // 不因父级空间不足而收缩

	YGNodeStyleSetAlignSelf(nodeC, YGAlignFlexStart);

	YGNodeInsertChild(nodeA, nodeC, 0);

	// 10 个子节点

	YGNodeRef pp;

	const int N = 10;
	for (int i = 0; i < N; ++i) {
		YGNodeRef child = YGNodeNew();
		YGNodeStyleSetWidth(child, 1000);   // 留出 padding
		YGNodeStyleSetHeight(child, 200);  // 每个 100 高 → 总高 1000+ > 600，触发 B 垂直滚动
		YGNodeInsertChild(nodeC, child, i);
		if (i == 7)
		{
			pp = child;
		}
	}

	// ============ 计算布局 ============
	YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);

	YGNodeSetDirtiedFunc(nodeA, [](YGNodeConstRef node) {
		int a = 0;
		});

	YGNodeStyleSetHeight(pp, 200);


	// ============ 打印结果 ============
	printTree(root, 0, L"root");

	// 打印关键滚动信息
	//std::wcout << L"\n=== Scroll Info ===\n";
	//std::wcout << L"NodeA (horizontal scroll):\n";
	//std::wcout << L"  content width  = " << YGNodeLayoutGetWidth(nodeA) << L"\n";
	//std::wcout << L"  scrollWidth    = " << YGNodeLayoutGetWidth(nodeB) << L"\n";  // B 超出 A 的部分可横向滚动

	//std::wcout << L"NodeB (vertical scroll):\n";
	//std::wcout << L"  viewport height = " << YGNodeLayoutGetHeight(nodeB) << L"\n";
	//std::wcout << L"  content height  = " << YGNodeLayoutGetHeight(nodeC) << L"\n";
	//std::wcout << L"  scrollHeight    = " << YGNodeLayoutGetHeight(nodeC) << L" (C 总高超过 B 视口即可滚动)\n";

	// 清理
	YGNodeFreeRecursive(root);
	return 0;
}


#endif
