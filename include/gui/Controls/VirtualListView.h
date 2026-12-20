#pragma once

#include "gui/Core/ContentControl.h"
#include "gui/Util/DispatcherTimer.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace gui
{
    /// 虚拟化列表：承载真实视觉对象的列表，参照 React Native 的 FlatList。
    ///
    ///   * data：只提供「项数」，列表按索引向 data 取值；
    ///   * renderItem：index → 该项的视觉对象（任意 Control，可用 DSL 构建）；
    ///   * itemHeight：index → 该项高度；未设置时统一用 RowHeight()。
    ///
    /// 虚拟化做法：
    ///   * 维护每项高度的前缀和（偏移缓存），内容总高 = 最后一项末尾；
    ///   * 只把「可见区间 + 上下各 kOverscan 项」作为子控件挂进视觉树 / Yoga 树，
    ///     其余项不创建、不布局、不渲染；
    ///   * 滚动只平移已挂载项的视觉（Control::Scroll），不触发 Yoga 重排；
    ///   * 只有挂载窗口（首项 / 末项索引）变化时才增删子控件并请求一次布局。
    ///
    /// 行复用（对齐 RecyclerView）：
    ///   * 只设置 RenderItem(create) 时不复用，每次挂载都新建控件（旧行为）；
    ///   * 设置 RenderItem(create, bind) 后启用回收池：滚出视口的行不销毁，
    ///     而是整套（行容器 + 选中高亮层 + 内容控件）放进池里；
    ///   * 再次需要挂载时先从池中取一个同 viewType 的行，调用 bind 刷新数据，
    ///     池中没有才调用 create 新建；池上限 kMaxRecycled，超出直接丢弃；
    ///   * ItemViewType(index) 用于区分不同类型（分组头 / 普通行等），
    ///     不同类型之间不互相复用；未设置时所有行视为同一类型。
    ///
    /// 渲染器约定：
    ///   * create(index, selected) 返回一个新控件；bind(view, index, selected)
    ///     把 index 的数据写进 view（view 一定是同 viewType 由 create 建出来的）；
    ///   * 返回控件的 Position / Inset / Height 由列表接管（列表把每项按
    ///     绝对定位铺满内容区宽、top = 偏移、height = 该项高度），不要自行设置；
    ///   * 选中高亮由列表绘制，不依赖渲染器；selected 参数是绑定时刻的选中态，
    ///     便于内容层自己做选中样式（列表不会因选中变化重建已挂载项）。
    ///
    /// 命中测试：滚动条区域优先命中列表本身；否则递归已挂载项（项内按钮等可点击）。
    /// 按下事件会沿父链冒泡到列表，因此点击项内容（或项内控件）都会选中该行。
    class VirtualListView final : public ContentControl
    {
    public:
        using ItemCountProvider = std::function<int()>;
        using ItemRenderer = std::function<std::shared_ptr<Control>(int index, bool selected)>;
        /// 复用：把 index 的数据写进一个已存在的行视图
        using ItemBinder = std::function<void(Control &view, int index, bool selected)>;
        using ItemHeightProvider = std::function<float(int index)>;
        /// 视图类型：不同类型之间不互相复用（例如分组头与普通行）
        using ItemViewTypeProvider = std::function<int(int index)>;

        VirtualListView();
        ~VirtualListView() override;

        VirtualListView(const VirtualListView &) = delete;
        VirtualListView &operator=(const VirtualListView &) = delete;

        //==================== 数据 ====================

        /// 数据规模：返回当前项数（索引即数据下标）
        void ItemCount(ItemCountProvider provider);
        /// index → 该项的视觉对象；selected 是生成时刻的选中态
        void RenderItem(ItemRenderer renderer);
        /// create + bind：启用行复用。
        ///   create 只在回收池里没有同类型行时调用；
        ///   bind 在复用已存在的行时调用，把 index 的数据写进 view。
        void RenderItem(ItemRenderer create, ItemBinder bind);
        /// index → 视图类型；不同类型不互相复用。未设置时所有行视为同一类型
        void ItemViewType(ItemViewTypeProvider provider);
        /// index → 该项高度（DIP）；不设置则所有项使用 RowHeight()
        void ItemHeight(ItemHeightProvider provider);
        /// 数据 / 项高变化后调用：重算偏移缓存按新窗口重挂可见项
        void Refresh();

        //==================== 指标 ====================

        /// 行高：未设置 ItemHeight 时所有项都用它；也用作滚轮一格的滚动量
        void RowHeight(float value);
        float RowHeight() const noexcept { return m_rowHeight; }

        //==================== 选择 ====================

        void SelectedIndex(int value);
        int SelectedIndex() const noexcept { return m_selected; }

        winrt::event_token SelectionChanged(winrt::delegate<int> e);
        void SelectionChanged(winrt::event_token token);

        //==================== 滚动 ====================

        void ScrollOffset(float value);
        float ScrollOffset() const noexcept { return m_scroll; }

        /// 让指定项进入视口（尽可能居中）
        void ScrollToIndex(int index);

        //==================== ContentControl ====================

        /// 当前挂载中的行容器（按索引升序），供基类遍历渲染 / 挂载
        std::span<const std::shared_ptr<Control>> Children() const override;

    protected:
        void RenderOverride() override;

        Control *HitTest(Point pointInRoot) override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        void OnLayoutApplied() override;
        void OnAttached() override;
        void OnDetached() override;

    private:
        /// 滚轮目标位置与当前像素偏移分开，定时器把当前值缓动到目标值
        void StartScrollAnimation();
        void StopScrollAnimation();
        void TickScroll();

        //---------------- 数据与偏移 ----------------

        int ItemCount() const;
        float ItemHeightAt(int index) const;
        /// 偏移缓存与当前项数不一致时重建（重建会作废已挂载项）
        void EnsureOffsets();
        float ContentHeight() const;
        /// 内容区（扣除 border / padding）的可见高度
        float ViewportHeight() const;
        float MaxScroll() const;
        void ClampScroll();
        /// 内容坐标 y → 项索引；越界返回 -1
        int IndexAt(float contentY) const;
        /// 本地坐标 y → 项索引（已叠加滚动偏移）
        int RowAtLocalY(float localY) const;
        /// 本地坐标 → 内容区坐标（扣掉 border + padding）
        Point ContentPoint(Point local) const;

        //---------------- 行与回收池 ----------------

        /// 挂载中的一项：行容器（稳定身份）+ 覆盖在内容之上的选中高亮层
        struct Slot
        {
            int index = -1;
            int viewType = 0;                   ///< 创建该行时的视图类型
            std::shared_ptr<Control> host;      ///< 行容器（绝对定位，铺满内容区宽）
            std::shared_ptr<Control> highlight; ///< 覆盖在内容之上的选中高亮层
            std::shared_ptr<Control> content;   ///< create 建出来的行内容控件
        };

        /// 回收池里的一整套行：下次挂载时 bind 刷新数据即可复用
        struct Recycled
        {
            int viewType = 0;
            std::shared_ptr<Control> host;
            std::shared_ptr<Control> highlight;
            std::shared_ptr<Control> content;
        };
        std::vector<Recycled> m_recycled;

        //---------------- 窗口挂载 ----------------

        void SyncWindow();
        void MountItem(int index);
        void UnmountAt(size_t position);
        void ResetMounts();
        /// 把一整套行放进回收池；未启用复用或池已满时直接丢弃
        void RecycleSlot(Slot &&slot);
        /// index → 视图类型；未设置 provider 时为 0
        int ViewTypeAt(int index) const;
        /// 已挂载项按 m_scroll 平移视觉；不触发布局
        void ApplyScrollToItems();
        void SelectRow(int index);
        /// 选中的行容器同步高亮层颜色（不重建内容）
        void ApplySelectionVisual();

        /// 滚动条几何（内容区坐标）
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
        ScrollBar Bar();
        void UpdateScrollBarVisual();
        /// 把内容坐标 y 映射成滚动偏移（拖动滚动条用）
        float ScrollFromThumbY(float contentY, const ScrollBar &bar) const;

        std::vector<Slot> m_slots;
        /// Children() 的视图缓存（与 m_slots 同步，惰性重建）
        mutable std::vector<std::shared_ptr<Control>> m_childrenView;
        mutable bool m_childrenViewDirty = false;

        ItemCountProvider m_count;
        ItemRenderer m_renderItem;
        ItemBinder m_bindItem;
        ItemHeightProvider m_itemHeight;
        ItemViewTypeProvider m_viewType;

        /// 每项起始偏移，长度 = 项数 + 1（最后一个是内容总高）
        std::vector<float> m_offsets;
        float m_rowHeight = 48.0f;
        float m_scroll = 0.0f;
        float m_scrollTarget = 0.0f;
        DispatcherTimer m_scrollTimer;
        int m_selected = -1;
        bool m_draggingThumb = false;
        bool m_syncing = false;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::Windows::UI::Composition::ShapeVisual m_scrollBarVisual{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_scrollTrack{ nullptr };
        winrt::Windows::UI::Composition::CompositionRoundedRectangleGeometry m_scrollThumb{ nullptr };
        winrt::event<winrt::delegate<int>> m_selectionChanged;
    };
} // namespace gui
