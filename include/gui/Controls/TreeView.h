#pragma once

#include "gui/Core/Control.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace gui
{
    class TreeView;

    /// 树节点：只描述数据（文本 / 子节点 / 展开状态），不承载视觉对象。
    ///
    /// 与 VirtualListView 的「按索引取项」对应，但因为是树，节点自己持有子节点，
    /// 展开状态也放在节点上——这样外部代码拿到一个节点就能直接 Expand / AddChild，
    /// 而不用记索引。节点由 shared_ptr 管理：TreeView 持有根，父节点持有子节点，
    /// 外部也可以持有引用做后续操作。
    ///
    /// 必须由 shared_ptr 管理（继承 enable_shared_from_this）。
    class TreeViewNode : public std::enable_shared_from_this<TreeViewNode>
    {
    public:
        static std::shared_ptr<TreeViewNode> Create(std::wstring text = L"")
        {
            return std::make_shared<TreeViewNode>(std::move(text));
        }

        TreeViewNode() = default;
        explicit TreeViewNode(std::wstring text) : m_text(std::move(text)) {}

        //==================== 文本 ====================

        const std::wstring &Text() const noexcept { return m_text; }
        void Text(std::wstring value);

        //==================== 展开 / 折叠 ====================

        bool IsExpanded() const noexcept { return m_expanded; }
        void IsExpanded(bool value);
        void ToggleExpanded();

        //==================== 子节点 ====================

        /// 追加一个子节点；返回 *this 便于链式写法
        TreeViewNode &AddChild(std::shared_ptr<TreeViewNode> child);

        /// 批量追加（C++17 折叠表达式）
        template <class... Nodes>
        TreeViewNode &AddChildren(Nodes &&...nodes)
        {
            (AddChild(std::forward<Nodes>(nodes)), ...);
            return *this;
        }

        void RemoveChild(TreeViewNode *child);
        void ClearChildren();
        const std::vector<std::shared_ptr<TreeViewNode>> &Children() const noexcept { return m_children; }
        bool HasChildren() const noexcept { return !m_children.empty(); }

        TreeViewNode *Parent() const noexcept { return m_parent; }
        int Depth() const noexcept;

        //==================== 批量展开 ====================

        void ExpandAll();
        void CollapseAll();

        //==================== 附加上下文 ====================

        void Tag(void *value) noexcept { m_tag = value; }
        void *Tag() const noexcept { return m_tag; }

    private:
        void SetTree(TreeView *tree);
        void NotifyChanged();

        TreeView *m_tree = nullptr;
        TreeViewNode *m_parent = nullptr;
        std::wstring m_text;
        std::vector<std::shared_ptr<TreeViewNode>> m_children;
        bool m_expanded = false;
        void *m_tag = nullptr;

        friend class TreeView;
    };

    /// 树形视图：一个 Control 自绘可见行，仿照 VirtualListView 的虚拟化思路。
    ///
    ///   * 数据侧是 TreeViewNode 树，控件不持有行对象；
    ///   * 绘制时把「当前可见」（所有祖先都展开）的节点扁平化成行，只画视口内的行；
    ///   * 命中测试是 (y + scrollOffset) / rowHeight 的行号算术，再映射回节点；
    ///   * 展开 / 折叠只是节点状态，选择 / 悬停 / 滚动只是指针 / 偏移状态。
    ///
    /// 支持：滚轮、拖动右侧滚动条、点击行选择、点击折叠箭头或双击行切换展开。
    /// 暂不支持：多选、键盘导航、拖放、节点编辑。
    class TreeView : public Control
    {
    public:
        TreeView();
        ~TreeView() override;

        TreeView(const TreeView &) = delete;
        TreeView &operator=(const TreeView &) = delete;

        //==================== 数据 ====================

        /// 设置根节点集合（顶级节点）
        void SetRoots(std::vector<std::shared_ptr<TreeViewNode>> roots);
        void Clear();
        const std::vector<std::shared_ptr<TreeViewNode>> &Roots() const noexcept { return m_roots; }
        /// 节点内容变化后调用（一般不需要，节点自己会通知）
        void Refresh();

        //==================== 指标 ====================

        void RowHeight(float value);
        float RowHeight() const noexcept { return m_rowHeight; }

        /// 每层缩进（DIP），默认 24
        void Indent(float value);
        float Indent() const noexcept { return m_indent; }

        //==================== 选择 ====================

        TreeViewNode *SelectedNode() const noexcept;
        void SelectedNode(TreeViewNode *value);

        winrt::event_token SelectionChanged(winrt::delegate<TreeViewNode *> e);
        void SelectionChanged(winrt::event_token token);

        //==================== 滚动 ====================

        float ScrollOffset() const noexcept { return m_scroll; }
        void ScrollOffset(float value);
        /// 让指定节点进入视口（必要时展开祖先并居中）
        void ScrollIntoView(TreeViewNode *node);

        //==================== 批量展开 ====================

        void ExpandAll();
        void CollapseAll();

    protected:
        Size MeasureOverride(const MeasureConstraints& constraints) override;
        void RenderOverride() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        void OnAttached() override;
        void OnDetached() override;

    private:
        friend class TreeViewNode;
        void OnNodeChanged(TreeViewNode *node);

        void EnsureVisible() const;
        void RebuildVisible() const;
        void SetExpandedSubtree(TreeViewNode *node, bool value);
        int VisibleCount() const;
        float ContentHeight() const;
        float ViewportHeight() const;
        float MaxScroll() const;
        void ClampScroll();
        int RowAtY(float y) const;
        TreeViewNode *NodeAtY(float y) const;
        bool IsOnExpander(float x, int visibleIndex) const;
        void SelectNode(TreeViewNode *node);

        // 像素滚动动画（与 VirtualListView 相同思路）
        void StartScrollAnimation();
        void StopScrollAnimation();
        void TickScroll();

        struct ScrollBar
        {
            bool visible = false;
            float trackTop = 0.0f;
            float trackHeight = 0.0f;
            float thumbTop = 0.0f;
            float thumbHeight = 0.0f;
            float x = 0.0f;
            float width = 0.0f;
        };
        ScrollBar Bar() const;
        float ScrollFromThumbY(float y, const ScrollBar &bar) const;

        std::vector<std::shared_ptr<TreeViewNode>> m_roots;

        // 可见行扁平缓存（按展开状态推导），mutable 因为渲染 / 命中测试按需重建
        mutable std::vector<TreeViewNode *> m_visible;
        mutable std::vector<int> m_visibleDepth;
        mutable bool m_visibleDirty = true;

        float m_rowHeight = 32.0f;
        float m_indent = 24.0f;
        float m_scroll = 0.0f;
        float m_scrollTarget = 0.0f;
        uintptr_t m_scrollTimer = 0;
        std::weak_ptr<TreeViewNode> m_selected;
        std::weak_ptr<TreeViewNode> m_hovered;
        bool m_draggingThumb = false;
        // 双击检测：记录上一次点击的节点与时刻
        std::weak_ptr<TreeViewNode> m_lastClickNode;
        uint64_t m_lastClickTick = 0;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<TreeViewNode *>> m_selectionChanged;
    };
} // namespace gui
