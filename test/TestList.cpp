//====================================================================
//  VirtualListView 演示：10,000 行数据，只挂载视口内的行
//
//  * data       —— 只给项数
//  * renderItem —— create 建一套行控件，bind 把 index 的数据刷进这一行
//  * itemHeight —— 每行高度不同，验证可变行高
//
//  行复用：滚出视口的行不销毁，放进列表的回收池；滚回来时取出同类型的旧行
//  调用 bind 刷新数据，只有池里取不到时才调用 create 新建。
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/ContentControl.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <gui/Util/Colors.h>

#include <format>
#include <span>

namespace
{
	using namespace gui::ui;

	constexpr int kRowCount = 1000;

	/// 可变行高：每 5 行一轮，46 / 54 / 62 / 70 / 78
	float RowHeightOf(int index)
	{
		return 46.0f + static_cast<float>(index % 5) * 8.0f;
	}

	gui::Color PaletteColor(int index)
	{
		static const gui::Color kPalette[] = {
			gui::Colors::FromHex(L"#FF60A5FA"),
			gui::Colors::FromHex(L"#FF34D399"),
			gui::Colors::FromHex(L"#FFF59E0B"),
			gui::Colors::FromHex(L"#FFA78BFA"),
			gui::Colors::FromHex(L"#FFFB7185"),
			gui::Colors::FromHex(L"#FF22D3EE"),
		};
		return kPalette[index % 6];
	}

	/// 纯视觉改底色：只替换 normal 态背景，不触发布局
	void SetBackground(gui::Control &control, gui::Color color)
	{
		gui::ControlStyle style;
		style.normal.Background(color);
		control.Style(std::move(style));
	}

	/// 一行的视图：需要随数据刷新的子控件都挂在自己身上，
	/// 复用旧行时 bind 直接从成员取出来改写，不需要重建控件树
	class RowView final : public gui::ContentControl
	{
	public:
		explicit RowView(std::shared_ptr<gui::Control> root) : m_root(std::move(root))
		{
			// 内容层铺满行视图本身（行视图由列表铺满内容区宽 / 项高）
			m_root->Position(gui::PositionType::Absolute);
			m_root->Inset(gui::Edge::Left, gui::DimensionValue::Point(0.0f));
			m_root->Inset(gui::Edge::Top, gui::DimensionValue::Point(0.0f));
			m_root->Inset(gui::Edge::Right, gui::DimensionValue::Point(0.0f));
			m_root->Inset(gui::Edge::Bottom, gui::DimensionValue::Point(0.0f));
		}

		std::span<const std::shared_ptr<gui::Control>> Children() const override
		{
			return std::span<const std::shared_ptr<gui::Control>>{ &m_root, 1 };
		}

		/// 当前绑定的数据下标：行内按钮回调靠它知道自己现在代表哪一行
		int index = -1;

		std::shared_ptr<gui::Control> icon;
		std::shared_ptr<gui::TextBlock> title;
		std::shared_ptr<gui::TextBlock> subtitle;
		std::shared_ptr<gui::Button> button;

	private:
		std::shared_ptr<gui::Control> m_root;
	};

	/// 新建行视图的计数：复用生效时，它在滚动中的增长远慢于经过的行数
	struct CreateStats
	{
		std::shared_ptr<gui::TextBlock> label;
		int count = 0;
	};

	/// create：只负责搭控件结构，数据留空，由 bind 填
	std::shared_ptr<gui::Control> CreateRow(
		const std::shared_ptr<gui::TextBlock> &status,
		const std::shared_ptr<CreateStats> &stats)
	{
		if (stats)
		{
			++stats->count;
			stats->label->Text(std::format(L"已新建 {} 次行视图", stats->count));
		}

		auto icon = Rect_().Size(30, 30).Corner(8);
		auto title = Text_(L"").FontSize(14).Foreground(L"#FF111827");
		auto subtitle = Text_(L"").FontSize(12).Foreground(L"#FF6B7280");
		auto button = Button_(L"打开").FontSize(12).OnClick([]() {
			int a = 0;
			});

		auto root = Flex_(gui::FlexDirection::Row, 12)
			.Padding(gui::LengthThickness{
				gui::LengthValue::Point(12), gui::LengthValue::Point(8),
				gui::LengthValue::Point(12), gui::LengthValue::Point(8) })
			.AlignItems(gui::FlexAlign::Center)
			.Children({
				icon,
				Flex_(gui::FlexDirection::Column, 2)
					.Grow(1)
					.Children({ title, subtitle }),
				button,
			});

		auto view = std::make_shared<RowView>(root.self);
		view->icon = icon.self;
		view->title = title.self;
		view->subtitle = subtitle.self;
		view->button = button.self;

		// 点击回调只装一次：复用后靠 view->index 找到自己当前代表的那一行
		std::weak_ptr<RowView> weak = view;
		button.self->Click([weak, status]
		{
			const auto self = weak.lock();
			if (!self || self->index < 0)
			{
				return;
			}
			status->Text(std::format(L"已点击第 {} 行的「打开」按钮", self->index + 1));
		});

		return view;
	}

	/// bind：把 index 的数据写进已存在的行视图（新建的行同样会走一遍）
	void BindRow(gui::Control &view, int index, bool selected)
	{
		auto &row = static_cast<RowView &>(view);
		row.index = index;

		row.title->Text(std::format(L"资源文件 {:05}.dat", index + 1));
		row.subtitle->Text(std::format(
			L"项目 / 素材 / 2026 Q3  ·  {:.1f} KB  ·  2026-12-02",
			12.0 + static_cast<double>(index % 900) * 1.7));

		SetBackground(view, selected
			? gui::Colors::FromHex(L"#FFF0F6FF")
			: (index % 2 == 0 ? gui::Colors::FromHex(L"#FFFFFFFF")
			                  : gui::Colors::FromHex(L"#FFF8FAFC")));
		SetBackground(*row.icon, PaletteColor(index));
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"VirtualListView 演示");
	wnd.SetMinSize(620, 460);
	wnd.SetSize(820, 640);
	wnd.SetCenter();

	auto info = Text_(L"未选择").FontSize(13).Foreground("#FF6B7280");
	const auto status = info.self;

	auto counter = Text_(L"已新建 0 次行视图").FontSize(13).Foreground("#FF6B7280");
	const auto stats = std::make_shared<CreateStats>();
	stats->label = counter.self;

	auto list = VirtualList_()
		.Data([] { return kRowCount; })
		.ItemHeight([](int index) { return RowHeightOf(index); })
		.RenderItem(
			[status, stats](int, bool) { return CreateRow(status, stats); },
			[](gui::Control &view, int index, bool selected) { BindRow(view, index, selected); })
		.OnSelectionChanged([status](int index)
		{
			status->Text(index < 0
				? std::wstring(L"未选择")
				: std::format(L"已选择第 {} 行", index + 1));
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
					gui::LengthValue::Point(16),	gui::LengthValue::Point(12) })
				.Children({
					Text_(L"文件").FontSize(14).Foreground("#FF111827"),
					info,
					counter,
				}),
			FlexItem(list).Grow(1),
		});

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Flex_(gui::FlexDirection::Column, 2)
				.Children({
					Text_(L"VirtualListView").FontSize(22).Foreground("#FF111827"),
					Text_(L"10,000 行数据 · create/bind 复用行视图 · 每行高度不同")
						.FontSize(12).Foreground("#FF6B7280"),
				}),
			FlexItem(card).Grow(1),
			Text_(L"滚轮滚动 / 拖动右侧滚动条 / 点击行选择 / 点「打开」按钮验证项内控件可交互")
				.FontSize(12).Foreground("#FF9CA3AF"),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
