#pragma once

#include "gui/Core/Layout.h"

#include <unordered_map>
#include <vector>

namespace gui
{
    /// 轨道尺寸类型，对应 WinUI 的 GridUnitType
    enum class GridUnitType
    {
        Auto,
        Pixel,
        Star,
    };

    /// 一条行 / 列的定义
    struct GridLength
    {
        GridUnitType type = GridUnitType::Auto;
        double value = 0.0;

        static GridLength Auto() noexcept { return {}; }
        static GridLength Pixel(double pixels) noexcept { return { GridUnitType::Pixel, pixels }; }
        static GridLength Star(double weight = 1.0) noexcept { return { GridUnitType::Star, weight }; }
    };

    /// Grid 布局，语义对齐 Microsoft.UI.Xaml.Controls.Grid：
    ///   * 容器属性：RowDefinitions / ColumnDefinitions / RowSpacing / ColumnSpacing
    ///   * 子元素附加属性：Row / Column / RowSpan / ColumnSpan，默认 0/0/1/1
    ///   * 显式定位，不做 CSS 的自动流；未设置行/列的子元素都落在 0,0
    ///   * 轨道支持 Auto（由内容决定）、Pixel（固定像素）、Star（按权重分配剩余空间）
    ///
    /// 子元素超出定义数量时自动补隐式 Auto 轨道。
    /// 分配完轨道后，子元素按自身 Margin + HorizontalAlignment / VerticalAlignment 放进单元格。
    /// 必须在 UI 线程使用。
    class GridLayout final : public Layout
    {
    public:
        GridLayout();
        ~GridLayout() override;

        GridLayout(const GridLayout &) = delete;
        GridLayout &operator=(const GridLayout &) = delete;

        //==================== 容器属性 ====================

        void ColumnDefinitions(std::vector<GridLength> definitions);
        const std::vector<GridLength> &ColumnDefinitions() const noexcept { return m_columns; }

        void RowDefinitions(std::vector<GridLength> definitions);
        const std::vector<GridLength> &RowDefinitions() const noexcept { return m_rows; }

        void RowSpacing(float value);
        float RowSpacing() const noexcept { return m_rowSpacing; }

        void ColumnSpacing(float value);
        float ColumnSpacing() const noexcept { return m_columnSpacing; }

        //==================== 子元素附加属性 ====================

        void SetRow(Control &child, int value);
        int GetRow(const Control &child) const;

        void SetColumn(Control &child, int value);
        int GetColumn(const Control &child) const;

        void SetRowSpan(Control &child, int value);
        int GetRowSpan(const Control &child) const;

        void SetColumnSpan(Control &child, int value);
        int GetColumnSpan(const Control &child) const;

    protected:
        Size MeasureOverride(LayoutContext &context, Size availableSize) override;
        Size ArrangeOverride(LayoutContext &context, Size finalSize) override;

    private:
        struct ChildProps
        {
            int row = 0;
            int column = 0;
            int rowSpan = 1;
            int columnSpan = 1;
        };

        ChildProps PropsFor(const Control *child) const;
        /// 清掉已经不在容器里的子元素属性，避免指针复用后串味
        void PruneProps(LayoutContext &context);

        std::vector<GridLength> m_columns;
        std::vector<GridLength> m_rows;
        float m_rowSpacing = 0.0f;
        float m_columnSpacing = 0.0f;
        std::unordered_map<Control *, ChildProps> m_props;

        // 测量结果缓存，供 Arrange 复用（Auto 轨道的尺寸无法只靠 finalSize 推出来）
        std::vector<float> m_columnSizes;
        std::vector<float> m_rowSizes;
    };
} // namespace gui
