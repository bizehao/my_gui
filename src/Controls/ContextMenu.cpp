#include "gui/Controls/ContextMenu.h"

#include "gui/Controls/Popup.h"
#include "gui/Rendering/D2D.h"
#include "gui/Theme/Fluent.h"
#include "gui/Util/Colors.h"

#include <d2d1.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>

namespace gui
{
    //====================================================================
    // 附加属性侧表
    //====================================================================

    namespace
    {
        /// 控件 -> 右键菜单项。只在 UI 线程访问。
        std::unordered_map<const Control *, std::vector<ContextMenuItem>> &States()
        {
            // 故意泄漏：控件可能在静态析构阶段才销毁，注册表必须比所有控件活得久
            static auto *states = new std::unordered_map<const Control *, std::vector<ContextMenuItem>>();
            return *states;
        }
    } // namespace

    void ContextMenu::Set(Control &control, std::vector<ContextMenuItem> items)
    {
        if (items.empty())
        {
            Clear(control);
            return;
        }
        States()[&control] = std::move(items);
    }

    bool ContextMenu::Has(const Control &control)
    {
        return States().contains(&control);
    }

    void ContextMenu::Clear(Control &control)
    {
        States().erase(&control);
    }

    const std::vector<ContextMenuItem> *ContextMenu::Find(Control &control)
    {
        const auto &states = States();
        for (Control *c = &control; c != nullptr; c = c->Parent())
        {
            const auto it = states.find(c);
            if (it != states.end())
            {
                return &it->second;
            }
        }
        return nullptr;
    }

    void ContextMenu::OnControlDestroyed(Control &control)
    {
        // 控件可能在「已离树」状态下直接销毁（页面缓存、临时控件等）：此时没人会调用 Forget，
        // 侧表会留下悬空键。这里只按自身地址精确移除，不走父链 —— 父指针此刻可能已经失效。
        States().erase(&control);
    }

    void ContextMenu::Forget(Control &control)
    {
        // 被摘下的子树里可能有多条注册（父容器 + 若干子控件）：
        // 按父链（调用点仍有效）逐条清掉，避免侧表留下裸指针
        auto &states = States();
        for (auto it = states.begin(); it != states.end();)
        {
            bool inside = false;
            for (const Control *c = it->first; c != nullptr; c = c->Parent())
            {
                if (c == &control)
                {
                    inside = true;
                    break;
                }
            }
            it = inside ? states.erase(it) : std::next(it);
        }
    }

    //====================================================================
    // 视觉规格（WinUI 3 浅色）
    //====================================================================

    namespace
    {
        /// 联级父行右侧的箭头（占快捷键的位置）
        constexpr const wchar_t *kSubmenuArrow = L"\u25B8";

        /// 单行文本的宽度（DIP），用于按内容测量菜单宽度
        float MeasureTextWidth(const std::wstring &text, float fontSize)
        {
            if (text.empty())
            {
                return 0.0f;
            }
            const auto layout = D2D::MakeTextLayout(text, fontSize);
            if (!layout)
            {
                return 0.0f;
            }
            DWRITE_TEXT_METRICS metrics{};
            layout->GetMetrics(&metrics);
            return std::ceil(metrics.width);
        }
    } // namespace

    //====================================================================
    // 菜单行
    //====================================================================

    namespace
    {
        /// 菜单里的一行：自绘「文字 + 快捷键（或子菜单箭头）」，悬停换底色，
        /// 抬起时在命中范围内触发回调。带子菜单的行不响应点击，只负责在悬停时通知视图展开。
        /// 用 Panel 而不是 Button：菜单项不需要焦点 / 键盘语义，只做指针交互。
        class ContextMenuRow final : public gui::Panel
        {
        public:
            ContextMenuRow(std::wstring text, std::wstring shortcut,
                std::function<void()> invoke, bool hasChildren, std::function<void()> onClose)
                : m_text(std::move(text))
                , m_shortcut(std::move(shortcut))
                , m_invoke(std::move(invoke))
                , m_onClose(std::move(onClose))
                , m_hasChildren(hasChildren)
                // 父行永远是「可悬停」的（箭头高亮），只是点不下
                , m_enabled(m_invoke != nullptr || hasChildren)
            {
                Height(DimensionValue::Point(fluent::ContextMenuRowHeight));
                Padding(gui::LengthThickness{
                    gui::LengthValue::Point(fluent::ContextMenuRowPaddingX), gui::LengthValue::Point(0.0f),
                    gui::LengthValue::Point(fluent::ContextMenuRowPaddingX), gui::LengthValue::Point(0.0f) });

                Background(gui::PseudoClass::None, Colors::Transparent());
                Background(gui::PseudoClass::PointerOver, fluent::ContextMenuRowHoverFill);
            }

            /// 指针进入本行时由视图注入的回调（视图据此开 / 关子菜单）
            void HoverHandler(std::function<void()> handler) { m_onHover = std::move(handler); }

        protected:
            void RenderOverride() override
            {
                const Size content = ContentSize();
                if (content.Width <= 0.0f || content.Height <= 0.0f)
                {
                    return;
                }

                EnsureTextLayouts(content);
                if (!m_textLayout)
                {
                    return;
                }

                D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
                if (!draw)
                {
                    return;
                }

                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
                draw->CreateSolidColorBrush(
                    Colors::ToD2DColor(m_enabled
                        ? fluent::ContextMenuForeground
                        : fluent::ContextMenuForegroundDisabled),
                    textBrush.GetAddressOf());
                draw->DrawTextLayout({ 0.0f, 0.0f }, m_textLayout.Get(), textBrush.Get());

                if (m_shortcutLayout)
                {
                    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> shortcutBrush;
                    // 子菜单箭头用正文色，快捷键提示用次要色
                    draw->CreateSolidColorBrush(
                        Colors::ToD2DColor(m_hasChildren
                            ? fluent::ContextMenuForeground
                            : fluent::ContextMenuShortcutForeground),
                        shortcutBrush.GetAddressOf());
                    draw->DrawTextLayout({ 0.0f, 0.0f }, m_shortcutLayout.Get(), shortcutBrush.Get());
                }
            }

            void OnPointerEntered() override
            {
                if (m_enabled)
                {
                    SetPseudoClass(PseudoClass::PointerOver, true);
                }
                // 无论是否可用都要通知：悬停到叶子行意味着收起上一条子菜单
                if (m_onHover)
                {
                    m_onHover();
                }
            }

            void OnPointerExited() override
            {
                SetPseudoClass(PseudoClass::PointerOver, false);
            }

            void OnPointerReleased(PointerArgs &args) override
            {
                // 父行只负责展开子菜单，点击不做事（也就不会误触发 invoke + 关链）
                if (!m_enabled || m_hasChildren || args.IsCanceled)
                {
                    return;
                }
                // 拖到行外松手不算点击
                const Point local = PointFromRoot(args.PositionInRoot);
                if (local.X < 0.0f || local.Y < 0.0f ||
                    local.X > ActualWidth() || local.Y > ActualHeight())
                {
                    return;
                }

                // 回调里会关掉菜单（连带销毁本行），先把两个反弹拷出来
                auto invoke = m_invoke;
                auto onClose = m_onClose;
                if (invoke)
                {
                    invoke();
                }
                if (onClose)
                {
                    onClose();
                }
            }

        private:
            /// 按内容区尺寸建（或更新）文案布局：文字左对齐、快捷键右对齐、正文垂直居中
            void EnsureTextLayouts(const Size &content)
            {
                if (m_textLayout && m_layoutSize.Width == content.Width && m_layoutSize.Height == content.Height)
                {
                    return;
                }
                m_layoutSize = content;

                auto *format = D2D::Get().GetTextFormat(L"");
                m_textLayout = D2D::MakeTextLayout(m_text, format, content.Width, content.Height);
                if (m_textLayout)
                {
                    m_textLayout->SetFontSize(fluent::ContextMenuFontSize, { 0, INT_MAX });
                    m_textLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    m_textLayout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                    m_textLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                }

                m_shortcutLayout.Reset();
                if (!m_shortcut.empty())
                {
                    m_shortcutLayout = D2D::MakeTextLayout(m_shortcut, format, content.Width, content.Height);
                    if (m_shortcutLayout)
                    {
                        m_shortcutLayout->SetFontSize(fluent::ContextMenuShortcutFontSize, { 0, INT_MAX });
                        m_shortcutLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                        m_shortcutLayout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                        m_shortcutLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                    }
                }
            }

            winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
            Microsoft::WRL::ComPtr<IDWriteTextLayout> m_textLayout;
            Microsoft::WRL::ComPtr<IDWriteTextLayout> m_shortcutLayout;
            Size m_layoutSize{};
            std::wstring m_text;
            std::wstring m_shortcut;
            std::function<void()> m_invoke;
            std::function<void()> m_onClose;
            std::function<void()> m_onHover;
            bool m_hasChildren = false;
            bool m_enabled = false;
        };

        /// 分隔线：1px 细线，上下各留一段间距
        std::shared_ptr<gui::Panel> MakeSeparator()
        {
            auto line = std::make_shared<gui::Panel>();
            line->Height(DimensionValue::Point(fluent::ContextMenuSeparatorThickness));
            line->Margin(gui::DimensionThickness{
                DimensionValue::Point(0.0f), DimensionValue::Point(fluent::ContextMenuSeparatorMarginY),
                DimensionValue::Point(0.0f), DimensionValue::Point(fluent::ContextMenuSeparatorMarginY) });
            line->IsHitTestVisible(false);

            line->Background(gui::PseudoClass::None, fluent::ContextMenuSeparatorColor);
            return line;
        }
    } // namespace

    //====================================================================
    // ContextMenuView
    //====================================================================

    ContextMenuView::ContextMenuView(std::vector<ContextMenuItem> items, std::function<void()> onClose)
        : m_onClose(std::move(onClose))
    {
        FlexDirection(gui::FlexDirection::Column);
        Padding(gui::LengthThickness::All(gui::LengthValue::Point(fluent::ContextMenuPadding)));
        BorderThickness(fluent::ContextMenuBorderThickness);
        CornerRadius(fluent::ContextMenuCornerRadius);
        // 行的悬停底色是矩形，裁剪一下才不会溢出圆角
        ClipToBounds(true);

        gui::ControlStyle style;
        style.normal.Background(fluent::ContextMenuBackground).BorderColor(fluent::ContextMenuBorderColor);
        ApplyTypeDefaultStyle(std::move(style));

        // 宽度：最长一行的「左右内边距 + 文字 + 间距 + 快捷键 / 子菜单箭头」，
        // 再夹进 [最小宽度, 最大宽度]，且默认不小于默认最小宽度，避免只有一两个字时菜单显得过窄
        float rowWidth = 0.0f;
        for (const auto &item : items)
        {
            if (item.separator)
            {
                continue;
            }
            float width = fluent::ContextMenuRowPaddingX * 2.0f +
                MeasureTextWidth(item.text, fluent::ContextMenuFontSize);
            // 父行右侧是箭头（替代快捷键位置）
            const std::wstring_view trailing = item.children.empty()
                ? std::wstring_view(item.shortcut)
                : std::wstring_view(kSubmenuArrow);
            if (!trailing.empty())
            {
                width += fluent::ContextMenuShortcutGap +
                    MeasureTextWidth(std::wstring(trailing), fluent::ContextMenuShortcutFontSize);
            }
            rowWidth = std::max(rowWidth, width);
        }
        const float width = std::clamp(
            std::max(
                rowWidth + fluent::ContextMenuPadding * 2.0f + fluent::ContextMenuBorderThickness * 2.0f,
                fluent::ContextMenuDefaultMinWidth),
            fluent::ContextMenuMinWidth, fluent::ContextMenuMaxWidth);
        Width(DimensionValue::Point(width));

        for (auto &item : items)
        {
            if (item.separator)
            {
                AddChild(MakeSeparator());
                continue;
            }

            std::vector<ContextMenuItem> children = std::move(item.children);
            const bool hasChildren = !children.empty();
            std::wstring trailing = hasChildren ? std::wstring(kSubmenuArrow) : std::move(item.shortcut);
            // 有 children 时 invoke 不生效（以 children 为准）
            std::function<void()> invoke = hasChildren ? nullptr : std::move(item.invoke);

            auto row = std::make_shared<ContextMenuRow>(std::move(item.text), std::move(trailing),
                std::move(invoke), hasChildren, m_onClose);
            // 只捕获裸指针 / 值：行持有这个 lambda，捕获自身 shared_ptr 会形成环
            ContextMenuRow *rowPtr = row.get();
            row->HoverHandler([this, rowPtr, children = std::move(children)]
            {
                OnRowHovered(*rowPtr, children);
            });
            AddChild(row);
        }
    }

    void ContextMenuView::ApplyThemeDefaults()
    {
        // 主题切换：菜单底板底色 / 描边取当前主题值，写入默认值层
        gui::ControlStyle style;
        style.normal.Background(fluent::ContextMenuBackground).BorderColor(fluent::ContextMenuBorderColor);
        ApplyTypeDefaultStyle(std::move(style));
    }

    //====================================================================
    // 子菜单
    //====================================================================

    void ContextMenuView::OnRowHovered(Control &row, const std::vector<ContextMenuItem> &children)
    {
        if (children.empty())
        {
            // 悬停到叶子行：只收起子菜单
            CloseSubmenu();
            return;
        }
        OpenSubmenu(row, children);
    }

    void ContextMenuView::OpenSubmenu(Control &row, const std::vector<ContextMenuItem> &children)
    {
        if (m_submenuPopup && m_submenuPopup->IsOpen() && m_submenuOwner == &row)
        {
            // 同一个父行重复进入（指针在行内抖动）：保持现有子菜单，别反复开关
            return;
        }
        CloseSubmenu();

        auto popup = std::make_shared<Popup>();
        popup->Content(std::make_shared<ContextMenuView>(children, m_onClose));
        popup->Placement(PopupPlacement::Right);
        popup->Offset(0.0f, 0.0f);
        popup->DismissMode(PopupDismissMode::Default);

        // 以父行的右边缘为零宽矩形定位：子菜单贴在该行右侧
        const Point origin = row.PointToRoot(Point{ 0.0f, 0.0f });
        const Rect anchor{
            origin.X + static_cast<float>(row.ActualWidth()),
            origin.Y,
            0.0f,
            static_cast<float>(row.ActualHeight()) };
        if (popup->OpenAt(row, anchor))
        {
            m_submenuPopup = std::move(popup);
            m_submenuOwner = &row;
        }
    }

    void ContextMenuView::CloseSubmenu()
    {
        m_submenuOwner = nullptr;
        // 先移到局部：Close 会摘掉子菜单视图，进而递归关掉它自己的子菜单
        if (auto popup = std::move(m_submenuPopup))
        {
            if (popup->IsOpen())
            {
                popup->Close();
            }
        }
    }

    void ContextMenuView::OnDetached()
    {
        Panel::OnDetached();
        // 整条链被关闭（点叶子项 / 点外部 / 失焦）时，本层打开的子菜单也要跟着关
        CloseSubmenu();
    }
} // namespace gui
