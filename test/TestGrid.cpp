//====================================================================
//  GridLayout 演示（WinUI3 Grid 语义）
//
//  * Columns: Pixel(220) + Star(1) + Star(2)
//  * Rows: Auto(header) + Star + Star + Auto(footer)
//  * 标题 / 底栏跨 3 列；侧栏跨 2 行
//  * 显式定位，不做 CSS 自动流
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

	FlexNode Card(gui::FlexDirection direction, float gap)
	{
		return Flex_(direction, gap)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.10f, 4.0f);
	}

	FlexNode Header()
	{
		return Flex_(gui::FlexDirection::Row, 12)
			.AlignItems(gui::FlexAlign::Center)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(gui::Thickness{ 16, 12, 16, 12 })
			.Shadow(14.0f, 0.10f, 4.0f)
			.Children({
				Flex_(gui::FlexDirection::Column, 2)
					.Children({
						Text_(L"GridLayout").FontSize(20).Foreground("#FF111827"),
						Caption(L"Auto / Pixel / Star 轨道 + RowSpan / ColumnSpan"),
					}),
				Rect_().Size(1, 24).Background("#FFE5E7EB"),
				Button_(L"新建").Accent().HoverScale(1.04f),
				Button_(L"刷新").HoverScale(1.04f),
			});
	}

	FlexNode Sidebar()
	{
		return Card(gui::FlexDirection::Column, 8)
			.Children({
				Text_(L"导航").FontSize(14).Foreground("#FF111827"),
				Button_(L"概览").HoverScale(1.02f),
				Button_(L"活动").HoverScale(1.02f),
				Button_(L"设置").HoverScale(1.02f),
				Caption(L"侧栏：Column(0), Row(1), RowSpan(2)"),
			});
	}

	FlexNode ChartCard()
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
				Caption(L"Column(1), ColumnSpan(2)"),
				bars,
			});
	}

	FlexNode StatCard(const wchar_t *title, const wchar_t *value, const char *accent)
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
			.Padding(gui::Thickness{ 14, 10, 14, 10 })
			.Children({
				Caption(L"Footer"),
				Caption(L"Row(3), ColumnSpan(3)"),
			});
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"GridLayout 演示 —— WinUI3 风格");
	wnd.SetMinSize(860, 560);
	wnd.SetSize(1120, 720);
	wnd.SetCenter();

	auto grid = Grid_()
		.Columns({
			gui::GridLength::Pixel(220),
			gui::GridLength::Star(1.0),
			gui::GridLength::Star(2.0),
		})
		.Rows({
			gui::GridLength::Auto(),
			gui::GridLength::Star(1.4),
			gui::GridLength::Star(1.0),
			gui::GridLength::Auto(),
		})
		.Spacing(16)
		.Padding(20)
		.Background("#FFF1F4FA")
		.Children({
			GridItem(Header()).Column(0).ColumnSpan(3),
			GridItem(Sidebar()).Row(1).Column(0).RowSpan(2),
			GridItem(ChartCard()).Row(1).Column(1).ColumnSpan(2),
			GridItem(StatCard(L"今日访问", L"12,480", "#FF3B82F6")).Row(2).Column(1),
			GridItem(StatCard(L"转化率", L"4.72%", "#FF10B981")).Row(2).Column(2),
			GridItem(Footer()).Row(3).Column(0).ColumnSpan(3),
		});

	wnd.RootPanel()->AddChild(grid);

	wnd.Show(nCmdShow);
	return app.Run();
}
