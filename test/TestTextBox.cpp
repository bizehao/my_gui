//====================================================================
//  TextBox 演示：WinUI 3 / Fluent 输入框外观
//  默认 / 占位文本 / 多行 / 禁用 / 聚焦（底部强调色线）
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

namespace
{
	using namespace gui::ui;

	CardNode Card()
	{
		return Card_(gui::FlexDirection::Column, 8)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.08f, 4.0f);
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"TextBox 演示");
	wnd.SetMinSize(560, 520);
	wnd.SetSize(680, 900);
	wnd.SetCenter();

	// 默认：浅色填充 + 1px 描边 + 4px 圆角
	auto plain = TextBox_(L"Hello, WinUI 3")
		.Height(gui::DimensionValue::Point(32))
		.FontSize(14);

	// 占位文本：空文本时显示，聚焦后仍保留
	auto placeholder = TextBox_(L"")
		.Placeholder(L"请输入内容…")
		.Height(gui::DimensionValue::Point(32))
		.FontSize(14);

	// 多行：内容溢出时右侧出现覆层滚动条
	auto multiline = TextBox_(L"多行文本会按内容宽度自动换行。\n"
		L"高度固定，超出部分用滚轮滚动。\n"
		L"第三行：光标移动时会自动滚入可视区。\n"
		L"第四行：选区使用强调色的半透明底色。\n"
		L"第五行：滚动条在悬停时加深。")
		.Height(gui::DimensionValue::Point(80))
		.FontSize(14);

	// 禁用态
	auto disabled = TextBox_(L"禁用状态：文字与底色都变淡")
		.Height(gui::DimensionValue::Point(32))
		.FontSize(14)
		.Enabled(false);

	// 聚焦：底部 2px 强调色线（构造时还没挂到窗口，稍后 Show 之后再聚焦）
	auto focused = TextBox_(L"聚焦：底部有一条 2px 强调色线")
		.Height(gui::DimensionValue::Point(32))
		.FontSize(14);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"TextBox").FontSize(22).Foreground("#FF111827"),
			Text_(L"WinUI 3 外观：1px 描边 + 4px 圆角，悬停加深，聚焦时底部强调色线").FontSize(12).Foreground("#FF6B7280"),

			Card().Children({
				Text_(L"默认").FontSize(14).Foreground("#FF111827"),
				plain,
			}),

			Card().Children({
				Text_(L"占位文本").FontSize(14).Foreground("#FF111827"),
				placeholder,
			}),

			Card().Children({
				Text_(L"多行 + 滚动条").FontSize(14).Foreground("#FF111827"),
				multiline,
			}),

			Card().Children({
				Text_(L"禁用").FontSize(14).Foreground("#FF111827"),
				disabled,
			}),

			Card().Children({
				Text_(L"聚焦").FontSize(14).Foreground("#FF111827"),
				focused,
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);

	// 窗口已可见，这里才能真正拿到焦点并显示底部强调色线
	focused.self->Focus();

	return app.Run();
}
