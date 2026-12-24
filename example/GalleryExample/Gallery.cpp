//====================================================================
//  控件总览示例：仿 WinUI 3 Gallery 的左右两栏布局，逐一演示现有控件。
//
//  界面结构（全部由根面板撑满客户区）：
//    * 顶部标题行：CONTROL GALLERY + 说明，右侧显示当前选中的控件名
//    * 主体一行：
//        - 左侧导航（固定 240 DIP）：每个控件一个导航项，整行可点击
//        - 右侧内容区（FlexGrow(1)）：只挂当前选中控件的演示页
//  演示页在首次构建后缓存，切换时重新挂到内容宿主的滚动容器里，
//  这样切换只做重新挂载，不重复构建控件。
//
//  整体配色为 WinUI 3 浅色主题：页面底色 #F3F3F3、白色卡片、#E5E5E5 描边、#005FB8 强调色。
//  控件内部本来也按 Fluent 浅色主题自绘，与卡片同色系，因此直接放在卡片里展示。
//====================================================================

#include <gui/Controls/Button.h>
#include <gui/Controls/CalendarView.h>
#include <gui/Controls/CheckBox.h>
#include <gui/Controls/Clock.h>
#include <gui/Controls/ColorPicker.h>
#include <gui/Controls/ContextMenu.h>
#include <gui/Controls/DatePicker.h>
#include <gui/Controls/RadioButton.h>
#include <gui/Controls/ScrollView.h>
#include <gui/Controls/Slider.h>
#include <gui/Controls/SplitContainer.h>
#include <gui/Controls/Stepper.h>
#include <gui/Controls/Switch.h>
#include <gui/Controls/TabView.h>
#include <gui/Controls/TextBlock.h>
#include <gui/Controls/TextBox.h>
#include <gui/Controls/TimePicker.h>
#include <gui/Controls/ToolTip.h>
#include <gui/Controls/TreeView.h>
#include <gui/Controls/VirtualListView.h>
#include <gui/Core/App.h>
#include <gui/Core/Panel.h>
#include <gui/Core/Window.h>
#include <gui/Util/Colors.h>

#include <dwmapi.h>

#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using gui::Button;
    using gui::Control;
    using gui::DimensionValue;
    using gui::FlexAlign;
    using gui::FlexDirection;
    using gui::FontWeight;
    using gui::Panel;
    using gui::TextBlock;

    constexpr gui::Color Ink(unsigned rgb, unsigned alpha = 255)
    {
        return { static_cast<uint8_t>(alpha), static_cast<uint8_t>(rgb >> 16),
            static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb) };
    }

    //---------------- WinUI 3 浅色调色板 ----------------
    // 本示例的全部颜色都收敛在这里，页面构建函数里不再出现裸色值。

    constexpr auto Background = Ink(0xF3F3F3);         ///< 窗口 / 页面底色
    constexpr auto NavBackground = Ink(0xF7F7F7);      ///< 导航栏底色
    constexpr auto NavHover = Ink(0xE9E9E9);           ///< 导航悬停
    constexpr auto NavPressed = Ink(0xE0E0E0);         ///< 导航按下
    constexpr auto NavSelected = Ink(0xE8F1FC);        ///< 导航选中底色
    constexpr auto NavSelectedHover = Ink(0xDEEBFB);   ///< 选中项悬停
    constexpr auto NavSelectedPressed = Ink(0xD2E2F7); ///< 选中项按下
    constexpr auto NavSelectedText = Ink(0x003E92);    ///< 导航选中文字
    constexpr auto CardBackground = Ink(0xFFFFFF);     ///< 卡片 / 内容容器
    constexpr auto ControlFill = Ink(0xFFFFFF);        ///< 输入框 / 列表等控件底色
    constexpr auto SubtleFill = Ink(0xFAFAFA);         ///< 次级填充（列表行 / 分栏）
    constexpr auto ControlHover = Ink(0xF6F6F6);       ///< 控件悬停
    constexpr auto Stroke = Ink(0xE5E5E5);             ///< 描边
    constexpr auto TextColor = Ink(0x1A1A1A);          ///< 主文字
    constexpr auto Muted = Ink(0x5D5D5D);              ///< 次要文字
    constexpr auto Accent = Ink(0x005FB8);             ///< 强调色
    constexpr auto RowOdd = Ink(0xFFFFFF);             ///< 列表奇数行
    constexpr auto RowEven = Ink(0xFAFAFA);            ///< 列表偶数行
    constexpr auto ClockTick = Ink(0xC8C8C8);          ///< 表盘刻度

    gui::LengthThickness Insets(float horizontal, float vertical)
    {
        const auto x = gui::LengthValue::Point(horizontal);
        const auto y = gui::LengthValue::Point(vertical);
        return { x, y, x, y };
    }

    gui::LengthThickness Insets(float left, float top, float right, float bottom)
    {
        return { gui::LengthValue::Point(left), gui::LengthValue::Point(top),
            gui::LengthValue::Point(right), gui::LengthValue::Point(bottom) };
    }

    void Fill(Control& control, gui::Color background, float radius = 0.0f,
        gui::Color border = Ink(0, 0))
    {
        gui::ControlStyle style;
        style.normal.Background(background).BorderColor(border);
        control.Style(std::move(style));
        control.CornerRadius(radius);
        control.BorderThickness(border.A > 0 ? 1.0f : 0.0f);
    }

    std::shared_ptr<Panel> Row(float gap = 0.0f)
    {
        auto row = std::make_shared<Panel>();
        row->FlexDirection(FlexDirection::Row);
        row->AlignItems(FlexAlign::Center);
        row->ColumnGap(gap);
        return row;
    }

    std::shared_ptr<Panel> Column(float gap = 0.0f)
    {
        auto column = std::make_shared<Panel>();
        column->RowGap(gap);
        return column;
    }

    std::shared_ptr<TextBlock> Label(const std::wstring& text, float size = 13.0f,
        gui::Color color = TextColor, FontWeight weight = FontWeight::Normal)
    {
        auto label = std::make_shared<TextBlock>();
        label->FontSize(size);
        label->FontWeight(weight);
        label->Foreground(color);
        label->Text(text);
        label->IsHitTestVisible(false);
        return label;
    }

    void Spacer(Panel& panel)
    {
        auto gap = std::make_shared<Panel>();
        gap->FlexGrow(1.0f);
        gap->IsHitTestVisible(false);
        panel.AddChild(gap);
    }

    /// 普通按钮：直接用库的默认外观（Fluent 浅色：32 高 / 圆角 4 / ControlFill 填充 + 细描边）
    std::shared_ptr<Button> Action(const std::wstring& title, float width)
    {
        auto button = std::make_shared<Button>();
        button->Text(title);
        button->Width(DimensionValue::Point(width));
        return button;
    }

    /// 强调按钮：只切到 Accent 语义，其余沿用库的默认四态样式
    std::shared_ptr<Button> AccentAction(const std::wstring& title, float width)
    {
        auto button = Action(title, width);
        button->Accent(true);
        return button;
    }

    /// 输入框外观：白底 + 浅描边，与卡片区分开又保持同色系
    void InputSkin(Control& control)
    {
        gui::ControlStyle style;
        style.normal.Background(ControlFill).BorderColor(Stroke);
        style.pointerOver.Background(ControlHover).BorderColor(Stroke);
        control.Style(std::move(style));
        control.CornerRadius(8.0f);
        control.BorderThickness(1.0f);
    }

    /// 一行外框：固定行高，让行内的控件按行内对齐而不是被拉伸
    std::shared_ptr<Panel> Line(float height, float gap = 14.0f)
    {
        auto line = Row(gap);
        line->Height(DimensionValue::Point(height));
        return line;
    }

    /// 左侧导航项：整行可点击的一行控件名。
    /// 继承 TextBlock 复用文字绘制，再补上悬停 / 按下 / 选中三态与点击回调。
    class NavItem final : public gui::TextBlock
    {
    public:
        explicit NavItem(const std::wstring& title)
        {
            Text(title);
            FontSize(13.0f);
            Height(DimensionValue::Point(36.0f));
            CornerRadius(6.0f);
            // 左侧内边距 16；上下按 13 号字行高（约 18）居中
            Padding(Insets(16.0f, 9.0f, 8.0f, 0.0f));
            ApplyLook();
        }

        /// 选中态：换浅蓝底 + 深蓝文字
        void Selected(bool value)
        {
            if (m_selected == value)
            {
                return;
            }
            m_selected = value;
            ApplyLook();
        }

        void Clicked(std::function<void()> handler)
        {
            m_clicked = std::move(handler);
        }

    protected:
        void OnPointerPressed(gui::PointerArgs& args) override
        {
            args.Handled = true;
            SetPseudoClass(gui::PseudoClass::Pressed, true);
            m_pressed = true;
        }

        void OnPointerReleased(gui::PointerArgs& args) override
        {
            const bool pressed = m_pressed;
            m_pressed = false;
            SetPseudoClass(gui::PseudoClass::Pressed, false);

            // 与 Button 一致：只有"在项内按下 → 在项内抬起"才算点击
            if (!pressed || args.IsCanceled || !m_clicked)
            {
                return;
            }
            const auto point = args.Position;
            if (point.X >= 0.0f && point.Y >= 0.0f &&
                point.X < ActualWidth() && point.Y < ActualHeight())
            {
                m_clicked();
            }
        }

        HCURSOR CursorOverride(gui::Point) const override
        {
            return ::LoadCursorW(nullptr, IDC_HAND);
        }

    private:
        /// 按选中态重设四态样式与文字色
        void ApplyLook()
        {
            gui::ControlStyle style;
            if (m_selected)
            {
                style.normal.Background(NavSelected);
                style.pointerOver.Background(NavSelectedHover);
                style.pressed.Background(NavSelectedPressed);
            }
            else
            {
                style.normal.Background(Ink(0x000000, 0)); ///< 透明底
                style.pointerOver.Background(NavHover);
                style.pressed.Background(NavPressed);
            }
            Style(std::move(style));
            Foreground(m_selected ? NavSelectedText : Muted);
        }

        bool m_selected = false;
        bool m_pressed = false;
        std::function<void()> m_clicked;
    };

    void BindListRow(Control& view, int index, bool selected);
    void BindNodeRow(Control& view, gui::TreeViewNode& node, int depth, bool selected);

    std::shared_ptr<Control> CreateListRow(int index, bool selected)
    {
        auto row = Row(12.0f);
        row->Padding(Insets(10.0f, 0.0f));

        auto dot = std::make_shared<Panel>();
        dot->Width(DimensionValue::Point(6.0f));
        dot->Height(DimensionValue::Point(6.0f));
        Fill(*dot, Accent, 3.0f);
        dot->IsHitTestVisible(false);
        row->AddChild(dot);

        row->AddChild(Label(L"", 12.5f, TextColor, FontWeight::SemiBold));
        Spacer(*row);
        row->AddChild(Label(L"", 11.5f, Muted));

        BindListRow(*row, index, selected);
        return row;
    }

    void BindListRow(Control& view, int index, bool)
    {
        auto& row = static_cast<Panel&>(view);
        auto& name = static_cast<TextBlock&>(*row.GetChild(1));
        auto& state = static_cast<TextBlock&>(*row.GetChild(3));
        name.Text(std::format(L"条目 #{:03}", index));
        state.Text(index % 4 == 0 ? L"已同步" : L"就绪");
        Fill(row, index % 2 == 0 ? RowEven : RowOdd, 8.0f);
    }

    std::shared_ptr<Control> CreateNodeRow(gui::TreeViewNode& node, int depth, bool selected)
    {
        auto row = Row(6.0f);

        auto arrow = Label(L"", 11.0f, Muted);
        arrow->Width(DimensionValue::Point(14.0f));
        row->AddChild(arrow);
        row->AddChild(Label(L"", 12.5f, TextColor));

        BindNodeRow(*row, node, depth, selected);
        return row;
    }

    void BindNodeRow(Control& view, gui::TreeViewNode& node, int depth, bool)
    {
        auto& row = static_cast<Panel&>(view);
        // 缩进与 TreeView::Indent 保持一致，折叠箭头的命中区域才和这里画的箭头对上
        const auto left = gui::LengthValue::Point(4.0f + static_cast<float>(depth) * 20.0f);
        const auto zero = gui::LengthValue::Point(0.0f);
        const auto right = gui::LengthValue::Point(8.0f);
        row.Padding({ left, zero, right, zero });

        auto& arrow = static_cast<TextBlock&>(*row.GetChild(0));
        auto& text = static_cast<TextBlock&>(*row.GetChild(1));
        arrow.Text(node.HasChildren() ? (node.IsExpanded() ? L"▾" : L"▸") : L"");
        text.Text(node.Text());
    }

    class GalleryDemo
    {
    public:
        explicit GalleryDemo(gui::Window& window)
        {
            Build(*window.RootPanel());
        }

    private:
        /// 一页演示的登记项：导航名 + 一句说明 + 该页的构建函数
        struct PageSpec
        {
            const wchar_t* name;
            const wchar_t* hint;
            void (GalleryDemo::*build)(Panel& body);
        };

        void Build(Panel& root)
        {
            Fill(root, Background);
            root.FlexDirection(FlexDirection::Column);

            //---------------- 顶部标题行 ----------------

            auto header = Row(14.0f);
            header->Height(DimensionValue::Point(56.0f));
            header->Padding(Insets(22.0f, 0.0f));
            header->AddChild(Label(L"CONTROL GALLERY", 20.0f, TextColor, FontWeight::SemiBold));
            header->AddChild(Label(L"点击左侧控件名，右侧只显示该控件的演示", 12.0f, Muted));
            Spacer(*header);
            m_current = Label(L"", 12.5f, Accent, FontWeight::SemiBold);
            header->AddChild(m_current);
            root.AddChild(header);

            //---------------- 主体：左导航 + 右内容 ----------------

            auto body = std::make_shared<Panel>();
            body->FlexDirection(FlexDirection::Row);
            body->FlexGrow(1.0f);
            body->FlexBasis(DimensionValue::Point(0.0f));
            root.AddChild(body);

            // 导航列表放进滚动容器：窗口变矮时导航项仍可滚动到
            auto navList = Column(2.0f);
            navList->Padding(Insets(10.0f, 10.0f));

            auto navScroll = std::make_shared<gui::ScrollView>();
            navScroll->FlexGrow(1.0f);
            navScroll->FlexBasis(DimensionValue::Point(0.0f));
            navScroll->Content(navList);

            auto nav = Column();
            nav->Width(DimensionValue::Point(240.0f));
            Fill(*nav, NavBackground);
            nav->AddChild(navScroll);
            body->AddChild(nav);

            // 右侧内容宿主：任何时候只挂当前页
            auto host = Column();
            host->FlexGrow(1.0f);
            host->FlexBasis(DimensionValue::Point(0.0f));
            Fill(*host, Background);
            body->AddChild(host);
            m_host = host;

            //---------------- 逐页构建演示并生成导航项 ----------------

            const PageSpec pages[] =
            {
                { L"TextBlock", L"不同字号 / 字重 / 颜色的静态文本", &GalleryDemo::BuildTextBlockPage },
                { L"TextBox", L"输入框内容实时回显", &GalleryDemo::BuildTextBoxPage },
                { L"Button", L"普通态 / 强调态（Accent）/ 带 ToolTip", &GalleryDemo::BuildButtonPage },
                { L"CheckBox", L"带文字的复选开关", &GalleryDemo::BuildCheckBoxPage },
                { L"RadioButton", L"同组互斥的单选项", &GalleryDemo::BuildRadioButtonPage },
                { L"Switch", L"开关，切换后回显 IsChecked", &GalleryDemo::BuildSwitchPage },
                { L"Slider", L"拖动滑条后实时回显当前值", &GalleryDemo::BuildSliderPage },
                { L"Stepper", L"点击加减按钮按步长改数值", &GalleryDemo::BuildStepperPage },
                { L"VirtualListView", L"200 行虚拟化列表，行视图按 create / bind 复用",
                    &GalleryDemo::BuildListPage },
                { L"TreeView", L"TreeViewNode 造的两层树，点箭头或双击节点展开",
                    &GalleryDemo::BuildTreePage },
                { L"TabView", L"每个标签各自挂一份内容，切换时只挂当前标签",
                    &GalleryDemo::BuildTabsPage },
                { L"CalendarView", L"月历视图，选中日期后回显", &GalleryDemo::BuildCalendarPage },
                { L"DatePicker", L"下拉日历选择日期", &GalleryDemo::BuildDatePickerPage },
                { L"TimePicker", L"下拉时间轮选择时间", &GalleryDemo::BuildTimePickerPage },
                { L"ColorPicker", L"色域 + 色相 + 透明度滑条，拖动时回显 ARGB",
                    &GalleryDemo::BuildColorPage },
                { L"Clock", L"挂到窗口后自建定时器按本地时间刷新", &GalleryDemo::BuildClockPage },
                { L"SplitContainer", L"拖动中间分隔条调整两栏宽度", &GalleryDemo::BuildSplitPage },
            };

            for (const auto& spec : pages)
            {
                // 页面骨架：控件名标题 + 一句说明 + 演示卡片
                auto page = Column(12.0f);
                page->Padding(Insets(24.0f, 20.0f));
                page->AddChild(Label(spec.name, 18.0f, TextColor, FontWeight::SemiBold));
                page->AddChild(Label(spec.hint, 12.0f, Muted));

                auto card = Column(10.0f);
                card->Padding(Insets(18.0f, 16.0f));
                Fill(*card, CardBackground, 12.0f, Stroke);
                (this->*(spec.build))(*card);
                page->AddChild(card);

                const auto index = m_pages.size();
                m_pages.push_back(page);
                m_names.push_back(spec.name);

                auto item = std::make_shared<NavItem>(spec.name);
                item->Clicked([this, index] { Select(index); });
                navList->AddChild(item);
                m_items.push_back(item);
            }

            Select(0);
        }

        /// 切换到第 index 页：导航选中态 + 内容宿主只挂这一页
        void Select(std::size_t index)
        {
            if (index >= m_pages.size())
            {
                return;
            }

            for (std::size_t i = 0; i < m_items.size(); ++i)
            {
                m_items[i]->Selected(i == index);
            }
            m_current->Text(L"当前：" + m_names[index]);

            // ScrollView 离树后不会自动解除与内容的 Yoga 父子关系，
            // 先把缓存页摘下来，才能重新挂到新的滚动容器里
            if (m_pageScroll)
            {
                m_pageScroll->Content(nullptr);
            }
            m_host->ClearChildren();

            auto scroll = std::make_shared<gui::ScrollView>();
            scroll->FlexGrow(1.0f);
            scroll->FlexBasis(DimensionValue::Point(0.0f));
            scroll->Content(m_pages[index]);
            m_host->AddChild(scroll);
            m_pageScroll = scroll;
        }

        //---------------- TextBlock ----------------

        void BuildTextBlockPage(Panel& body)
        {
            auto sizes = Line(30.0f, 18.0f);
            sizes->AddChild(Label(L"标题 20", 20.0f, TextColor, FontWeight::SemiBold));
            sizes->AddChild(Label(L"正文 14", 14.0f, TextColor));
            sizes->AddChild(Label(L"次要 11.5", 11.5f, Muted));
            sizes->AddChild(Label(L"强调 13", 13.0f, Accent, FontWeight::SemiBold));
            body.AddChild(sizes);
        }

        //---------------- TextBox ----------------

        void BuildTextBoxPage(Panel& body)
        {
            auto line = Line(40.0f, 14.0f);
            m_input = std::make_shared<gui::TextBox>();
            m_input->Width(DimensionValue::Point(360.0f));
            m_input->Height(DimensionValue::Point(38.0f));
            m_input->FontSize(13.0f);
            m_input->Foreground(TextColor);
            m_input->PlaceholderColor(Muted);
            m_input->FocusUnderlineColor(Accent);
            m_input->Placeholder(L"在这里输入文字，右侧实时回显");
            InputSkin(*m_input);
            m_input->TextChanged([this]
            {
                const auto& text = m_input->Text();
                m_textEcho->Text(text.empty() ? L"（等待输入）" : text);
            });
            line->AddChild(m_input);

            m_textEcho = Label(L"（等待输入）", 12.5f, Muted);
            line->AddChild(m_textEcho);
            body.AddChild(line);
        }

        //---------------- Button ----------------

        void BuildButtonPage(Panel& body)
        {
            auto line = Line(38.0f);
            auto plain = Action(L"普通按钮", 116.0f);
            plain->Click([this] { m_clickEcho->Text(L"点击：普通按钮"); });
            // 右键菜单：附加属性，菜单项里的 invoke 为空即表示禁用项；
            // children 非空即联级子菜单（父行右侧出现箭头，悬停展开）
            gui::ContextMenu::Set(*plain, {
                { .text = L"复制", .children = {
                    { .text = L"纯文本",
                      .invoke = [this] { m_clickEcho->Text(L"右键菜单：复制 / 纯文本"); } },
                    { .text = L"富文本",
                      .invoke = [this] { m_clickEcho->Text(L"右键菜单：复制 / 富文本"); } },
                } },
                { .text = L"粘贴", .shortcut = L"Ctrl+V",
                  .invoke = [this] { m_clickEcho->Text(L"右键菜单：粘贴"); } },
                { .separator = true },
                { .text = L"排序", .children = {
                    { .text = L"按名称",
                      .invoke = [this] { m_clickEcho->Text(L"右键菜单：排序 / 按名称"); } },
                    { .text = L"按日期",
                      .invoke = [this] { m_clickEcho->Text(L"右键菜单：排序 / 按日期"); } },
                } },
                { .text = L"删除", .shortcut = L"Del" },
            });
            line->AddChild(plain);

            auto accent = AccentAction(L"强调按钮", 116.0f);
            accent->Click([this] { m_clickEcho->Text(L"点击：强调按钮"); });
            line->AddChild(accent);

            auto tipped = Action(L"悬停看提示", 132.0f);
            gui::ToolTip::Set(*tipped, L"ToolTip 是附加属性：悬停 500ms 后在指针下方显示");
            tipped->Click([this] { m_clickEcho->Text(L"点击：带 ToolTip 的按钮"); });
            line->AddChild(tipped);

            auto disabled = Action(L"禁用按钮", 116.0f);
            disabled->IsEnabled(false);
            line->AddChild(disabled);
            body.AddChild(line);

            auto echo = Line(20.0f, 0.0f);
            m_clickEcho = Label(L"尚未点击任何按钮", 11.5f, Muted);
            echo->AddChild(m_clickEcho);
            body.AddChild(echo);
        }

        //---------------- CheckBox ----------------

        void BuildCheckBoxPage(Panel& body)
        {
            auto line = Line(34.0f, 22.0f);

            // 不设尺寸 / 字号 / 前景色：直接看库的默认外观（方块 20 / 字号 14 / 行高 32）
            auto check = std::make_shared<gui::CheckBox>();
            check->Text(L"网格吸附");
            check->IsChecked(true);
            line->AddChild(check);

            auto unchecked = std::make_shared<gui::CheckBox>();
            unchecked->Text(L"显示标尺");
            line->AddChild(unchecked);

            auto disabled = std::make_shared<gui::CheckBox>();
            disabled->Text(L"禁用（已选中）");
            disabled->IsChecked(true);
            disabled->IsEnabled(false);
            line->AddChild(disabled);

            body.AddChild(line);
        }

        //---------------- RadioButton ----------------

        void BuildRadioButtonPage(Panel& body)
        {
            auto line = Line(34.0f, 22.0f);

            // 不设尺寸 / 字号 / 前景色：直接看库的默认外观（外圈 20 / 字号 14 / 行高 32）
            auto compact = std::make_shared<gui::RadioButton>();
            compact->Text(L"紧凑");
            compact->GroupName(L"density");
            compact->IsChecked(true);
            line->AddChild(compact);

            auto loose = std::make_shared<gui::RadioButton>();
            loose->Text(L"宽松");
            loose->GroupName(L"density");
            line->AddChild(loose);

            auto disabled = std::make_shared<gui::RadioButton>();
            disabled->Text(L"禁用（已选中）");
            disabled->GroupName(L"density-disabled");
            disabled->IsChecked(true);
            disabled->IsEnabled(false);
            line->AddChild(disabled);

            body.AddChild(line);
        }

        //---------------- Switch ----------------

        void BuildSwitchPage(Panel& body)
        {
            auto line = Line(34.0f, 22.0f);

            // 不设尺寸 / 前景色：直接看库的默认外观（轨道 40×20 / 字号 14 / 行高 32）
            auto toggle = std::make_shared<gui::Switch>();
            toggle->Text(L"实时预览");
            toggle->IsChecked(true);
            toggle->CheckedChanged([this](bool checked)
            {
                m_switchEcho->Text(std::format(L"Switch.IsChecked = {}", checked ? L"true" : L"false"));
            });
            line->AddChild(toggle);

            auto off = std::make_shared<gui::Switch>();
            off->Text(L"关闭态");
            line->AddChild(off);

            auto disabled = std::make_shared<gui::Switch>();
            disabled->Text(L"禁用（开启）");
            disabled->IsChecked(true);
            disabled->IsEnabled(false);
            line->AddChild(disabled);
            body.AddChild(line);

            auto echo = Line(20.0f, 0.0f);
            m_switchEcho = Label(L"Switch.IsChecked = true", 11.5f, Muted);
            echo->AddChild(m_switchEcho);
            body.AddChild(echo);
        }

        //---------------- Slider ----------------

        void BuildSliderPage(Panel& body)
        {
            auto sliderRow = Line(36.0f);
            sliderRow->AddChild(Label(L"音量", 12.5f, TextColor));
            auto slider = std::make_shared<gui::Slider>();
            slider->Minimum(0.0);
            slider->Maximum(100.0);
            slider->StepFrequency(1.0);
            slider->Value(64.0);
            slider->Width(DimensionValue::Point(320.0f));
            slider->ValueChanged([this](double value)
            {
                m_sliderEcho->Text(std::format(L"{:.0f}", value));
            });
            sliderRow->AddChild(slider);

            m_sliderEcho = Label(L"64", 12.5f, Accent, FontWeight::SemiBold);
            m_sliderEcho->Width(DimensionValue::Point(48.0f));
            sliderRow->AddChild(m_sliderEcho);

            auto disabled = std::make_shared<gui::Slider>();
            disabled->Value(30.0);
            disabled->Width(DimensionValue::Point(160.0f));
            disabled->IsEnabled(false);
            sliderRow->AddChild(disabled);
            body.AddChild(sliderRow);
        }

        //---------------- Stepper ----------------

        void BuildStepperPage(Panel& body)
        {
            auto stepperRow = Line(36.0f);
            stepperRow->AddChild(Label(L"数量", 12.5f, TextColor));
            auto stepper = std::make_shared<gui::Stepper>();
            stepper->Minimum(0.0);
            stepper->Maximum(20.0);
            stepper->Step(1.0);
            stepper->Value(3.0);
            stepper->Width(DimensionValue::Point(150.0f));
            stepper->ValueChanged([this](double value)
            {
                m_stepperEcho->Text(std::format(L"{:.0f}", value));
            });
            stepperRow->AddChild(stepper);

            m_stepperEcho = Label(L"3", 12.5f, Accent, FontWeight::SemiBold);
            m_stepperEcho->Width(DimensionValue::Point(48.0f));
            stepperRow->AddChild(m_stepperEcho);

            auto disabled = std::make_shared<gui::Stepper>();
            disabled->Value(5.0);
            disabled->Width(DimensionValue::Point(120.0f));
            disabled->IsEnabled(false);
            stepperRow->AddChild(disabled);
            body.AddChild(stepperRow);
        }

        //---------------- VirtualListView ----------------

        void BuildListPage(Panel& body)
        {
            auto list = std::make_shared<gui::VirtualListView>();
            list->Height(DimensionValue::Point(224.0f));
            list->RowHeight(32.0f);
            list->Padding(Insets(6.0f, 4.0f));
            list->ClipToBounds(true);
            Fill(*list, ControlFill, 10.0f, Stroke);
            list->ItemCount([] { return 200; });
            list->RenderItem(CreateListRow, BindListRow);
            list->SelectionChanged([this](int index)
            {
                m_listEcho->Text(index >= 0
                    ? std::format(L"当前选中第 {} 行", index)
                    : L"当前没有选中行");
            });
            body.AddChild(list);

            auto echo = Line(20.0f, 0.0f);
            m_listEcho = Label(L"当前没有选中行", 11.5f, Muted);
            echo->AddChild(m_listEcho);
            body.AddChild(echo);
        }

        //---------------- TreeView ----------------

        void BuildTreePage(Panel& body)
        {
            auto docs = gui::TreeViewNode::Create(L"文档");
            docs->AddChildren(
                gui::TreeViewNode::Create(L"入门指南"),
                gui::TreeViewNode::Create(L"控件参考"),
                gui::TreeViewNode::Create(L"更新日志"));
            docs->IsExpanded(true);

            auto samples = gui::TreeViewNode::Create(L"示例");
            samples->AddChildren(
                gui::TreeViewNode::Create(L"Hadal"),
                gui::TreeViewNode::Create(L"Resize"),
                gui::TreeViewNode::Create(L"MusicPlayer"));

            auto tree = std::make_shared<gui::TreeView>();
            tree->Height(DimensionValue::Point(208.0f));
            tree->RowHeight(30.0f);
            tree->Indent(20.0f);
            tree->Padding(Insets(6.0f, 4.0f));
            tree->ClipToBounds(true);
            Fill(*tree, ControlFill, 10.0f, Stroke);
            tree->RenderNode(CreateNodeRow, BindNodeRow);
            tree->SetRoots({ docs, samples });
            tree->SelectionChanged([this](gui::TreeViewNode* node)
            {
                m_treeEcho->Text(node
                    ? std::format(L"选中节点：{}", node->Text())
                    : L"当前没有选中节点");
            });
            body.AddChild(tree);

            auto echo = Line(20.0f, 0.0f);
            m_treeEcho = Label(L"当前没有选中节点", 11.5f, Muted);
            echo->AddChild(m_treeEcho);
            body.AddChild(echo);
        }

        //---------------- TabView ----------------

        void BuildTabsPage(Panel& body)
        {
            auto overview = Column(10.0f);
            overview->Padding(Insets(14.0f, 10.0f));
            overview->AddChild(Label(L"TabView 只把当前标签的内容挂进控件树。", 12.0f));
            auto defaultButton = std::make_shared<Button>();
            defaultButton->Text(L"库默认按钮外观");
            defaultButton->FontSize(12.5f);
            defaultButton->Width(DimensionValue::Point(156.0f));
            defaultButton->Height(DimensionValue::Point(32.0f));
            overview->AddChild(defaultButton);

            auto settings = Column(8.0f);
            settings->Padding(Insets(14.0f, 10.0f));
            auto detail = std::make_shared<gui::Stepper>();
            detail->Minimum(1.0);
            detail->Maximum(12.0);
            detail->Step(1.0);
            detail->Value(4.0);
            detail->Width(DimensionValue::Point(140.0f));
            detail->Height(DimensionValue::Point(30.0f));
            settings->AddChild(detail);
            settings->AddChild(Label(L"标签内容可以是任意控件组合。", 11.5f, Muted));

            auto about = Column(8.0f);
            about->Padding(Insets(14.0f, 10.0f));
            about->AddChild(Label(L"Gallery  |  Control Showcase", 13.0f, TextColor, FontWeight::SemiBold));
            about->AddChild(Label(L"集中演示 my_gui 现有控件。", 11.5f, Muted));

            auto tabs = std::make_shared<gui::TabView>();
            tabs->Height(DimensionValue::Point(180.0f));
            tabs->AddItem(L"概览", overview);
            tabs->AddItem(L"参数", settings);
            tabs->AddItem(L"关于", about);
            tabs->SelectedIndex(0);
            body.AddChild(tabs);
        }

        //---------------- CalendarView ----------------

        void BuildCalendarPage(Panel& body)
        {
            auto line = Line(320.0f, 18.0f);

            auto calendar = std::make_shared<gui::CalendarView>();
            calendar->Width(DimensionValue::Point(296.0f));
            calendar->Height(DimensionValue::Point(320.0f));
            calendar->SelectedDate(gui::Date::Today());
            calendar->SelectedDateChanged([this](std::optional<gui::Date> value)
            {
                SetDateEcho(m_calendarEcho, value);
            });
            line->AddChild(calendar);

            auto side = Column(14.0f);
            side->Width(DimensionValue::Point(300.0f));
            side->AlignSelf(FlexAlign::Center);

            m_calendarEcho = Label(L"选中日期：" + gui::Date::Today().ToString(), 11.5f);
            side->AddChild(m_calendarEcho);

            line->AddChild(side);
            body.AddChild(line);
        }

        //---------------- DatePicker ----------------

        void BuildDatePickerPage(Panel& body)
        {
            auto line = Line(38.0f, 18.0f);

            auto datePicker = std::make_shared<gui::DatePicker>();
            datePicker->Width(DimensionValue::Point(300.0f));
            datePicker->Height(DimensionValue::Point(38.0f));
            datePicker->PlaceholderText(L"选择日期");
            datePicker->Date(gui::Date::Today());
            datePicker->DateChanged([this](std::optional<gui::Date> value)
            {
                SetDateEcho(m_dateEcho, value);
            });
            line->AddChild(datePicker);

            m_dateEcho = Label(L"选中日期：" + gui::Date::Today().ToString(), 11.5f);
            line->AddChild(m_dateEcho);

            body.AddChild(line);
        }

        //---------------- TimePicker ----------------

        void BuildTimePickerPage(Panel& body)
        {
            auto line = Line(38.0f, 18.0f);

            auto timePicker = std::make_shared<gui::TimePicker>();
            timePicker->Width(DimensionValue::Point(300.0f));
            timePicker->Height(DimensionValue::Point(38.0f));
            timePicker->PlaceholderText(L"选择时间");
            timePicker->Time(gui::TimeOfDay{ 9, 30 });
            timePicker->TimeChanged([this](std::optional<gui::TimeOfDay> value)
            {
                m_timeEcho->Text(value
                    ? std::format(L"选中时间：{}", value->ToString())
                    : L"选中时间：无");
            });
            line->AddChild(timePicker);

            m_timeEcho = Label(L"选中时间：09:30", 11.5f);
            line->AddChild(m_timeEcho);

            body.AddChild(line);
        }

        void SetDateEcho(const std::shared_ptr<TextBlock>& target, const std::optional<gui::Date>& value)
        {
            target->Text(value
                ? std::format(L"选中日期：{}", value->ToString())
                : L"选中日期：无");
        }

        //---------------- ColorPicker ----------------

        void BuildColorPage(Panel& body)
        {
            auto line = Line(160.0f, 20.0f);

            auto picker = std::make_shared<gui::ColorPicker>();
            picker->Width(DimensionValue::Point(208.0f));
            picker->Height(DimensionValue::Point(160.0f));
            picker->Color(Accent);
            picker->ColorChanged([this](gui::Color color)
            {
                Fill(*m_swatch, color, 10.0f, Stroke);
                m_colorEcho->Text(gui::Colors::ToHex(color));
            });
            line->AddChild(picker);

            m_swatch = std::make_shared<Panel>();
            m_swatch->Width(DimensionValue::Point(56.0f));
            m_swatch->Height(DimensionValue::Point(56.0f));
            m_swatch->AlignSelf(FlexAlign::Center);
            m_swatch->IsHitTestVisible(false);
            Fill(*m_swatch, Accent, 10.0f, Stroke);
            line->AddChild(m_swatch);

            m_colorEcho = Label(gui::Colors::ToHex(Accent), 12.5f, TextColor);
            m_colorEcho->AlignSelf(FlexAlign::Center);
            line->AddChild(m_colorEcho);

            body.AddChild(line);
        }

        //---------------- Clock ----------------

        void BuildClockPage(Panel& body)
        {
            auto line = Line(150.0f, 20.0f);

            auto clock = std::make_shared<gui::Clock>();
            clock->Width(DimensionValue::Point(150.0f));
            clock->Height(DimensionValue::Point(150.0f));
            clock->DialColor(CardBackground);
            clock->TickColor(ClockTick);
            clock->HandColor(TextColor);
            clock->SecondHandColor(Accent);
            line->AddChild(clock);

            auto note = Column(6.0f);
            note->AlignSelf(FlexAlign::Center);
            note->AddChild(Label(L"Clock 按本地时间刷新", 12.5f, TextColor, FontWeight::SemiBold));
            note->AddChild(Label(L"默认 200ms 一次的定时器由控件自建，无需外部驱动。", 11.5f, Muted));
            line->AddChild(note);

            body.AddChild(line);
        }

        //---------------- SplitContainer ----------------

        void BuildSplitPage(Panel& body)
        {
            auto pane1 = Column(6.0f);
            pane1->Padding(Insets(14.0f, 12.0f));
            Fill(*pane1, SubtleFill, 8.0f, Stroke);
            pane1->AddChild(Label(L"左栏", 12.5f, TextColor, FontWeight::SemiBold));
            pane1->AddChild(Label(L"宽度由 SplitOffset 决定", 11.5f, Muted));

            auto pane2 = Column(6.0f);
            pane2->Padding(Insets(14.0f, 12.0f));
            Fill(*pane2, SubtleFill, 8.0f, Stroke);
            pane2->AddChild(Label(L"右栏", 12.5f, TextColor, FontWeight::SemiBold));
            pane2->AddChild(Label(L"自动填满剩余空间，拖动分隔条可调整", 11.5f, Muted));

            auto split = std::make_shared<gui::SplitContainer>();
            split->Height(DimensionValue::Point(180.0f));
            split->Orientation(gui::Orientation::Horizontal);
            split->SplitOffset(300.0f);
            split->SplitterWidth(4.0f);
            split->MinPane1Length(140.0f);
            split->MinPane2Length(140.0f);
            split->Pane1(pane1);
            split->Pane2(pane2);
            body.AddChild(split);
        }

        //---------------- 布局与页面状态 ----------------

        std::shared_ptr<Panel> m_host;                 ///< 右侧内容宿主
        std::shared_ptr<gui::ScrollView> m_pageScroll; ///< 当前页所在的滚动容器
        std::shared_ptr<TextBlock> m_current;          ///< 标题行右侧的当前控件名
        std::vector<std::shared_ptr<NavItem>> m_items;
        std::vector<std::shared_ptr<Panel>> m_pages;   ///< 各控件的演示页（首次构建后缓存）
        std::vector<std::wstring> m_names;

        //---------------- 演示页里的回显控件 ----------------

        std::shared_ptr<gui::TextBox> m_input;
        std::shared_ptr<Panel> m_swatch;
        std::shared_ptr<TextBlock> m_textEcho;
        std::shared_ptr<TextBlock> m_clickEcho;
        std::shared_ptr<TextBlock> m_switchEcho;
        std::shared_ptr<TextBlock> m_sliderEcho;
        std::shared_ptr<TextBlock> m_stepperEcho;
        std::shared_ptr<TextBlock> m_listEcho;
        std::shared_ptr<TextBlock> m_treeEcho;
        std::shared_ptr<TextBlock> m_calendarEcho;
        std::shared_ptr<TextBlock> m_dateEcho;
        std::shared_ptr<TextBlock> m_timeEcho;
        std::shared_ptr<TextBlock> m_colorEcho;
    };
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show)
{
    gui::App::Init();

    gui::Window window(L"Gallery  |  Control Showcase");
    if (!window.IsValid())
    {
        return 1;
    }

    // 浅色标题栏：关掉沉浸式深色模式，标题栏底色与页面同色，文字自然回落到深色
    const BOOL dark = FALSE;
    const COLORREF caption = RGB(243, 243, 243);
    const COLORREF border = RGB(229, 229, 229);
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    ::DwmSetWindowAttribute(window.Handle(), DWMWA_BORDER_COLOR, &border, sizeof(border));

    window.SetMinSize(760.0f, 520.0f);
    window.SetSize(1180.0f, 780.0f);

    GalleryDemo demo(window);
    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
