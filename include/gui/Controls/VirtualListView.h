#pragma once

#include "gui/Core/Control.h"

#include <cstdint>
#include <functional>
#include <string>

namespace gui
{
    /// 一行列表数据。只描述内容，不承载视觉对象。
    struct ListItem
    {
        std::wstring title;
        std::wstring subtitle;
        Color iconColor{ 0xFF, 0x60, 0xA5, 0xFA };
    };

    /// 虚拟化列表：一个 Control 只画可见行，行数不影响视觉树规模。
    ///
    /// 参考 Pulse 的文件列表做法：
    ///   * 数据侧提供 RowCount / RowAt，控件不自持行对象；
    ///   * 绘制时按 scrollOffset 只画视口内的行；
    ///   * 命中测试是 (y + scrollOffset) / rowHeight 的行号算术；
    ///   * 选择、悬停、滚动都只是索引 / 偏移状态。
    ///
    /// 支持滚轮、点击选择、拖动右侧滚动条。暂不支持多选、键盘、拖放。
    class VirtualListView : public Control
    {
    public:
        using RowCountProvider = std::function<int()>;
        using RowProvider = std::function<ListItem(int)>;

        VirtualListView();
        ~VirtualListView() override;

        VirtualListView(const VirtualListView &) = delete;
        VirtualListView &operator=(const VirtualListView &) = delete;

        //==================== 数据 ====================

        /// 设置行数据源；列表只按需取可见行
        void SetItems(RowCountProvider count, RowProvider row);
        /// 行数据变化后调用（行数或内容变了）
        void Refresh();

        //==================== 指标 ====================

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

        /// 让指定行进入视口（必要时居中）
        void ScrollToRow(int index);

    protected:
        Size MeasureOverride(Size availableSize) override;
        void RenderOverride() override;

        void OnPointerPressed(PointerArgs &args) override;
        void OnPointerMoved(PointerArgs &args) override;
        void OnPointerReleased(PointerArgs &args) override;
        void OnPointerWheel(PointerWheelArgs &args) override;

        void OnAttached() override;
        void OnDetached() override;

    private:
        /// 滚轮目标位置与当前像素偏移分开，定时器把当前值缓动到目标值
        void StartScrollAnimation();
        void StopScrollAnimation();
        void TickScroll();

        int RowCount() const;
        float ContentHeight() const;
        float ViewportHeight() const;
        float MaxScroll() const;
        void ClampScroll();
        int RowAtY(float y) const;
        void SelectRow(int index);

        /// 滚动条几何（本地坐标）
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
        /// 把 y 映射成滚动偏移（拖动滚动条用）
        float ScrollFromThumbY(float y, const ScrollBar &bar) const;

        std::function<int()> m_rowCount;
        std::function<ListItem(int)> m_rowAt;

        float m_rowHeight = 48.0f;
        float m_scroll = 0.0f;
        float m_scrollTarget = 0.0f;
        uintptr_t m_scrollTimer = 0;
        int m_selected = -1;
        int m_hovered = -1;
        bool m_draggingThumb = false;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<int>> m_selectionChanged;
    };
} // namespace gui
