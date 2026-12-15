//====================================================================
//  Flex 布局演示（原 Grid 场景，用嵌套 flex 表达）
//
//  * 外层 Column：Header / 主体 / Footer
//  * 主体 Row：侧栏固定 220（Basis + Shrink 0），右侧 Grow(1)
//  * 右侧 Column：图表 Grow(1) + 两张指标卡并排
//
//  全局只有 flex 一种布局模型（Yoga），不再提供 Grid。
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

namespace
{
	using namespace gui::ui;

	TextBlockNode Caption(std::wstring text)
	{
		return Text_(std::move(text)).FontSize(12).Foreground("#FF6B7280");
	}

	CardNode Card(gui::FlexDirection direction, float gap)
	{
		return Card_(direction, gap)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.10f, 4.0f);
	}

	CardNode Header()
	{
		return Card_(gui::FlexDirection::Row, 12)
			.AlignItems(gui::FlexAlign::Center)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(gui::LengthThickness{
				gui::LengthValue::Point(16), gui::LengthValue::Point(12),
				gui::LengthValue::Point(16), gui::LengthValue::Point(12) })
			.Shadow(14.0f, 0.10f, 4.0f)
			.Children({
				FlexItem(Flex_(gui::FlexDirection::Column, 2)
					.Children({
						Text_(L"Flex 布局").FontSize(20).Foreground("#FF111827"),
						Caption(L"嵌套 flex：Basis / Grow / Shrink"),
					})).Grow(1),
				Rect_().Size(1, 24).Background("#FFE5E7EB"),
				Button_(L"新建").Accent(),
				Button_(L"刷新"),
			});
	}

	CardNode Sidebar()
	{
		return Card(gui::FlexDirection::Column, 8)
			.Children({
				Text_(L"导航").FontSize(14).Foreground("#FF111827"),
				Button_(L"概览"),
				Button_(L"活动"),
				Button_(L"设置"),
				Caption(L"侧栏：Column + Basis(220)"),
			});
	}

	CardNode ChartCard()
	{
		auto bars = Flex_(gui::FlexDirection::Row, 10)
			.AlignItems(gui::FlexAlign::End)
			.Children({
				Rect_().Size(28, 42).Corner(6).Background("#FF93C5FD"),
				Rect_().Size(28, 70).Corner(6).Background("#FF60A5FA"),
				Rect_().Size(28, 54).Corner(6).Background("#FF3B82F6"),
				Rect_().Size(28, 92).Corner(6).Background("#FF2563EB"),
				Rect_().Size(28, 64).Corner(6).Background("#FF1D4ED8"),
				Rect_().Size(28, 110).Corner(6).Background("#FF1E40AF"),
			});

		return Card(gui::FlexDirection::Column, 12)
			.Children({
				Text_(L"周活跃度").FontSize(15).Foreground("#FF111827"),
				Caption(L"主体区域 Grow(1) 吃掉剩余空间"),
				FlexItem(bars).Grow(1),
			});
	}

	CardNode StatCard(const wchar_t *title, const wchar_t *value, const char *accent)
	{
		return Card(gui::FlexDirection::Column, 6)
			.Children({
				Caption(title),
				Text_(value).FontSize(24).Foreground("#FF111827"),
				Rect_().Size(56, 4).Corner(2).Background(accent),
			});
	}

	FlexNode Footer()
	{
		return Flex_(gui::FlexDirection::Row, 8)
			.Background("#FFFFFFFF")
			.Corner(10)
			.Padding(gui::LengthThickness{
				gui::LengthValue::Point(14), gui::LengthValue::Point(10),
				gui::LengthValue::Point(14), gui::LengthValue::Point(10) })
			.Children({
				Caption(L"Footer"),
				Caption(L"由外层 Column 的 flexGrow 决定"),
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"Flex 布局演示 —— 原 Grid 场景");
	wnd.SetMinSize(860, 560);
	wnd.SetSize(1120, 720);
	wnd.SetCenter();

	auto root = Flex_(gui::FlexDirection::Column, 16)
		.Grow(1).Basis(0)
		.Padding(20)
		.Background("#FFF1F4FA")
		.Children({
			FlexItem(Header()),
			FlexItem(Flex_(gui::FlexDirection::Row, 16).Children({
				FlexItem(Sidebar()).Basis(220).Shrink(0),
				FlexItem(Flex_(gui::FlexDirection::Column, 16).Children({
					FlexItem(ChartCard()).Grow(1),
					FlexItem(Flex_(gui::FlexDirection::Row, 16).Children({
						FlexItem(StatCard(L"今日访问", L"12,480", "#FF3B82F6")).Grow(1),
						FlexItem(StatCard(L"转化率", L"4.72%", "#FF10B981")).Grow(1),
					})).Grow(1),
				})).Grow(1),
			})).Grow(1),
			FlexItem(Footer()),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
