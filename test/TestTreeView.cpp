//====================================================================
//  TreeView 演示：树形节点 / 展开折叠 / 选择 / 滚动
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

namespace
{
	using namespace gui::ui;

	std::shared_ptr<gui::TreeViewNode> BuildTree()
	{
		auto root = gui::TreeViewNode::Create(L"此电脑");
		root->IsExpanded(true);

		auto docs = gui::TreeViewNode::Create(L"文档");
		docs->AddChildren(
			gui::TreeViewNode::Create(L"项目计划.docx"),
			gui::TreeViewNode::Create(L"季度预算.xlsx"),
			[] {
				auto n = gui::TreeViewNode::Create(L"会议纪要");
				n->AddChildren(
					gui::TreeViewNode::Create(L"2026-12-01 评审.md"),
					gui::TreeViewNode::Create(L"2026-11-28 站会.md"));
				return n;
			}());
		docs->IsExpanded(true);

		auto pics = gui::TreeViewNode::Create(L"图片");
		pics->AddChildren(
			gui::TreeViewNode::Create(L"截图_001.png"),
			gui::TreeViewNode::Create(L"截图_002.png"),
			gui::TreeViewNode::Create(L"壁纸.jpg"));

		auto src = gui::TreeViewNode::Create(L"源代码");
		src->AddChildren(
			[] {
				auto n = gui::TreeViewNode::Create(L"my_gui");
				n->AddChildren(
					gui::TreeViewNode::Create(L"include"),
					gui::TreeViewNode::Create(L"src"),
					gui::TreeViewNode::Create(L"CMakeLists.txt"));
				return n;
			}(),
			gui::TreeViewNode::Create(L"notes.txt"));
		src->IsExpanded(true);

		// 再加一些叶子，保证出现滚动条
		auto downloads = gui::TreeViewNode::Create(L"下载");
		for (int i = 1; i <= 24; ++i)
		{
			downloads->AddChild(gui::TreeViewNode::Create(L"安装包_" + std::to_wstring(i) + L".exe"));
		}

		root->AddChildren(docs, pics, src, downloads);
		return root;
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"TreeView 演示");
	wnd.SetMinSize(620, 460);
	wnd.SetSize(820, 640);
	wnd.SetCenter();

	auto info = Text_(L"未选择").FontSize(13).Foreground("#FF6B7280");

	auto tree = TreeView_()
		.RowHeight(32.0f)
		.Indent(24.0f)
		.Roots({ BuildTree() })
		.OnSelectionChanged([info](gui::TreeViewNode *node)
		{
			info.self->Text(node ? node->Text() : std::wstring(L"未选择"));
		});

	auto card = Card_(gui::FlexDirection::Column, 0)
		.Background("#FFFFFFFF")
		.Corner(12)
		.Border(1, "#FFE5E7EB")
		.Shadow(16.0f, 0.10f, 5.0f)
		.Children({
			Flex_(gui::FlexDirection::Row, 12)
				.AlignItems(gui::FlexAlign::Center)
				.Padding(gui::LengthThickness{
					gui::LengthValue::Point(16), gui::LengthValue::Point(12),
					gui::LengthValue::Point(16), gui::LengthValue::Point(12) })
				.Children({
					Text_(L"资源管理器").FontSize(14).Foreground("#FF111827"),
					info,
					Flex_(gui::FlexDirection::Row, 8)
						.AlignItems(gui::FlexAlign::Center)
						.Children({
							Button_(L"全部展开").OnClick([tree] { tree.self->ExpandAll(); }),
							Button_(L"全部折叠").OnClick([tree] { tree.self->CollapseAll(); }),
						}),
				}),
			FlexItem(tree).Grow(1),
		});

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Flex_(gui::FlexDirection::Column, 2)
				.Children({
					Text_(L"TreeView").FontSize(22).Foreground("#FF111827"),
					Text_(L"点击箭头 / 双击节点展开折叠，点击行选择，滚轮或拖动滚动条滚动")
						.FontSize(12)
						.Foreground("#FF6B7280"),
				}),
			FlexItem(card).Grow(1),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
