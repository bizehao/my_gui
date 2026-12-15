// Glass Demo —— 用现有能力拼出的"全玻璃"界面：
//   * Window::Acrylic(true)：窗口背景交给系统亚克力，边缘能看到桌面模糊
//   * 内置彩色光斑：几个大圆角半透明色块，作为玻璃卡片的"底衬"
//   * 卡片：半透明白底 + 细白描边 + 圆角 + 柔和投影，透出底下的颜色
//   * HoverAnimation（附加属性）：按钮悬停轻微放大
// 全部使用 gui 已有控件与 DSL，没有新增渲染代码。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <gui/Util/Colors.h>
#include <gui/Theme/Fluent.h>

#include <winrt/base.h>
#include <iostream>
#include <string_view>

using namespace gui;
using namespace gui::ui;
using namespace winrt;

namespace
{
	/// 玻璃卡片外壳：半透明底 + 圆角 + 细描边 + 柔和投影
	template <class NodeT>
	NodeT GlassCard(NodeT card, std::string_view tint = "#59FFFFFF")
	{
		card.Padding(22)
			.Background(tint)
			.Border(1, "#80FFFFFF")
			.Corner(18)
			.Shadow(30, 0.18f, 12);
		return card;
	}

	/// 背景光斑：圆角取边长一半即圆形
	ControlNode Blob(float size, std::string_view color, float x, float y)
	{
		return Rect_()
			.Size(size, size)
			.Position(gui::PositionType::Absolute)
			.Inset(gui::Edge::Left, gui::DimensionValue::Point(x))
			.Inset(gui::Edge::Top, gui::DimensionValue::Point(y))
			.Corner(size * 0.5f)
			.Background(color);
	}

	/// 次要的玻璃按钮（半透明底 + 白描边）
	ButtonNode GlassButton(std::wstring text)
	{
		return Button_(std::move(text))
			.Background("#40FFFFFF")
			.Border(1, "#66FFFFFF")
			.Foreground("#E4000000")
			.Corner(10)
			.HoverScale(1.02);
	}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();

	gui::App::Get().SetDebugHighlightEnabled(true);

	gui::Window wnd(L"Glass Demo — Acrylic");
	wnd.SetSize(820, 760);
	wnd.SetCenter();

	// 玻璃的前提：窗口背景透明，交给系统亚克力模糊桌面
	wnd.Acrylic(true);
	wnd.Show(nCmdShow);

	//==================== 背景光斑 ====================
	// 背景独立铺满窗口，内容层参与正常的 Flex 布局。
	wnd.RootPanel()->AddChild(
		Panel_()
			.Position(gui::PositionType::Absolute)
			.Inset(gui::DimensionThickness::All(gui::DimensionValue::Point(0)))
			.HitTestVisible(false)
			.Children({
				Blob(520.0f, "#552563EB", -150.0f, -170.0f),   // 蓝
				Blob(460.0f, "#4D7C3AED", 430.0f, -120.0f),    // 紫
				Blob(420.0f, "#3DEC4899", -110.0f, 430.0f),    // 粉
				Blob(380.0f, "#4006B6D4", 500.0f, 470.0f),     // 青
			})
	);

	//==================== 内容 ====================
	wnd.RootPanel()->AddChild(
		Panel_(Stack_(Orientation::Vertical, 18))
			.Width(700)
			.AlignSelf(gui::FlexAlign::Center)
			.Padding(gui::LengthThickness{
				gui::LengthValue::Point(0.0f), gui::LengthValue::Point(28.0f),
				gui::LengthValue::Point(0.0f), gui::LengthValue::Point(28.0f) })
			.Children({
				//==================== 标题 ====================
				Text_(L"Glass")
					.FontSize(34)
					.FontWeight(gui::FontWeight::SemiBold)
					.Foreground("#E4000000"),
				Text_(L"亚克力窗口 · 半透明卡片 · 圆角 · 柔和投影")
					.FontSize(13)
					.Foreground("#99000000"),

				//==================== 卡片一：设置 ====================
				GlassCard(Card_(FlexDirection::Column, 14, 0))
					.Children({
						Text_(L"外观")
							.FontSize(17)
							.FontWeight(gui::FontWeight::SemiBold)
							.Foreground("#E4000000"),

						TextBox_(L"")
							.Placeholder(L"输入点什么…")
							.Height(46)
							.FontSize(14)
							.Padding(10)
							.Background("#33FFFFFF")
							.Border(1, "#66FFFFFF")
							.Corner(10)
							.Foreground("#E4000000")
							.PlaceholderColor("#77000000")
							.SelectionBgColor("#33005FB8"),

						Flex_(FlexDirection::Row, 0, 14)
							.AlignItems(FlexAlign::Center)
							.Children({
								Text_(L"透明度").FontSize(13).Foreground("#CC000000"),
								FlexItem(Slider_().Minimum(0).Maximum(100).Value(72)).Grow(1),
								Text_(L"72%").FontSize(13).Foreground("#CC000000"),
							}),

						Flex_(FlexDirection::Row, 0, 22)
							.AlignItems(FlexAlign::Center)
							.Children({
								CheckBox_(L"启用模糊").IsChecked(true),
								RadioButton_(L"浅色").GroupName(L"theme").IsChecked(true),
								RadioButton_(L"深色").GroupName(L"theme"),
							}),
					}),

				//==================== 卡片二：时钟 + 操作 ====================
				GlassCard(Card_(FlexDirection::Row, 0, 24))
					.Children({
						Clock_()
							.Size(150, 150)
							.DialColor("#66FFFFFF")
							.TickColor("#99000000")
							.HandColor("#E4000000")
							.SecondHandColor("#FF3B30")
							.RefreshInterval(100),

						FlexItem(Flex_(FlexDirection::Column, 0, 10).Children({
							Text_(L"实时时钟")
								.FontSize(17)
								.FontWeight(gui::FontWeight::SemiBold)
								.Foreground("#E4000000"),
							Text_(L"Clock 控件直接画在半透明卡片上")
								.FontSize(12)
								.Foreground("#99000000"),
							Flex_(FlexDirection::Row, 0, 10).Children({
								GlassButton(L"次要操作")
									.OnClick([] { std::wcout << L"secondary clicked\n"; }),
								Button_(L"主要操作")
									.Accent(true)
									.Corner(10)
									.HoverScale(1.02)
									.OnClick([] { std::wcout << L"primary clicked\n"; }),
							}),
						})).Grow(1),
					}),

				//==================== 卡片三：材质色板 ====================
				GlassCard(Card_(FlexDirection::Column, 12, 0))
					.Children({
						Text_(L"材质")
							.FontSize(17)
							.FontWeight(gui::FontWeight::SemiBold)
							.Foreground("#E4000000"),
						Flex_(FlexDirection::Row, 0, 12).Children({
							FlexItem(Panel_()
								.JustifyContent(FlexJustify::Center)
								.Height(64)
								.Background("#26FFFFFF")
								.Border(1, "#4DFFFFFF")
								.Corner(12)
								.Children({
									Text_(L"Frost").Center().FontSize(13).Foreground("#CC000000"),
								})).Grow(1),
							FlexItem(Panel_()
								.JustifyContent(FlexJustify::Center)
								.Height(64)
								.Background("#33FFFFFF")
								.Border(1, "#66FFFFFF")
								.Corner(12)
								.Children({
									Text_(L"Acrylic").Center().FontSize(13).Foreground("#CC000000"),
								})).Grow(1),
							FlexItem(Panel_()
								.JustifyContent(FlexJustify::Center)
								.Height(64)
								.Background("#40FFFFFF")
								.Border(1, "#80FFFFFF")
								.Corner(12)
								.Children({
									Text_(L"Mica").Center().FontSize(13).Foreground("#CC000000"),
								})).Grow(1),
						}),
					}),
			})
	);

	return gui::App::Get().Run();
}
