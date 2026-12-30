#pragma once

#include "gui/Core/ContentControl.h"
#include "gui/Util/DispatcherTimer.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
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

    /// 树形视图：承载真实视觉对象的虚拟化树，对齐 VirtualListView 的做法。
    ///
    ///   * 数据侧是 TreeViewNode 树，控件不拥有节点；
    ///   * 只有「所有祖先都展开」的节点才成为可见行，按深度优先扁平化成行序列；
    ///   * 只把「可见区间 + 上下各 kOverscan 行」作为子控件挂进视觉树 / Yoga 树，
    ///     其余节点不创建控件、不布局、不渲染；
    ///   * 滚动只平移已挂载行的视觉，不触发 Yoga 重排；
    ///   * 行内容由 RenderNode 提供；未设置时使用内置默认行（缩进 + 折叠箭头 + 文本）。
    ///
    /// 渲染器约定：
    ///   * create(node, depth, selected) 返回一个新控件；bind(view, node, depth, selected)
    ///     把节点数据写进已存在的行视图（启用行复用）；
    ///   * 返回控件的 Position / Inset / Height 由树接管（按行号绝对定位、铺满内容区宽、
    ///     高度取 RowHeight），不要自行设置；
    ///   * 选中高亮由树绘制，不依赖渲染器；selected 是绑定时刻的选中态。
    ///
    /// 交互：点击行选中；点击折叠箭头（x 落在 depth * Indent 起的箭头区域）或双击行
    /// 切换展开；滚轮 / 拖动右侧滚动条滚动。
    /// 暂不支持：多选、键盘导航、拖放、节点编辑。
    class TreeView final : public ContentControl
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(ContentControl)

    public:
        using NodeRenderer = std::function<std::shared_ptr<Control>(TreeViewNode &node, int depth, bool selected)>;
        using NodeBinder = std::function<void(Control &view, TreeViewNode &node, int depth, bool selected)>;

        TreeView();
        ~TreeView() override;

        TreeView(const TreeView &) = delete;
        TreeView &operator=(const TreeView &) = delete;

        //==================== 数据 ====================

        /// 设置根节点集合（顶级节点）
        void SetRoots(std::vector<std::shared_ptr<TreeViewNode>> roots);
        void Clear();
        const std::vector<std::shared_ptr<TreeViewNode>> &Roots() const noexcept { return m_roots; }
        /// 节点内容 / 结构变化后调用（一般不需要，节点自己会通知）
        void Refresh();

        //==================== 行内容 ====================

        /// node → 行内容控件；不设置时使用内置默认行
        void RenderNode(NodeRenderer renderer);
        /// create + bind：启用行复用（滚出视口的行收进回收池，滚回来直接 bind 刷新）
        void RenderNode(NodeRenderer create, NodeBinder bind);

        //==================== 指标 ====================

        void RowHeight(float value);
        float RowHeight() const noexcept { return m_rowHeight; }

        /// 每层缩进（DIP），默认 24；同时决定折叠箭头的命中区域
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

        //==================== ContentControl ====================

    protected:
        void RenderOverride() override;

        Control *HitTest(Point pointInRoot) override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        /// 悬停行变化时只刷新新旧两行的高亮层
        void UpdateHover(int row);

        void OnLayoutApplied() override;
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
        /// 内容坐标 y → 行号；越界返回 -1
        int RowAtContentY(float contentY) const;
        /// 本地坐标 y → 行号（已叠加滚动偏移与内容区原点）
        int RowAtLocalY(float localY) const;
        /// 本地坐标 → 内容区坐标（扣掉 border + padding）
        Point ContentPoint(Point local) const;
        bool IsOnExpander(float contentX, int row) const;
        void SelectNode(TreeViewNode *node);

        //---------------- 行与回收池 ----------------

        /// 挂载中的一行：行容器（稳定身份）+ 覆盖在内容之上的选中高亮层
        struct Slot
        {
            int row = -1;                        ///< 可见行号
            TreeViewNode *node = nullptr;        ///< 该行对应的节点
            int depth = 0;                       ///< 节点层级
            std::shared_ptr<Control> host;       ///< 行容器（绝对定位，铺满内容区宽）
            std::shared_ptr<Control> highlight;  ///< 覆盖在内容之上的选中高亮层
            std::shared_ptr<Control> content;    ///< 渲染器建出来的行内容控件
        };

        /// 回收池里的一整套行：下次挂载时 bind 刷新数据即可复用
        struct Recycled
        {
            std::shared_ptr<Control> host;
            std::shared_ptr<Control> highlight;
            std::shared_ptr<Control> content;
        };
        std::vector<Recycled> m_recycled;

        //---------------- 窗口挂载 ----------------

        void SyncWindow();
        void MountRow(int row);
        void UnmountAt(size_t position);
        void ResetMounts();
        /// 把一整套行放进回收池；未启用复用或池已满时直接丢弃
        void RecycleSlot(Slot &&slot);
        /// 是否具备把数据写回已有行视图的能力（默认行总是可以）
        bool CanRecycle() const noexcept { return m_bindNode != nullptr || !m_renderNode; }
        /// 用节点数据刷新行内容（优先用户 binder，否则内置默认行）
        void BindRow(Control &content, TreeViewNode &node, int depth, bool selected);
        /// 已挂载行按 m_scroll 平移视觉；不触发布局
        void ApplyScrollToItems();
        /// 选中的行容器同步高亮层颜色（不重建内容）
        void ApplySelectionVisual();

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
        float ScrollFromThumbY(float contentY, const ScrollBar &bar) const;

        std::vector<std::shared_ptr<TreeViewNode>> m_roots;

        // 可见行扁平缓存（按展开状态推导），mutable 因为渲染 / 命中测试按需重建
        mutable std::vector<TreeViewNode *> m_visible;
        mutable std::vector<int> m_visibleDepth;
        mutable bool m_visibleDirty = true;

        std::vector<Slot> m_slots;

        NodeRenderer m_renderNode;
        NodeBinder m_bindNode;

        float m_rowHeight = 32.0f; ///< 行高（构造时取 fluent::TreeViewRowHeight）
        float m_indent = 16.0f;    ///< 每层缩进（构造时取 fluent::TreeViewIndent）
        float m_scroll = 0.0f;
        float m_scrollTarget = 0.0f;
        DispatcherTimer m_scrollTimer;
        bool m_draggingThumb = false;
        bool m_syncing = false;
        std::weak_ptr<TreeViewNode> m_selected;
        /// 当前鼠标悬停的可见行号（-1 表示无）
        int m_hoverRow = -1;
        // 双击检测：记录上一次点击的节点与时刻
        std::weak_ptr<TreeViewNode> m_lastClickNode;
        uint64_t m_lastClickTick = 0;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<TreeViewNode *>> m_selectionChanged;
    };
} // namespace gui
