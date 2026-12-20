// Demo：App 管消息循环，Window 只管窗口本身。

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Util/Util.h>
#include <winrt/base.h>
#include <gui/Util/Colors.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/Button.h>
#include <gui/Controls/ToolTip.h>
#include <gui/Controls/Popup.h>
#include <gui/Core/Dialog.h>
#include <gui/Dsl.h>
#include <iostream>
#include <winrt/Windows.Foundation.h>
#include <chrono>
#include <gui/Rendering/D2D.h>
#include <gui/Util/Util.h>

#include <windows.ui.composition.interop.h>
#include <winrt/windows.ui.composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.Diagnostics.h>
#include <winrt/base.h>

using namespace gui::ui;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace std::chrono_literals;

// Dialog 示例：继承 gui::Dialog，在 OnInitDialog 里往 RootPanel 抛控件。
// 模态显示用 DoModal(parent)，确定 / 取消通过 EndDialog 返回 nRetCode。
// （Dialog 会自动居中于父窗口；Esc 走对话框默认行为 = IDCANCEL。）
class DemoDialog final : public gui::Dialog
{
public:
    DemoDialog() : gui::Dialog(L"my_gui Dialog 示例", 380, 260) {}

protected:
    BOOL OnInitDialog() override
    {
        // 基类此时已经建好 Composition 管线和根 Panel，可以直接加控件
        if (!gui::Dialog::OnInitDialog())
        {
            return FALSE;
        }

        auto root = std::make_shared<gui::Panel>();
        root->FlexDirection(gui::FlexDirection::Column);
        root->RowGap(10.0f);
        root->Padding(gui::LengthThickness::All(gui::LengthValue::Point(16)));

        root->AddChild(
            Text_(L"这是一个模态对话框，内容同样是 gui 控件：")
                .FontSize(14)
                .Foreground("#FF202020"));

        auto input = TextBox_(L"")
            .Placeholder(L"对话框里也可以正常输入…")
            .Height(gui::DimensionValue::Point(64))
            .FontSize(14)
            .Foreground("#FF000000")
            .Background("#FFFFFFFF")
            .Border(1, "#33000000")
            .Corner(4);
        root->AddChild(input);

        auto ok = Button_()
            .Corner(4)
            .Text(L"确定（IDOK）")
            .Background("#4A90E2", gui::PseudoClass::None)
            .Background("#3A7BC8", gui::PseudoClass::PointerOver)
            .Foreground("#FFFFFFFF")
            .OnClick([this]() { EndDialog(IDOK); });
        auto cancel = Button_()
            .Corner(4)
            .Text(L"取消（IDCANCEL）")
            .OnClick([this]() { EndDialog(IDCANCEL); });

        root->AddChild(ok);
        root->AddChild(cancel);

        RootPanel()->AddChild(root);
        return TRUE;
    }
};

// 非模态 Dialog 示例：Create + Show，不阻塞主窗口。
// 对象需要自己保活（这里由按钮的 Click 回调持有 shared_ptr）；
// 关闭请用 Destroy()，或在控件回调里 PostMessage(WM_CLOSE) 延后销毁，
// 不要在控件的事件回调里直接 Destroy —— 窗口销毁会同步析构整棵控件树，
// 当前正在执行的控件会被一起释放。
class NonModalDialog final : public gui::Dialog
{
public:
    NonModalDialog() : gui::Dialog(L"my_gui 非模态对话框", 340, 210) {}

protected:
    BOOL OnInitDialog() override
    {
        if (!gui::Dialog::OnInitDialog())
        {
            return FALSE;
        }

        auto root = std::make_shared<gui::Panel>();
        root->FlexDirection(gui::FlexDirection::Column);
        root->RowGap(10.0f);
        root->Padding(gui::LengthThickness::All(gui::LengthValue::Point(16)));

        root->AddChild(
            Text_(L"非模态：不会阻塞主窗口，和主窗口可以交替操作。")
                .FontSize(14)
                .Foreground("#FF202020"));

        auto input = TextBox_(L"")
            .Placeholder(L"这里同样可以输入…")
            .Height(gui::DimensionValue::Point(56))
            .FontSize(14)
            .Foreground("#FF000000")
            .Background("#FFFFFFFF")
            .Border(1, "#33000000")
            .Corner(4);
        root->AddChild(input);

        auto closeBtn = Button_()
            .Corner(4)
            .Text(L"关闭（Destroy）")
            .OnClick([this]()
                {
                    // 延后到本次输入派发结束再销毁窗口，避免析构正在执行的控件
                    ::PostMessage(Handle(), WM_CLOSE, 0, 0);
                });
        root->AddChild(closeBtn);

        RootPanel()->AddChild(root);
        return TRUE;
    }
};

//struct A {};
//struct B{};

int WINAPI wWinMain(HINSTANCE hInstance,
	HINSTANCE hPrevInstance,
	PWSTR lpCmdLine,
	int nCmdShow)
{

	/*auto bptr = std::make_shared<B>();
	std::any aa = bptr;
	auto p1 = std::any_cast<std::shared_ptr<A>>(aa);*/

	gui::hook_wcout_to_debug();

	gui::App::Init();
	gui::App& app = gui::App::Get();
	app.AddFonts({ L"IDR_ICON_FONT" });
	app.SetDebugHighlightEnabled(true);
	//todo:
	//gui::D2D::Get().AddFonts({ L"IDR_ICON_FONT" });

	// 注册成功后，即可用 ttf 内部字体名创建 HFONT / DirectWrite 字体，
	// 例如 CreateFontW(..., L"<字体内部名称>", ...) 绘制图标字形。

	gui::Window wnd(L"my_gui WTL Demo - Close to exit");
	wnd.SetSize(600, 600);
	wnd.SetCenter();
	//wnd.Acrylic(true);
	wnd.Show(nCmdShow);

	auto stackPanel = std::make_shared<gui::Panel>();
	stackPanel->FlexDirection(gui::FlexDirection::Column);
	stackPanel->RowGap(0.0f);
	stackPanel->Width(gui::DimensionValue::Auto()); //Point(200)
	stackPanel->Height(gui::DimensionValue::Auto()); //Point(200)
	//stackPanel->Width(gui::DimensionValue::Point(200)); //Point(200)
	//stackPanel->Height(gui::DimensionValue::Point(796)); //Point(200)
	{
		const auto margin = gui::DimensionValue::Point(20);
		stackPanel->Margin(gui::DimensionThickness{ margin, margin, margin, margin });
	}
	stackPanel->Padding(gui::LengthThickness::All(gui::LengthValue::Point(10)));

	stackPanel->BorderThickness(10);
	//stackPanel->AlignSelf(gui::FlexAlign::Center);
	auto style = stackPanel->Style();
	style.normal.BorderColor(gui::Colors::FromHex(L"#9649F2"));
	stackPanel->Style(style);

	//auto rect = Rect_().
	//	Name(L"TestRect").
	//	Corner(4).
	//	Border(4, "#FF23F2").
	//	Margin(DimensionValue::Point(10)).
	//	Size(40, 40).//Center().
	//	Background("#20F90000");
	//stackPanel->AddChild(rect);

	//wnd.RootPanel()->AddChild(stackPanel);

#if 1
	std::vector<std::shared_ptr<gui::Control>> vec;

	auto addBtn = Button_()
		.Corner(6)
		.Border(2, "#FF23F2")
		.Center()
		.Text(L"添加按钮")
		.Background("#FF6012", PseudoClass::None)
		.Background("#2AFF0C", PseudoClass::PointerOver)
		.Background("#9222FF", PseudoClass::Pressed)
		.OnClick([stackPanel, &vec]() {
			auto rect = Rect_().
				Corner(4).
				Border(2, "#FF23F2").
				Size(40, 40).Center().
				Background("#20F90000");
			vec.push_back(rect);
			stackPanel->AddChild(rect);
			});
	auto deleteBtn = Button_()
		.Corner(6)
		.Border(2, "#FF23F2")
		.Center()
		.Text(L"删除按钮")
		.Background("#FF6012", PseudoClass::None)
		.Background("#2AFF0C", PseudoClass::PointerOver)
		.Background("#9222FF", PseudoClass::Pressed)
		.OnClick([stackPanel, &vec]() {
			if (!vec.empty())
			{
				stackPanel->RemoveChild(vec.front().get());
				vec.erase(vec.begin());
			}
			});
	//stackPanel->AddChild(addBtn);
	//stackPanel->AddChild(deleteBtn);

	// 显隐示例：目标控件 + 切换按钮，用来验证 Visibility::Collapsed
	// （不参与布局、不绘制、不参与命中测试）
	auto visibilityTarget = Rect_()
		.Name(L"VisibilityTarget")
		.Corner(6)
		.Border(2, "#FF23F2")
		.Size(240, 56)
		.Center()
		.Background("#40F90000");
	stackPanel->AddChild(visibilityTarget);

	auto visibilityBtn = Button_()
		.Corner(6)
		.Border(2, "#E5A93B")
		.Center()
		.Text(L"隐藏目标控件")
		.Background("#FFF6E5", PseudoClass::None)
		.Background("#FFE7BF", PseudoClass::PointerOver)
		.Background("#FFD79A", PseudoClass::Pressed)
		.With([target = visibilityTarget.self](gui::Button& button)
			{
				// target 是控件树持有的控件，生命周期覆盖该回调
				button.Click([target, self = &button]()
					{
						const bool hide = target->Visibility() == gui::Visibility::Visible;
						target->Visibility(hide ? gui::Visibility::Collapsed : gui::Visibility::Visible);
						self->Text(hide ? L"显示目标控件" : L"隐藏目标控件");
					});
			});
	stackPanel->AddChild(visibilityBtn);
	//gui::ToolTip::Set(*visibilityBtn.self, L"切换上方紫色方块与按钮的显隐（Collapsed）");

	// tooltip 示例：短文本
	gui::ToolTip::Set(*addBtn, L"添加一个按钮");
	// tooltip 示例：长文本折行 + 更短的显示延迟
	gui::ToolTip::Set(*deleteBtn, gui::ToolTipOptions{
		.text = L"删除最早添加的那个按钮。文本较长时会按 maxWidth 自动折行，"
				L"并且靠近窗口边缘时浮层会翻转、贴边显示。",
		.showDelayMs = 300,
		.maxWidth = 260.0f,
		});
	// tooltip 示例：挂在父 Panel 上，验证沿父链归属（子控件未设置时使用父级 tooltip）
	//gui::ToolTip::Set(*stackPanel, L"这是一个容器 Panel 的 tooltip");

	// popup 示例：按钮点开后弹出菜单。
	// 关闭时机：点外部（吞掉这次点击）、点锚点自身（宿主自动 toggle）、Esc、窗口失焦。
	auto popupMenu = std::make_shared<gui::Popup>();
	popupMenu->Placement(gui::PopupPlacement::Bottom);
	popupMenu->Offset(0.0f, 6.0f);
	popupMenu->MaxHeight(260.0f);

	auto popupContent = std::make_shared<gui::Panel>();
	popupContent->FlexDirection(gui::FlexDirection::Column);
	popupContent->RowGap(6.0f);
	popupContent->Padding(gui::LengthThickness::All(gui::LengthValue::Point(8)));
	popupContent->MinWidth(gui::DimensionValue::Point(200));
	popupContent->BorderThickness(1);
	popupContent->CornerRadius(8);
	{
		// popup 默认不带装饰：背景 / 描边 / 圆角全部由内容控件自己提供
		gui::ControlStyle menuStyle;
		menuStyle.normal.Background(gui::Colors::FromHex(L"#FFFFFFFF"))
			.BorderColor(gui::Colors::FromHex(L"#33000000"));
		popupContent->Style(menuStyle);
	}

	auto popupItemA = Button_()
		.Corner(4)
		.Center()
		.Text(L"菜单项 A")
		.Background("#E8F0FE", gui::PseudoClass::None)
		.Background("#D2E3FC", gui::PseudoClass::PointerOver)
		.OnClick([popupMenu]() { popupMenu->Close(); });
	auto popupItemB = Button_()
		.Corner(4)
		.Center()
		.Text(L"菜单项 B")
		.Background("#E8F0FE", gui::PseudoClass::None)
		.Background("#D2E3FC", gui::PseudoClass::PointerOver)
		.OnClick([popupMenu]() { popupMenu->Close(); });
	// popup 内的控件悬停时仍能显示 tooltip（父链查表照旧）
	gui::ToolTip::Set(*popupItemB, L"popup 内的控件也能显示 tooltip");

	popupContent->AddChild(popupItemA);
	popupContent->AddChild(popupItemB);
	popupMenu->Content(popupContent);

	auto popupBtn = Button_()
		.Corner(6)
		.Border(2, "#4A90E2")
		.Center()
		.Text(L"打开 popup 菜单")
		.Background("#E8F0FE", gui::PseudoClass::None)
		.Background("#D2E3FC", gui::PseudoClass::PointerOver)
		.Background("#B3D4F5", gui::PseudoClass::Pressed)
		.With([popupMenu](gui::Button& button)
			{
				// target 取的是控件对象本身的地址（button 只是它的引用），
				// 按钮对象由控件树持有，生命周期覆盖该回调。
				button.Click([popupMenu, target = &button]() { popupMenu->Toggle(*target); });
			});
	//stackPanel->AddChild(popupBtn);

	// Dialog 示例：模态对话框；返回值显示在按钮上方的文本里
	auto dialogResult = Text_(L"对话框返回值：—")
		.FontSize(14)
		.Foreground("#FF404040");
	//stackPanel->AddChild(dialogResult);

	auto dialogBtn = Button_()
		.Corner(6)
		.Border(2, "#7A5AF8")
		.Center()
		.Text(L"打开对话框（模态）")
		.Background("#F0EDFF", gui::PseudoClass::None)
		.Background("#E3DDFF", gui::PseudoClass::PointerOver)
		.Background("#D3C9FF", gui::PseudoClass::Pressed)
		.With([&wnd, textControl = dialogResult.self](gui::Button& button)
			{
				button.Click([&wnd, textControl]()
					{
						DemoDialog dialog;
						// DoModal 阻塞到 EndDialog；父窗口在模态期间被禁用
						const INT_PTR result = dialog.DoModal(wnd.Handle());

						std::wstring text = L"对话框返回值：" + std::to_wstring(result);
						if (result == IDOK)
						{
							text += L"（确定）";
						}
						else if (result == IDCANCEL)
						{
							text += L"（取消）";
						}
						textControl->Text(text);
					});
			});
	//stackPanel->AddChild(dialogBtn);

	// 非模态示例：Create + Show。对象由下面的 shared_ptr 保活；
	// 关闭后 m_hWnd 会变为空，再次点击按钮可复用同一对象重新 Create。
	auto nonModalDialog = std::make_shared<NonModalDialog>();
	auto nonModalBtn = Button_()
		.Corner(6)
		.Border(2, "#0FA36B")
		.Center()
		.Text(L"打开对话框（非模态）")
		.Background("#E7F7F0", gui::PseudoClass::None)
		.Background("#D2F0E3", gui::PseudoClass::PointerOver)
		.Background("#BDE8D7", gui::PseudoClass::Pressed)
		.With([&wnd, nonModalDialog](gui::Button& button)
			{
				button.Click([&wnd, nonModalDialog]()
					{
						if (!nonModalDialog->IsValid() && !nonModalDialog->Create(wnd.Handle()))
						{
							return;
						}
						nonModalDialog->Show();
					});
			});
	//stackPanel->AddChild(nonModalBtn);

	auto scrollview = ScrollView_()
		.Center()
		.Size(400, 800)
		.Border(2, "#93FFF2")
		.Content(stackPanel);

	scrollview->VerticalScrollMode(gui::ScrollMode::Enabled);
	scrollview->VerticalScrollBarVisibility(gui::ScrollBarVisibility::Visible);

	wnd.RootPanel()->AddChild(scrollview);
#endif 

	//wnd.RootPanel()->AddChild(
	//	Panel_(Stack_(gui::Orientation::Vertical, 10))
	//	.Padding(0)
	//	.Center()
	//	.Corner(0)
	//	.Border(10, "#9649F2")
	//	.Children({

	//		Rect_().Corner(10).Border(10, "#FF23F2").Size(200,200).Center().Background("#20F90000"),

	//		Button_(L"注册成功后")
	//		.Accent(true)
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.OnClick([&wnd] {
	//			using namespace winrt::Windows::UI::Composition::Diagnostics;
	//			auto rootVisual = wnd.GetRootVisual();
	//			auto cp = rootVisual.Compositor();
	//			CompositionDebugSettings settings = CompositionDebugSettings::TryGetSettings(cp);
	//			CompositionDebugHeatMaps heatMaps = settings.HeatMaps();
	//			heatMaps.ShowOverdraw(rootVisual, CompositionDebugOverdrawContentKinds::All);
	//			heatMaps.ShowRedraw(rootVisual);
	//			}),

	//		Button_(L"导出")
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.FontSize(14)
	//		.Foreground("#000000")
	//		.Background("#FFFFFF"),

	//		Button_(L"导入")
	//		.AlignSelf(gui::FlexAlign::Center)
	//		.FontSize(14)
	//		.Foreground("#000000")
	//		.Background("#FFFFFF"),
	//		 
	//		 
	//		CheckBox_(L"记住我")
	//			.IsChecked(true)
	//			.OnCheckedChanged([](bool v) {
	//				std::wcout << L"checkBox: " << (v ? L"on" : L"off") << L"\n";
	//				}),
	//		RadioButton_(L"选项 A").GroupName(L"demo").IsChecked(true),
	//		RadioButton_(L"选项 B").GroupName(L"demo")
	//			.OnCheckedChanged([](bool v) {
	//				std::wcout << L"radio B: " << (v ? L"on" : L"off") << L"\n";
	//				}),
	//		CheckBox_(L"禁用复选框").IsChecked(true).Enabled(false),
	//		RadioButton_(L"禁用单选框").GroupName(L"demo2").Enabled(false),
	//		Rect_().Size(60, 60).Center().Background("#FF46FF"),
	//		Text_(L"初始文本字符数用鼠标拖动选中一段文字").Foreground("#FF000000").FontSize(14).Center().BorderColor("#E53935").BorderThickness(2),
	//		Clock_()
	//			.Size(180, 180)
	//			.Center()
	//			.DialColor("#FFFFFF")      // 也支持 L"#fff" / Color
	//			.TickColor("#444444")
	//			.HandColor("#222222")
	//			.SecondHandColor("#E53935")
	//			.ShowSecondHand(true)
	//			.RefreshInterval(100),     // 毫秒
	//		TextBox_(L"字符数初始文本")
	//			.Placeholder(L"字符数请输入…")
	//			.Size(240, 96)
	//			.FontSize(14)
	//			.Foreground("#FF000000")
	//			.Background("#FFFFFFFF")
	//			.Border(1, "#33000000")
	//			.Corner(4)
	//			.PlaceholderColor("#99000000")
	//			.With([](gui::TextBox& tb) { tb.Focus(); })
	//		})
	//);

	int exitCode = app.Run();

	gui::restore_wcout();

	return exitCode;
}
