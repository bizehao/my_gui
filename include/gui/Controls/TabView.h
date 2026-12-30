#pragma once

#include "gui/Core/ContentControl.h"

#include <dwrite_3.h>
#include <wrl.h>

#include <memory>
#include <string>
#include <vector>

#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 选项卡容器：顶部一排标签 + 下方显示当前标签的内容。
    ///
    ///   * AddItem / InsertItem / RemoveItem / ClearItems 管理标签，每个标签 = 标题 + 任意控件
    ///   * SelectedIndex 切换当前标签；只有选中的内容挂在控件树里，其余仅由本容器持有
    ///   * 标签条由本控件 D2D 自绘：悬停 / 按下反馈、选中态强调色下划线、底部细分割线
    ///   * 内容区从标签条下方开始：当前内容按普通流式子元素参与 Yoga 布局，
    ///     布局阶段会把内容的 Margin Top 设为标签条高度
    ///
    /// 尺寸：作为容器不提供内在尺寸，宽高由父级约束或 MinWidth / MinHeight 决定
    /// （默认 MinWidth = 280、MinHeight = 160）。
    /// 暂不支持关闭按钮、标签拖动重排、标签滚动与键盘切换。
    /// 必须在 UI 线程使用。
    class TabView final : public ContentControl
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型（由派生类接力）。
        RTTR_ENABLE(ContentControl)

    public:
        TabView();
        ~TabView() override;

        TabView(const TabView&) = delete;
        TabView& operator=(const TabView&) = delete;

        //==================== 标签 ====================

        /// 追加一个标签并返回其下标；content 为空时只显示标题，内容区为空
        std::size_t AddItem(std::wstring title, std::shared_ptr<Control> content);
        /// 在指定位置插入标签（越界按末尾处理）
        void InsertItem(std::size_t index, std::wstring title, std::shared_ptr<Control> content);
        /// 移除指定标签；移除的是当前标签时自动选中相邻标签
        void RemoveItem(std::size_t index);
        /// 移除全部标签（当前内容一并摘下）
        void ClearItems();

        std::size_t ItemCount() const noexcept { return m_items.size(); }

        /// 读取 / 修改标签标题
        const std::wstring& ItemTitle(std::size_t index) const;
        void ItemTitle(std::size_t index, std::wstring title);

        //==================== 选中 ====================

        /// 当前选中下标，-1 表示没有选中；越界会被钳制
        void SelectedIndex(int value);
        int SelectedIndex() const noexcept { return m_selectedIndex; }

        /// 当前选中标签的内容（未选中返回 nullptr）
        Control* SelectedContent() const noexcept;

        //==================== 外观 ====================

        /// 标签条高度（DIP），默认取 Fluent 资源
        void HeaderHeight(float value);
        float HeaderHeight() const noexcept { return m_headerHeight; }

        //==================== 事件 ====================

        /// 选中变化（点击标签 / 代码赋值 / 删除当前标签都会触发；值未变化时不触发）
        winrt::event_token SelectionChanged(winrt::delegate<int> e);
        void SelectionChanged(winrt::event_token token);

    protected:
        void RenderOverride() override;

        void OnContentSizeChanged(Size contentSize) override;
        void OnPseudoClassChanged(PseudoClass value, bool on) override;

        void OnPointerPressed(PointerArgs& args) override;
        void OnPointerMoved(PointerArgs& args) override;
        void OnPointerReleased(PointerArgs& args) override;

    private:
        struct Item
        {
            std::wstring Title;
            std::shared_ptr<Control> Content;
            /// 标题文本布局（测量标签宽度用）
            Microsoft::WRL::ComPtr<IDWriteTextLayout> Layout;
            float Width = 0.0f;
        };

        /// 重新测量所有标签宽度
        void UpdateTabWidths();
        /// 惰性重建标签矩形（内容区坐标系）
        const std::vector<Rect>& TabRects() const;
        /// 按本地坐标取标签下标，-1 表示不在任何标签上
        int TabAt(Point pointLocal) const;

        /// 把当前选中的内容挂到控件树（未选中则只摘不挂）
        void SyncSelectedContent();
        /// 摘下当前挂载的内容视觉 / Yoga 节点
        void DetachSelectedContent();

        std::vector<Item> m_items;
        int m_selectedIndex = -1;
        /// 当前挂在控件树里的内容（与 m_items[m_selectedIndex] 指向同一对象）
        std::shared_ptr<Control> m_attachedContent;
        float m_headerHeight = 0.0f;

        mutable std::vector<Rect> m_tabRects;
        mutable bool m_tabRectsDirty = true;

        int m_hoverIndex = -1;
        int m_pressedIndex = -1;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
        winrt::event<winrt::delegate<int>> m_selectionChanged;
    };
} // namespace gui
