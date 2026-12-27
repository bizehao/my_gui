//====================================================================
//  控件总览示例：仿 WinUI 3 Gallery 的左右两栏布局，逐一演示现有控件。
//
//  界面结构（全部由根面板撑满客户区）：
//    * 顶部标题行：CONTROL GALLERY + 说明，右侧是当前选中控件名与明暗切换按钮
//    * 主体一行：
//        - 左侧导航（固定 240 DIP）：每个控件一个导航项，整行可点击
//        - 右侧内容区（FlexGrow(1)）：只挂当前选中控件的演示页
//  演示页在首次构建后缓存，切换时重新挂到内容宿主的滚动容器里，
//  这样切换只做重新挂载，不重复构建控件。
//
//  配色：本示例不自带调色板，全部颜色都在构建时从 gui::fluent:: 的主题令牌现读
//  （令牌的浅色 / 深色两套取值见 res/Theme/Fluent.xml），控件内部同样按主题自绘，
//  因此深浅两套配色都能成立。颜色是构建期快照，切换明暗必须整体重建界面：
//  标题行右侧按钮调用 gui::theme::SetDark，随后的 ThemeResources::ThemeChanged
//  （含 Theme.xml 热重载引起的变化）触发重建，并恢复之前选中的导航页。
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
#include <gui/Theme/ThemeResources.h>
#include <gui/Util/Colors.h>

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

    //---------------- 主题令牌 ----------------
    // 语义色 → Fluent 颜色令牌。全部写成函数：令牌本身是运行期可变变量，
    // 构建时读到的就是当前主题的值，所以页面里不会再出现任何裸色值。

    namespace tok
    {
        inline gui::Color Page() { return gui::fluent::SolidBackgroundFillColorBase; }        ///< 页面 / 内容区底色
        inline gui::Color Nav() { return gui::fluent::LayerFillColorAlt; }                   ///< 左侧导航底色
        inline gui::Color Card() { return gui::fluent::CardBackgroundFillColorDefault; }     ///< 卡片底
        inline gui::Color CardStroke() { return gui::fluent::CardStrokeColorDefault; }       ///< 卡片描边
        inline gui::Color Text() { return gui::fluent::TextFillColorPrimary; }               ///< 主文字
        inline gui::Color TextFaint() { return gui::fluent::TextFillColorSecondary; }        ///< 次要文字
        inline gui::Color TextOff() { return gui::fluent::TextFillColorDisabled; }           ///< 禁用文字
        inline gui::Color Accent() { return gui::fluent::AccentFillColorDefault; }           ///< 强调填充
        inline gui::Color AccentText() { return gui::fluent::AccentTextFillColorPrimary; }   ///< 强调文字
        inline gui::Color Hover() { return gui::fluent::SubtleFillColorSecondary; }          ///< 悬停 / 交替行
        inline gui::Color Pressed() { return gui::fluent::SubtleFillColorTertiary; }         ///< 按下 / 次级填充
        inline gui::Color Field() { return gui::fluent::ControlFillColorDefault; }           ///< 输入类控件底色
        inline gui::Color FieldHover() { return gui::fluent::ControlFillColorSecondary; }    ///< 输入类控件悬停
        inline gui::Color FieldStroke() { return gui::fluent::ControlStrokeColorDefault; }   ///< 输入类控件描边
        inline gui::Color FieldStrokeOver() { return gui::fluent::ControlStrokeColorSecondary; } ///< 输入类控件悬停描边
        inline gui::Color Clear() { return gui::fluent::Transparent; }                        ///< 透明
    }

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
        gui::Color border = gui::fluent::Transparent)
    {
        control.Background(gui::PseudoClass::None, background);
        control.BorderColor(gui::PseudoClass::None, border);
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
        gui::Color color = tok::Text(), FontWeight weight = FontWeight::Normal)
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

    /// 普通按钮：直接用库的默认外观（跟随主题的 Fluent 四态样式）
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

    /// 输入框外观：跟随主题的控件填充 + 细描边，与卡片区分开又保持同色系
    void InputSkin(Control& control)
    {
        control.Background(gui::PseudoClass::None, tok::Field());
        control.BorderColor(gui::PseudoClass::None, tok::FieldStroke());
        control.Background(gui::PseudoClass::PointerOver, tok::FieldHover());
        control.BorderColor(gui::PseudoClass::PointerOver, tok::FieldStrokeOver());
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
    /// 结构是「左侧 3px 强调条 + 文字」：强调条在未选中时保持占位但不着色，
    /// 这样选中 / 未选中的文字不会横向跳动。
    class NavItem final : public Panel
    {
    public:
        explicit NavItem(const std::wstring& title)
        {
            FlexDirection(FlexDirection::Row);
            AlignItems(FlexAlign::Center);
            ColumnGap(10.0f);
            Height(DimensionValue::Point(36.0f));
            CornerRadius(6.0f);
            Padding(Insets(0.0f, 0.0f, 10.0f, 0.0f));

            m_bar = std::make_shared<Panel>();
            m_bar->Width(DimensionValue::Point(3.0f));
            m_bar->Height(DimensionValue::Point(16.0f));
            m_bar->IsHitTestVisible(false);
            AddChild(m_bar);

            // 文字不参与命中：点击一律落到本行，避免点在文字上时收不到事件
            m_label = std::make_shared<TextBlock>();
            m_label->Text(title);
            m_label->FontSize(13.0f);
            m_label->IsHitTestVisible(false);
            AddChild(m_label);

            ApplyLook();
        }

        /// 选中态：浅淡填充 + 强调色文字 + 左侧强调条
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
        /// 按选中态重设四态样式、文字色与左侧强调条
        void ApplyLook()
        {
            Background(gui::PseudoClass::None, m_selected ? tok::Hover() : tok::Clear());
            Background(gui::PseudoClass::PointerOver, m_selected ? tok::Pressed() : tok::Hover());
            Background(gui::PseudoClass::Pressed, tok::Pressed());

            m_label->Foreground(m_selected ? tok::AccentText() : tok::TextFaint());
            m_label->FontWeight(m_selected ? FontWeight::SemiBold : FontWeight::Normal);
            Fill(*m_bar, m_selected ? tok::Accent() : tok::Clear(), 2.0f);
        }

        std::shared_ptr<Panel> m_bar;      ///< 左侧 3px 强调条
        std::shared_ptr<TextBlock> m_label; ///< 控件名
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
        Fill(*dot, tok::Accent(), 3.0f);
        dot->IsHitTestVisible(false);
        row->AddChild(dot);

        row->AddChild(Label(L"", 12.5f, tok::Text(), FontWeight::SemiBold));
        Spacer(*row);
        row->AddChild(Label(L"", 11.5f, tok::TextFaint()));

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
        // 交替行：奇数行叠一层 SubtleFillColorSecondary，深浅主题下都比底色亮一档
        Fill(row, index % 2 == 0 ? tok::Hover() : tok::Clear(), 8.0f);
    }

    std::shared_ptr<Control> CreateNodeRow(gui::TreeViewNode& node, int depth, bool selected)
    {
        auto row = Row(6.0f);

        auto arrow = Label(L"", 11.0f, tok::TextFaint());
        arrow->Width(DimensionValue::Point(14.0f));
        row->AddChild(arrow);
        row->AddChild(Label(L"", 12.5f, tok::Text()));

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
            : m_window(window), m_alive(std::make_shared<int>(0))
        {
            // 主题变化（含 Fluent.xml 热重载）→ 请求重建整页
            m_themeToken = gui::ThemeResources::Instance().ThemeChanged(
                [this](const std::wstring&) { RequestRebuild(); });
            // 窗口销毁时先注销订阅，避免重建回调访问已失效的窗口
            m_destroyedToken = m_window.Destroyed([this] { Detach(); });

            Build(*m_window.RootPanel(), 0);
        }

        ~GalleryDemo()
        {
            Detach();
        }

    private:
        /// 一页演示的登记项：导航名 + 一句说明 + 该页的构建函数
        struct PageSpec
        {
            const wchar_t* name;
            const wchar_t* hint;
            void (GalleryDemo::*build)(Panel& body);
        };

        /// 构建整页。selected 为构建完成后要切到的导航项下标。
        void Build(Panel& root, std::size_t selected)
        {
            Fill(root, tok::Page());
            root.FlexDirection(FlexDirection::Column);

            //---------------- 顶部标题行 ----------------

            auto header = Row(14.0f);
            header->Height(DimensionValue::Point(56.0f));
            header->Padding(Insets(22.0f, 0.0f));
            header->AddChild(Label(L"CONTROL GALLERY", 20.0f, tok::Text(), FontWeight::SemiBold));
            header->AddChild(Label(L"点击左侧控件名，右侧只显示该控件的演示", 12.0f, tok::TextFaint()));
            Spacer(*header);
            m_current = Label(L"", 12.5f, tok::AccentText(), FontWeight::SemiBold);
            header->AddChild(m_current);

            // 明暗切换：按钮文字给出的是"点下去会切到哪个主题"
            m_themeButton = Action(gui::theme::IsDark() ? L"浅色" : L"深色", 72.0f);
            gui::ToolTip::Set(*m_themeButton, L"切换浅色 / 深色主题（会重建界面）");
            m_themeButton->Click([] { gui::theme::SetDark(!gui::theme::IsDark()); });
            header->AddChild(m_themeButton);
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
            Fill(*nav, tok::Nav());
            nav->AddChild(navScroll);
            body->AddChild(nav);

            // 右侧内容宿主：任何时候只挂当前页
            auto host = Column();
            host->FlexGrow(1.0f);
            host->FlexBasis(DimensionValue::Point(0.0f));
            Fill(*host, tok::Page());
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
                page->AddChild(Label(spec.name, 18.0f, tok::Text(), FontWeight::SemiBold));
                page->AddChild(Label(spec.hint, 12.0f, tok::TextFaint()));

                auto card = Column(10.0f);
                card->Padding(Insets(18.0f, 16.0f));
                Fill(*card, tok::Card(), 12.0f, tok::CardStroke());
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

            Select(selected < m_pages.size() ? selected : 0);
        }

        /// 切换到第 index 页：导航选中态 + 内容宿主只挂这一页
        void Select(std::size_t index)
        {
            if (index >= m_pages.size())
            {
                return;
            }
            m_selected = index;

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

        //---------------- 主题切换与重建 ----------------

        /// 请求重建：推迟到下一轮消息循环再执行。
        /// 切换主题通常发生在按钮的点击回调里，此时直接重建会把正在派发事件的控件销毁掉。
        void RequestRebuild()
        {
            if (m_rebuildPending || !m_alive)
            {
                return;
            }
            m_rebuildPending = true;

            // 弱引用守卫：界面对象先一步销毁时（窗口关闭）回调直接空跑
            const std::weak_ptr<void> alive = m_alive;
            const bool queued = gui::App::Get().DispatcherQueue().TryEnqueue([this, alive]
            {
                if (alive.expired())
                {
                    return;
                }
                m_rebuildPending = false;
                Rebuild();
            });
            if (!queued)
            {
                m_rebuildPending = false;
            }
        }

        /// 按当前主题整体重建：清空根面板 → 重建标题行 + 导航 + 演示页 → 恢复原选中页
        void Rebuild()
        {
            if (!m_window.IsValid() || m_window.RootPanel() == nullptr)
            {
                return;
            }

            const auto selected = m_selected;
            ForgetTree();
            m_window.RootPanel()->ClearChildren();
            Build(*m_window.RootPanel(), selected);
        }

        /// 作废上一轮构建留下的全部引用。
        /// 旧控件按旧主题上色，缓存起来复用会让页面停在旧配色上，所以一律清掉。
        void ForgetTree()
        {
            if (m_pageScroll)
            {
                m_pageScroll->Content(nullptr);
                m_pageScroll.reset();
            }

            // ContextMenu 的注册表按控件裸指针存放，控件析构时不会自动注销；
            // 演示页是整棵已离树的子树，销毁前逐控件注销，避免表里留下悬空指针
            for (const auto& page : m_pages)
            {
                page->VisitTree([](Control& control) { gui::ContextMenu::Clear(control); });
            }

            m_items.clear();
            m_pages.clear();
            m_names.clear();

            m_host.reset();
            m_current.reset();
            m_themeButton.reset();

            m_input.reset();
            m_swatch.reset();
            m_textEcho.reset();
            m_clickEcho.reset();
            m_switchEcho.reset();
            m_sliderEcho.reset();
            m_stepperEcho.reset();
            m_listEcho.reset();
            m_treeEcho.reset();
            m_calendarEcho.reset();
            m_dateEcho.reset();
            m_timeEcho.reset();
            m_colorEcho.reset();
        }

        /// 注销全部订阅并作废弱引用守卫（窗口销毁与自身析构都走这里，可重复调用）
        void Detach()
        {
            m_alive.reset();
            if (m_themeToken.value != 0)
            {
                gui::ThemeResources::Instance().ThemeChanged(m_themeToken);
                m_themeToken = {};
            }
            if (m_destroyedToken.value != 0)
            {
                m_window.Destroyed(m_destroyedToken);
                m_destroyedToken = {};
            }
        }

        //---------------- TextBlock ----------------

        void BuildTextBlockPage(Panel& body)
        {
            auto sizes = Line(30.0f, 18.0f);
            sizes->AddChild(Label(L"标题 20", 20.0f, tok::Text(), FontWeight::SemiBold));
            sizes->AddChild(Label(L"正文 14", 14.0f, tok::Text()));
            sizes->AddChild(Label(L"次要 11.5", 11.5f, tok::TextFaint()));
            sizes->AddChild(Label(L"禁用 12", 12.0f, tok::TextOff()));
            sizes->AddChild(Label(L"强调 13", 13.0f, tok::AccentText(), FontWeight::SemiBold));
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
            m_input->Foreground(tok::Text());
            m_input->PlaceholderColor(tok::TextFaint());
            m_input->FocusUnderlineColor(tok::Accent());
            m_input->Placeholder(L"在这里输入文字，右侧实时回显");
            InputSkin(*m_input);
            m_input->TextChanged([this]
            {
                const auto& text = m_input->Text();
                m_textEcho->Text(text.empty() ? L"（等待输入）" : text);
            });
            line->AddChild(m_input);

            m_textEcho = Label(L"（等待输入）", 12.5f, tok::TextFaint());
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
            m_clickEcho = Label(L"尚未点击任何按钮", 11.5f, tok::TextFaint());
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
            m_switchEcho = Label(L"Switch.IsChecked = true", 11.5f, tok::TextFaint());
            echo->AddChild(m_switchEcho);
            body.AddChild(echo);
        }

        //---------------- Slider ----------------

        void BuildSliderPage(Panel& body)
        {
            auto sliderRow = Line(36.0f);
            sliderRow->AddChild(Label(L"音量", 12.5f, tok::Text()));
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

            m_sliderEcho = Label(L"64", 12.5f, tok::AccentText(), FontWeight::SemiBold);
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
            stepperRow->AddChild(Label(L"数量", 12.5f, tok::Text()));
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

            m_stepperEcho = Label(L"3", 12.5f, tok::AccentText(), FontWeight::SemiBold);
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
            Fill(*list, tok::Field(), 10.0f, tok::FieldStroke());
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
            m_listEcho = Label(L"当前没有选中行", 11.5f, tok::TextFaint());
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
            Fill(*tree, tok::Field(), 10.0f, tok::FieldStroke());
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
            m_treeEcho = Label(L"当前没有选中节点", 11.5f, tok::TextFaint());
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
            settings->AddChild(Label(L"标签内容可以是任意控件组合。", 11.5f, tok::TextFaint()));

            auto about = Column(8.0f);
            about->Padding(Insets(14.0f, 10.0f));
            about->AddChild(Label(L"Gallery  |  Control Showcase", 13.0f, tok::Text(), FontWeight::SemiBold));
            about->AddChild(Label(L"集中演示 my_gui 现有控件。", 11.5f, tok::TextFaint()));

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

            m_calendarEcho = Label(L"选中日期：" + gui::Date::Today().ToString(), 11.5f, tok::TextFaint());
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

            m_dateEcho = Label(L"选中日期：" + gui::Date::Today().ToString(), 11.5f, tok::TextFaint());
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

            m_timeEcho = Label(L"选中时间：09:30", 11.5f, tok::TextFaint());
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
            picker->Color(tok::Accent());
            picker->ColorChanged([this](gui::Color color)
            {
                // 色块显示的是业务数据（用户选的颜色），不是主题色
                Fill(*m_swatch, color, 10.0f, tok::CardStroke());
                m_colorEcho->Text(gui::Colors::ToHex(color));
            });
            line->AddChild(picker);

            m_swatch = std::make_shared<Panel>();
            m_swatch->Width(DimensionValue::Point(56.0f));
            m_swatch->Height(DimensionValue::Point(56.0f));
            m_swatch->AlignSelf(FlexAlign::Center);
            m_swatch->IsHitTestVisible(false);
            Fill(*m_swatch, tok::Accent(), 10.0f, tok::CardStroke());
            line->AddChild(m_swatch);

            m_colorEcho = Label(gui::Colors::ToHex(tok::Accent()), 12.5f, tok::Text());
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
            // 表盘 / 刻度 / 指针全部取 Clock 自己的主题令牌，深浅主题下都成立
            clock->DialColor(gui::fluent::ClockDialFill);
            clock->TickColor(gui::fluent::ClockTickFill);
            clock->HandColor(gui::fluent::ClockHandFill);
            clock->SecondHandColor(gui::fluent::ClockSecondHandFill);
            line->AddChild(clock);

            auto note = Column(6.0f);
            note->AlignSelf(FlexAlign::Center);
            note->AddChild(Label(L"Clock 按本地时间刷新", 12.5f, tok::Text(), FontWeight::SemiBold));
            note->AddChild(Label(L"默认 200ms 一次的定时器由控件自建，无需外部驱动。", 11.5f, tok::TextFaint()));
            line->AddChild(note);

            body.AddChild(line);
        }

        //---------------- SplitContainer ----------------

        void BuildSplitPage(Panel& body)
        {
            auto pane1 = Column(6.0f);
            pane1->Padding(Insets(14.0f, 12.0f));
            Fill(*pane1, tok::Hover(), 8.0f, tok::CardStroke());
            pane1->AddChild(Label(L"左栏", 12.5f, tok::Text(), FontWeight::SemiBold));
            pane1->AddChild(Label(L"宽度由 SplitOffset 决定", 11.5f, tok::TextFaint()));

            auto pane2 = Column(6.0f);
            pane2->Padding(Insets(14.0f, 12.0f));
            Fill(*pane2, tok::Hover(), 8.0f, tok::CardStroke());
            pane2->AddChild(Label(L"右栏", 12.5f, tok::Text(), FontWeight::SemiBold));
            pane2->AddChild(Label(L"自动填满剩余空间，拖动分隔条可调整", 11.5f, tok::TextFaint()));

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

        //---------------- 窗口、主题与页面状态 ----------------

        gui::Window& m_window;
        std::shared_ptr<int> m_alive;               ///< 弱引用守卫：析构时 reset，排队中的重建任务即失效
        winrt::event_token m_themeToken{};          ///< ThemeResources::ThemeChanged 订阅
        winrt::event_token m_destroyedToken{};      ///< Window::Destroyed 订阅
        bool m_rebuildPending = false;              ///< 已排队一次重建，避免同一帧重复排队
        std::size_t m_selected = 0;                 ///< 当前选中的导航项，重建后按它恢复

        std::shared_ptr<Panel> m_host;                 ///< 右侧内容宿主
        std::shared_ptr<gui::ScrollView> m_pageScroll; ///< 当前页所在的滚动容器
        std::shared_ptr<TextBlock> m_current;          ///< 标题行右侧的当前控件名
        std::shared_ptr<Button> m_themeButton;         ///< 标题行右侧的明暗切换按钮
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

    // 标题栏的明暗与底色由 CompositionHost 按主题维护（含主题热重载），这里不再自行设置
    window.SetMinSize(760.0f, 520.0f);
    window.SetSize(1180.0f, 780.0f);

    GalleryDemo demo(window);
    window.SetCenter();
    window.Show(show);
    return gui::App::Get().Run();
}
