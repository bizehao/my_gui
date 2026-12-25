//====================================================================
//  GUI 性能测试
//
//  在一个可滚动的舞台里放 N 个真实控件（Rect），用一个高频定时器每帧驱动一次
//  全量失效，模拟“所有控件都脏”的压力场景，实时统计：
//    * FPS          —— 每秒完成的帧（动画节拍）数
//    * avg / max ms —— 单帧耗时（取最近 0.5s 窗口）
//    * Count        —— 当前舞台里的控件数量
//    * Mode         —— 当前压力模式
//
//  四种压力模式：
//    静态  —— 不做任何逐帧工作，FPS 应趋近 0（验证空闲时不浪费帧）
//    重绘  —— 每帧对所有控件重写 Style（纯合成视觉同步，像素不变）
//    颜色  —— 每帧更新所有控件的背景色（样式写回 + 渲染）
//    布局  —— 每帧改所有控件的尺寸（Measure + Arrange + 渲染，最重）
//
//  交互观察：拖动滚动条、缩放窗口、悬停 / 点击按钮，看高负载下是否跟手。
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <format>
#include <string>
#include <vector>

namespace
{
	using namespace gui::ui;
	using gui::Color;

	// HSV → gui::Color（A=255）
	Color Hsv(float h, float s, float v)
	{
		h = std::fmod(h, 360.0f);
		if (h < 0.0f) h += 360.0f;
		const float c = v * s;
		const float x = c * (1.0f - std::abs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
		const float m = v - c;
		float r = 0.0f, g = 0.0f, b = 0.0f;
		if (h < 60.0f)      { r = c; g = x; b = 0.0f; }
		else if (h < 120.0f){ r = x; g = c; b = 0.0f; }
		else if (h < 180.0f){ r = 0.0f; g = c; b = x; }
		else if (h < 240.0f){ r = 0.0f; g = x; b = c; }
		else if (h < 300.0f){ r = x; g = 0.0f; b = c; }
		else                { r = c; g = 0.0f; b = x; }

		auto to8 = [](float f) {
			return static_cast<uint8_t>(std::clamp(f * 255.0f, 0.0f, 255.0f));
		};
		return Color{ 255, to8(r + m), to8(g + m), to8(b + m) };
	}

	enum class StressMode : int
	{
		Static = 0,   // 空闲
		Repaint = 1,  // 纯重绘
		Color = 2,    // 颜色动画
		Layout = 3,   // 尺寸动画（触发布局）
	};

	const wchar_t* ModeName(StressMode m)
	{
		switch (m)
		{
			case StressMode::Static:  return L"静态";
			case StressMode::Repaint: return L"重绘";
			case StressMode::Color:   return L"颜色";
			case StressMode::Layout:  return L"布局";
		}
		return L"?";
	}

	const char* ModeId(StressMode m)
	{
		switch (m)
		{
			case StressMode::Static:  return "static";
			case StressMode::Repaint: return "repaint";
			case StressMode::Color:   return "color";
			case StressMode::Layout:  return "layout";
		}
		return "?";
	}

	StressMode ParseMode(const std::wstring& s)
	{
		if (s == L"repaint") return StressMode::Repaint;
		if (s == L"color")   return StressMode::Color;
		if (s == L"layout")  return StressMode::Layout;
		return StressMode::Static;
	}

	struct PerfScene
	{
		static constexpr int   kTimerId   = 1001;
		static constexpr UINT  kTimerMs   = 16;       // ≈ 60fps 节拍
		static constexpr float kCellSize  = 40.0f;
		static constexpr float kCellGap   = 6.0f;
		static constexpr int   kMaxCount  = 20000;

		gui::Window* wnd = nullptr;

		std::shared_ptr<gui::Panel>      stage;       // 装 rect 的容器（Flex 换行）
		std::vector<std::shared_ptr<gui::Control>> rects;

		std::shared_ptr<gui::TextBlock>  fpsText;
		std::shared_ptr<gui::TextBlock>  frameText;
		std::shared_ptr<gui::TextBlock>  countText;
		std::shared_ptr<gui::TextBlock>  modeText;

		winrt::event_token timerToken{};
		std::shared_ptr<gui::Button> toggleBtn;
		bool stopped = false;

		StressMode mode   = StressMode::Color;
		bool       running = true;
		int        count  = 2000;
		uint32_t   frame  = 0;        // 累计动画帧（用于色相 / 正弦相位）

		// ---- 统计窗口 ----
		using Clock = std::chrono::steady_clock;
		Clock::time_point lastTick{};
		Clock::time_point windowStart{};
		uint64_t framesInWindow = 0;
		double   sumFrameMs = 0.0;
		double   maxFrameMs = 0.0;

		// ---- 压测模式（命令行驱动：mode / count / 时长 / 日志文件）----
		bool       headless = false;
		double     durationSec = 0.0;
		std::filesystem::path logPath;
		std::ofstream log;
		Clock::time_point startTime{};
		bool       quitPosted = false;
		// 全进程累计（summary 统计，跳过首 1 秒 warmup）
		uint64_t   totalFrames = 0;
		double     totalMs = 0.0;
		double     totalMaxMs = 0.0;
		bool       warmupSkipped = false;

		void Attach(gui::Window& w)
		{
			wnd = &w;
			Build();
			SetCount(count);

			timerToken = wnd->Timer([this](UINT id) {
				if (id == kTimerId) OnTick();
			});
			::SetTimer(wnd->Handle(), kTimerId, kTimerMs, nullptr);
			startTime = Clock::now();
			windowStart = startTime;

			if (!logPath.empty())
			{
				log.open(logPath, std::ios::out | std::ios::trunc);
				log << "mode,count,fps,avg_ms,max_ms\n";
			}
			UpdateHUD();

			wnd->Destroyed([this]() { Stop(); });
		}

		void Stop()
		{
			if (stopped || !wnd) return;
			stopped = true;
			if (timerToken) { wnd->Timer(timerToken); timerToken = {}; }
			::KillTimer(wnd->Handle(), kTimerId);
		}

		~PerfScene() { Stop(); }

		//================================================================
		// UI 构建
		//================================================================
		void Build()
		{
			auto makeLabel = [](const wchar_t* title) {
				return Text_(title).FontSize(12).Foreground("#FF6B7280");
			};
			auto makeValue = [](const wchar_t* init) {
				auto t = Text_(init).FontSize(14).Foreground("#FF111827").FontWeight(gui::FontWeight::SemiBold);
				return t;
			};

			fpsText   = makeValue(L"FPS: --").self;
			frameText = makeValue(L"帧: -- ms").self;
			countText = makeValue(L"数量: --").self;
			modeText  = makeValue(L"模式: --").self;

			auto stageNode = Panel_();
			stage = stageNode.self;
			stage->FlexDirection(gui::FlexDirection::Row);
			stage->Wrap(gui::FlexWrap::Wrap);
			stage->RowGap(kCellGap);
			stage->ColumnGap(kCellGap);

			auto scroll = ScrollView_()
				.HorizontalScrollBarVisibility(gui::ScrollBarVisibility::Disabled)
				.Content(stageNode);

			// 暂停 / 继续按钮（保留引用以切换文案）
			toggleBtn = std::make_shared<gui::Button>();
			toggleBtn->Text(L"暂停");
			toggleBtn->FontSize(12.0f);
			toggleBtn->Click([this]() {
				running = !running;
				toggleBtn->Text(running ? L"暂停" : L"继续");
				UpdateHUD();
			});

			// ---- 顶部 HUD ----
			auto hud = Card_(gui::FlexDirection::Column, 8)
				.Padding(14)
				.Background("#FFFFFFFF")
				.Corner(10)
				.Border(1, "#FFE5E7EB")
				.Children({
					Flex_(gui::FlexDirection::Row, 24)
						.AlignItems(gui::FlexAlign::Center)
						.Wrap(gui::FlexWrap::Wrap)
						.Children({
							Flex_(gui::FlexDirection::Column, 0).Children({ makeLabel(L"FPS"),   TextNodePtr(fpsText) }),
							Flex_(gui::FlexDirection::Column, 0).Children({ makeLabel(L"帧耗时"), TextNodePtr(frameText) }),
							Flex_(gui::FlexDirection::Column, 0).Children({ makeLabel(L"控件数"), TextNodePtr(countText) }),
							Flex_(gui::FlexDirection::Column, 0).Children({ makeLabel(L"模式"),   TextNodePtr(modeText) }),
						}),
					Flex_(gui::FlexDirection::Row, 8)
						.AlignItems(gui::FlexAlign::Center)
						.Wrap(gui::FlexWrap::Wrap)
						.Children({
							ModeButton(L"静态", StressMode::Static),
							ModeButton(L"重绘", StressMode::Repaint),
							ModeButton(L"颜色", StressMode::Color),
							ModeButton(L"布局", StressMode::Layout),
							CountButton(L"-1000", -1000),
							CountButton(L"+1000", +1000),
							CountButton(L"×2", 0, true),
							CountButton(L"÷2", 0, false, true),
							ButtonNodePtr(toggleBtn),
						}),
					Text_(L"拖动滚动条 / 缩放窗口 / 悬停按钮，观察高负载下的交互流畅度。")
						.FontSize(11).Foreground("#FF9CA3AF"),
				});

			auto root = Flex_(gui::FlexDirection::Column, 12)
				.Grow(1).Basis(0)
				.Padding(16)
				.Background("#FFF3F5F9")
				.Children({
					FlexItem(hud),
					FlexItem(scroll).Grow(1),
				});

			wnd->RootPanel()->AddChild(root);
		}

		// TextBlockNode 包装成可塞进 Children({...}) 的节点
		TextBlockNode TextNodePtr(std::shared_ptr<gui::TextBlock> tb)
		{
			TextBlockNode n;
			n.self = std::move(tb);
			return n;
		}

		// ButtonNode 包装（保留 shared_ptr 以便运行时改文案）
		ButtonNode ButtonNodePtr(std::shared_ptr<gui::Button> b)
		{
			ButtonNode n;
			n.self = std::move(b);
			return n;
		}

		ButtonNode ModeButton(const wchar_t* label, StressMode m)
		{
			return Button_(label).FontSize(12).OnClick([this, m]() {
				mode = m;
				UpdateHUD();
			});
		}

		// delta != 0 → 加减；doubleHalve==true → ×2；halve==true → ÷2
		ButtonNode CountButton(const wchar_t* label, int delta,
			bool doubleIt = false, bool halveIt = false)
		{
			return Button_(label).FontSize(12).OnClick([this, delta, doubleIt, halveIt]() {
				int n = count;
				if (doubleIt)      n *= 2;
				else if (halveIt)  n /= 2;
				else               n += delta;
				n = std::clamp(n, 0, kMaxCount);
				SetCount(n);
			});
		}

		//================================================================
		// 控件数量
		//================================================================
		void SetCount(int n)
		{
			count = n;
			rects.clear();
			if (stage) stage->ClearChildren();
			rects.reserve(static_cast<size_t>(n));

			for (int i = 0; i < n; ++i)
			{
				const Color c = Hsv(static_cast<float>(i) * 0.37f, 0.65f, 0.92f);
				auto rect = Rect_().Size(kCellSize, kCellSize).Corner(3).Background(c);
				std::shared_ptr<gui::Control> r = rect;
				rects.push_back(r);
				if (stage) stage->AddChild(r);
			}
			UpdateHUD();
		}

		//================================================================
		// 帧驱动
		//================================================================
		void OnTick()
		{
			const auto now = Clock::now();
			if (lastTick == Clock::time_point{})
			{
				lastTick = now;
				windowStart = now;
				return;
			}

			const double dtMs = std::chrono::duration<double, std::milli>(now - lastTick).count();
			lastTick = now;

			if (running)
			{
				++frame;
				ApplyMode();
			}

			// 统计
			++framesInWindow;
			sumFrameMs += dtMs;
			maxFrameMs = std::max(maxFrameMs, dtMs);

			const double windowMs = std::chrono::duration<double, std::milli>(now - windowStart).count();
			if (windowMs >= 500.0)
			{
				const double fps = framesInWindow * 1000.0 / windowMs;
				const double avg = sumFrameMs / static_cast<double>(framesInWindow);
				fpsText->Text(std::format(L"FPS: {:.1f}", fps));
				frameText->Text(std::format(L"帧: {:.2f} / {:.2f} ms (avg / max)", avg, maxFrameMs));
				countText->Text(std::format(L"数量: {}", count));
				modeText->Text(std::format(L"模式: {}  {}", ModeName(mode), running ? L"" : L"(已暂停)"));

				// 日志（压测模式）
				const double elapsedSec = std::chrono::duration<double>(now - startTime).count();
				if (log.is_open())
				{
					log << ModeId(mode) << "," << count << ","
						<< std::format("{:.2f}", fps) << ","
						<< std::format("{:.3f}", avg) << ","
						<< std::format("{:.3f}", maxFrameMs) << "\n";
					log.flush();
				}

				// 累计 summary（跳过首 1 秒 warmup）
				if (elapsedSec >= 1.0)
				{
					warmupSkipped = true;
					totalFrames += framesInWindow;
					totalMs += windowMs;
					totalMaxMs = std::max(totalMaxMs, maxFrameMs);
				}

				framesInWindow = 0;
				sumFrameMs = 0.0;
				maxFrameMs = 0.0;
				windowStart = now;

				// 压测模式：到时自动退出
				if (headless && !quitPosted && elapsedSec >= durationSec)
				{
					quitPosted = true;
					if (log.is_open())
					{
						const double avgFps = totalFrames * 1000.0 / totalMs;
						const double avgFrameMs = totalMs / static_cast<double>(totalFrames);
						log << "SUMMARY," << ModeId(mode) << "," << count << ","
							<< "fps=" << std::format("{:.2f}", avgFps) << ","
							<< "avg_ms=" << std::format("{:.3f}", avgFrameMs) << ","
							<< "max_ms=" << std::format("{:.3f}", totalMaxMs) << "\n";
						log.close();
					}
					Stop();
					// 走已验证的“关闭窗口 → RemoveWindow → Quit”路径退出消息循环
					if (wnd) ::DestroyWindow(wnd->Handle());
					gui::App::Get().Quit(0);
				}
			}
		}

		void ApplyMode()
		{
			switch (mode)
			{
				case StressMode::Static:
					break;

				case StressMode::Repaint:
					// InvalidateRender 是 protected，外部不可调；
					// 重新写回当前底色会触发样式属性回调，重新同步合成视觉（背景 / 描边 / 不透明度）。
					for (auto& r : rects) r->Background(gui::PseudoClass::None, r->Background(gui::PseudoClass::None));
					break;

				case StressMode::Color:
				{
					for (size_t i = 0; i < rects.size(); ++i)
					{
						const Color c = Hsv(static_cast<float>(i) * 0.37f + static_cast<float>(frame) * 2.0f,
							0.7f, 0.9f);
						rects[i]->Background(gui::PseudoClass::None, c);
					}
					break;
				}

				case StressMode::Layout:
				{
					for (size_t i = 0; i < rects.size(); ++i)
					{
						const float phase = (static_cast<float>(frame) + static_cast<float>(i) * 0.13f) * 0.08f;
						const float s = kCellSize + std::sin(phase) * 8.0f;
						rects[i]->Width(gui::DimensionValue::Point(static_cast<float>(s)));
						rects[i]->Height(gui::DimensionValue::Point(static_cast<float>(s)));
					}
					break;
				}
			}
		}

		void UpdateHUD()
		{
			countText->Text(std::format(L"数量: {}", count));
			modeText->Text(std::format(L"模式: {}  {}", ModeName(mode), running ? L"" : L"(已暂停)"));
		}
	};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	// 用法：TestPerf.exe [mode] [count] [durationSec] [logfile]
	//   mode: static | repaint | color | layout   （默认 color）
	//   count: 控件数量 0~20000                    （默认 2000）
	//   durationSec > 0：压测模式，到时写 SUMMARY 并自动退出
	//   logfile：CSV 路径；压测模式默认 perf_log.csv
	gui::App::Init();
	gui::App& app = gui::App::Get();

	PerfScene scene;
	if (__argc >= 2) scene.mode = ParseMode(__wargv[1]);
	if (__argc >= 3)
		scene.count = std::clamp(_wtoi(__wargv[2]), 0, PerfScene::kMaxCount);
	if (__argc >= 4)
	{
		scene.durationSec = std::max(0.0, _wtof(__wargv[3]));
		scene.headless = scene.durationSec > 0.0;
	}
	if (__argc >= 5) scene.logPath = __wargv[4];
	else if (scene.headless) scene.logPath = L"perf_log.csv";

	gui::Window wnd(L"GUI 性能测试");
	wnd.SetMinSize(620, 420);
	wnd.SetSize(1120, 760);
	wnd.SetCenter();

	scene.Attach(wnd);

	wnd.Show(nCmdShow);
	return app.Run();
}
