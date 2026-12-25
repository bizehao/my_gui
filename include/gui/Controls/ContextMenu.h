#pragma once

#include "gui/Core/Control.h"
#include "gui/Core/Panel.h"

#include <functional>
#include <string>
#include <vector>

namespace gui
{
    class CompositionHost;
    class Popup;

    /// 右键菜单的一项
    struct ContextMenuItem
    {
        std::wstring text;                      ///< 菜单文字
        std::wstring shortcut;                  ///< 右侧快捷键提示，可为空
        std::function<void()> invoke;           ///< 叶子项点击回调；为空表示禁用项（灰显、不可点）
        bool separator = false;                 ///< true 时忽略其它字段，只画一条分隔线
        std::vector<ContextMenuItem> children;  ///< 非空 = 联级子菜单（此时忽略 invoke）
    };

    /// 控件右键菜单附加属性（侧表实现，与 ToolTip 同一套路，不侵入 Control 布局）。
    ///
    ///   gui::ContextMenu::Set(button, {
    ///       { .text = L"复制", .shortcut = L"Ctrl+C", .invoke = [] { ... } },
    ///       { .separator = true },
    ///       { .text = L"删除", .invoke = [] { ... } },
    ///   });
    ///
    /// 注册后 CompositionHost 在右键按下时命中控件、沿父链找到最近的注册项，
    /// 以点击点打开浮层菜单；这次右键不会再派发给控件。
    ///
    /// 只在 UI 线程使用。
    struct ContextMenu
    {
        static void Set(Control &control, std::vector<ContextMenuItem> items);
        static bool Has(const Control &control);
        static void Clear(Control &control);

        /// 内部接口：由 Control 析构时调用，清掉以裸指针为键的注册。
        /// 控件可能在离树状态下被销毁，那时 OnControlDetached 不会走到。
        static void OnControlDestroyed(Control &control);

    private:
        friend class CompositionHost;

        /// 从命中控件沿父链向上找第一个注册了菜单的控件；没找到返回 nullptr。
        static const std::vector<ContextMenuItem> *Find(Control &control);
        /// 控件（含整棵被摘子树）从树里移除时清掉条目，避免裸指针残留
        static void Forget(Control &control);
    };

    /// 浮层里的菜单视图：白底 / 圆角 / 描边 + 若干行。
    /// 由 CompositionHost 创建，业务代码一般不直接使用。
    ///
    /// 带 children 的行在悬停时由本视图打开一个子菜单 popup（递归复用本类），
    /// 视图摘除时把自己打开的子菜单一并关掉，多级菜单因此能整条链收干净。
    class ContextMenuView final : public Panel
    {
    public:
        /// onClose：点了可用叶子项之后回调（宿主用它关闭根 popup，整条链一起收）
        ContextMenuView(std::vector<ContextMenuItem> items, std::function<void()> onClose);

    protected:
        /// 从浮层里摘下时先关掉子菜单（子菜单视图自己再递归关下一层）
        void OnDetached() override;
        /// 主题切换：菜单底板底色 / 描边取当前主题值
        void ApplyThemeDefaults() override;

    private:
        /// 指针进入某一行：先收起旧子菜单，该行有 children 时再按行矩形打开新的
        void OnRowHovered(Control &row, const std::vector<ContextMenuItem> &children);
        /// 按行矩形在右侧打开子菜单
        void OpenSubmenu(Control &row, const std::vector<ContextMenuItem> &children);
        void CloseSubmenu();

        std::function<void()> m_onClose;                 ///< 根菜单的关闭回调，各层共用
        std::shared_ptr<Popup> m_submenuPopup;           ///< 本视图当前打开的子菜单
        const Control *m_submenuOwner = nullptr;         ///< 子菜单挂在哪个父行下
    };
} // namespace gui
