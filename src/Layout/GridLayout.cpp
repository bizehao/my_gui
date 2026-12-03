#include "gui/Layout/GridLayout.h"

#include <algorithm>
#include <unordered_set>

namespace gui
{
namespace
{
float NonNegative(double value) noexcept
{
    return static_cast<float>(std::max(0.0, value));
}

/// 把定义补到 count 条；缺的用 Auto
std::vector<GridLength> ResolveDefinitions(const std::vector<GridLength> &definitions, int count)
{
    std::vector<GridLength> result(static_cast<size_t>(std::max(1, count)));
    for (size_t i = 0; i < result.size(); ++i)
    {
        result[i] = (i < definitions.size()) ? definitions[i] : GridLength::Auto();
    }
    return result;
}
} // namespace

//====================================================================
// 生命周期
//====================================================================

GridLayout::GridLayout() = default;
GridLayout::~GridLayout() = default;

//====================================================================
// 容器属性
//====================================================================

void GridLayout::ColumnDefinitions(std::vector<GridLength> definitions)
{
    m_columns = std::move(definitions);
    InvalidateMeasure();
}

void GridLayout::RowDefinitions(std::vector<GridLength> definitions)
{
    m_rows = std::move(definitions);
    InvalidateMeasure();
}

void GridLayout::RowSpacing(float value)
{
    m_rowSpacing = std::max(0.0f, value);
    InvalidateMeasure();
}

void GridLayout::ColumnSpacing(float value)
{
    m_columnSpacing = std::max(0.0f, value);
    InvalidateMeasure();
}

//====================================================================
// 附加属性
//====================================================================

GridLayout::ChildProps GridLayout::PropsFor(const Control *child) const
{
    if (child)
    {
        const auto it = m_props.find(const_cast<Control *>(child));
        if (it != m_props.end())
        {
            return it->second;
        }
    }
    return {};
}

void GridLayout::SetRow(Control &child, int value)
{
    m_props[&child].row = std::max(0, value);
    InvalidateMeasure();
}

int GridLayout::GetRow(const Control &child) const
{
    return PropsFor(&child).row;
}

void GridLayout::SetColumn(Control &child, int value)
{
    m_props[&child].column = std::max(0, value);
    InvalidateMeasure();
}

int GridLayout::GetColumn(const Control &child) const
{
    return PropsFor(&child).column;
}

void GridLayout::SetRowSpan(Control &child, int value)
{
    m_props[&child].rowSpan = std::max(1, value);
    InvalidateMeasure();
}

int GridLayout::GetRowSpan(const Control &child) const
{
    return PropsFor(&child).rowSpan;
}

void GridLayout::SetColumnSpan(Control &child, int value)
{
    m_props[&child].columnSpan = std::max(1, value);
    InvalidateMeasure();
}

int GridLayout::GetColumnSpan(const Control &child) const
{
    return PropsFor(&child).columnSpan;
}

void GridLayout::PruneProps(LayoutContext &context)
{
    if (m_props.empty())
    {
        return;
    }

    std::unordered_set<const Control *> alive;
    for (const auto &child : context.Children())
    {
        if (child)
        {
            alive.insert(child.get());
        }
    }

    for (auto it = m_props.begin(); it != m_props.end();)
    {
        if (alive.find(it->first) == alive.end())
        {
            it = m_props.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

//====================================================================
// 测量
//====================================================================

Size GridLayout::MeasureOverride(LayoutContext &context, Size availableSize)
{
    PruneProps(context);

    struct Item
    {
        Control *control = nullptr;
        ChildProps props;
        Thickness margin;
        Size desired{};
    };

    std::vector<Item> items;
    int columnCount = static_cast<int>(m_columns.size());
    int rowCount = static_cast<int>(m_rows.size());

    for (const auto &child : context.Children())
    {
        if (!child || child->Visibility() == gui::Visibility::Collapsed)
        {
            continue;
        }
        Item item;
        item.control = child.get();
        item.props = PropsFor(child.get());
        item.margin = child->Margin();
        items.push_back(item);

        columnCount = std::max(columnCount, item.props.column + item.props.columnSpan);
        rowCount = std::max(rowCount, item.props.row + item.props.rowSpan);
    }

    columnCount = std::max(1, columnCount);
    rowCount = std::max(1, rowCount);

    const std::vector<GridLength> columns = ResolveDefinitions(m_columns, columnCount);
    const std::vector<GridLength> rows = ResolveDefinitions(m_rows, rowCount);

    // 第一遍：按内容测量（宽度不受限），用于 Auto / 无限空间下的 Star 轨道
    for (Item &item : items)
    {
        item.desired = context.MeasureChild(*item.control, Size{ PositiveInfinity, PositiveInfinity });
    }

    //---------------- 列宽 ----------------

    std::vector<float> columnSizes(static_cast<size_t>(columnCount), 0.0f);
    std::vector<float> starWeights(static_cast<size_t>(columnCount), 0.0f);

    for (int c = 0; c < columnCount; ++c)
    {
        if (columns[static_cast<size_t>(c)].type == GridUnitType::Pixel)
        {
            columnSizes[static_cast<size_t>(c)] = NonNegative(columns[static_cast<size_t>(c)].value);
        }
        else if (columns[static_cast<size_t>(c)].type == GridUnitType::Star)
        {
            starWeights[static_cast<size_t>(c)] =
                static_cast<float>(std::max(0.0, columns[static_cast<size_t>(c)].value));
        }
    }

    const bool columnStarAsAuto = !std::isfinite(availableSize.Width);

    auto accumulateColumn = [&](const Item &item)
    {
        const int first = std::min(item.props.column, columnCount - 1);
        const int last = std::min(first + item.props.columnSpan, columnCount);
        const float marginH = NonNegative(item.margin.Left + item.margin.Right);
        const float needed = NonNegative(item.desired.Width) + marginH;

        float fixed = 0.0f;
        int autoCount = 0;
        for (int c = first; c < last; ++c)
        {
            const GridUnitType type = columns[static_cast<size_t>(c)].type;
            if (type == GridUnitType::Pixel)
            {
                fixed += columnSizes[static_cast<size_t>(c)];
            }
            else if (type == GridUnitType::Auto || (type == GridUnitType::Star && columnStarAsAuto))
            {
                ++autoCount;
            }
        }
        fixed += m_columnSpacing * static_cast<float>(std::max(0, last - first - 1));

        if (autoCount <= 0)
        {
            return;
        }

        const float per = NonNegative(needed - fixed) / static_cast<float>(autoCount);
        for (int c = first; c < last; ++c)
        {
            const GridUnitType type = columns[static_cast<size_t>(c)].type;
            if (type == GridUnitType::Auto || (type == GridUnitType::Star && columnStarAsAuto))
            {
                columnSizes[static_cast<size_t>(c)] = std::max(columnSizes[static_cast<size_t>(c)], per);
            }
        }
    };

    for (const Item &item : items)
    {
        accumulateColumn(item);
    }

    if (std::isfinite(availableSize.Width))
    {
        float occupied = m_columnSpacing * static_cast<float>(std::max(0, columnCount - 1));
        float weightSum = 0.0f;
        for (int c = 0; c < columnCount; ++c)
        {
            occupied += columnSizes[static_cast<size_t>(c)];
            weightSum += starWeights[static_cast<size_t>(c)];
        }

        const float remaining = NonNegative(availableSize.Width - occupied);
        if (weightSum > 0.0f)
        {
            for (int c = 0; c < columnCount; ++c)
            {
                if (starWeights[static_cast<size_t>(c)] > 0.0f)
                {
                    columnSizes[static_cast<size_t>(c)] =
                        remaining * starWeights[static_cast<size_t>(c)] / weightSum;
                }
            }
        }
    }

    auto spanWidth = [&](int first, int span)
    {
        first = std::min(first, columnCount - 1);
        const int last = std::min(first + span, columnCount);
        float width = 0.0f;
        for (int c = first; c < last; ++c)
        {
            width += columnSizes[static_cast<size_t>(c)];
        }
        width += m_columnSpacing * static_cast<float>(std::max(0, last - first - 1));
        return width;
    };

    // 第二遍：按最终列宽测量，得到用于行高的内容高度
    for (Item &item : items)
    {
        const float marginH = NonNegative(item.margin.Left + item.margin.Right);
        const float width = NonNegative(spanWidth(item.props.column, item.props.columnSpan) - marginH);
        item.desired = context.MeasureChild(*item.control, Size{ width, PositiveInfinity });
    }

    //---------------- 行高 ----------------

    std::vector<float> rowSizes(static_cast<size_t>(rowCount), 0.0f);
    std::vector<float> rowStarWeights(static_cast<size_t>(rowCount), 0.0f);

    for (int r = 0; r < rowCount; ++r)
    {
        if (rows[static_cast<size_t>(r)].type == GridUnitType::Pixel)
        {
            rowSizes[static_cast<size_t>(r)] = NonNegative(rows[static_cast<size_t>(r)].value);
        }
        else if (rows[static_cast<size_t>(r)].type == GridUnitType::Star)
        {
            rowStarWeights[static_cast<size_t>(r)] =
                static_cast<float>(std::max(0.0, rows[static_cast<size_t>(r)].value));
        }
    }

    const bool rowStarAsAuto = !std::isfinite(availableSize.Height);

    for (const Item &item : items)
    {
        const int first = std::min(item.props.row, rowCount - 1);
        const int last = std::min(first + item.props.rowSpan, rowCount);
        const float marginV = NonNegative(item.margin.Top + item.margin.Bottom);
        const float needed = NonNegative(item.desired.Height) + marginV;

        float fixed = 0.0f;
        int autoCount = 0;
        for (int r = first; r < last; ++r)
        {
            const GridUnitType type = rows[static_cast<size_t>(r)].type;
            if (type == GridUnitType::Pixel)
            {
                fixed += rowSizes[static_cast<size_t>(r)];
            }
            else if (type == GridUnitType::Auto || (type == GridUnitType::Star && rowStarAsAuto))
            {
                ++autoCount;
            }
        }
        fixed += m_rowSpacing * static_cast<float>(std::max(0, last - first - 1));

        if (autoCount <= 0)
        {
            continue;
        }

        const float per = NonNegative(needed - fixed) / static_cast<float>(autoCount);
        for (int r = first; r < last; ++r)
        {
            const GridUnitType type = rows[static_cast<size_t>(r)].type;
            if (type == GridUnitType::Auto || (type == GridUnitType::Star && rowStarAsAuto))
            {
                rowSizes[static_cast<size_t>(r)] = std::max(rowSizes[static_cast<size_t>(r)], per);
            }
        }
    }

    if (std::isfinite(availableSize.Height))
    {
        float occupied = m_rowSpacing * static_cast<float>(std::max(0, rowCount - 1));
        float weightSum = 0.0f;
        for (int r = 0; r < rowCount; ++r)
        {
            occupied += rowSizes[static_cast<size_t>(r)];
            weightSum += rowStarWeights[static_cast<size_t>(r)];
        }

        const float remaining = NonNegative(availableSize.Height - occupied);
        if (weightSum > 0.0f)
        {
            for (int r = 0; r < rowCount; ++r)
            {
                if (rowStarWeights[static_cast<size_t>(r)] > 0.0f)
                {
                    rowSizes[static_cast<size_t>(r)] = remaining * rowStarWeights[static_cast<size_t>(r)] / weightSum;
                }
            }
        }
    }

    auto spanHeight = [&](int first, int span)
    {
        first = std::min(first, rowCount - 1);
        const int last = std::min(first + span, rowCount);
        float height = 0.0f;
        for (int r = first; r < last; ++r)
        {
            height += rowSizes[static_cast<size_t>(r)];
        }
        height += m_rowSpacing * static_cast<float>(std::max(0, last - first - 1));
        return height;
    };

    // 第三遍：按最终单元格重测，保证 DesiredSize 与排布一致
    for (Item &item : items)
    {
        const float marginH = NonNegative(item.margin.Left + item.margin.Right);
        const float marginV = NonNegative(item.margin.Top + item.margin.Bottom);
        const float width = NonNegative(spanWidth(item.props.column, item.props.columnSpan) - marginH);
        const float height = NonNegative(spanHeight(item.props.row, item.props.rowSpan) - marginV);
        item.desired = context.MeasureChild(*item.control, Size{ width, height });
    }

    m_columnSizes = columnSizes;
    m_rowSizes = rowSizes;

    float totalWidth = m_columnSpacing * static_cast<float>(std::max(0, columnCount - 1));
    float totalHeight = m_rowSpacing * static_cast<float>(std::max(0, rowCount - 1));
    for (float width : columnSizes)
    {
        totalWidth += width;
    }
    for (float height : rowSizes)
    {
        totalHeight += height;
    }

    return Size{ totalWidth, totalHeight };
}

//====================================================================
// 排列
//====================================================================

Size GridLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
{
    const int columnCount = static_cast<int>(m_columnSizes.size());
    const int rowCount = static_cast<int>(m_rowSizes.size());
    if (columnCount == 0 || rowCount == 0)
    {
        return Size{};
    }

    std::vector<float> columnSizes = m_columnSizes;
    std::vector<float> rowSizes = m_rowSizes;

    // 排布时按最终尺寸重新分配 Star 轨道
    auto fitStars = [](std::vector<float> &sizes, const std::vector<GridLength> &defs,
                       float total, float spacing)
    {
        // 只统计非 Star 轨道，Star 的旧尺寸不能计入占用，否则剩余空间会被重复扣除
        float occupied = spacing * static_cast<float>(std::max(0, static_cast<int>(sizes.size()) - 1));
        float weightSum = 0.0f;
        for (size_t i = 0; i < sizes.size(); ++i)
        {
            const bool isStar = i < defs.size() && defs[i].type == GridUnitType::Star;
            if (isStar)
            {
                weightSum += static_cast<float>(std::max(0.0, defs[i].value));
            }
            else
            {
                occupied += sizes[i];
            }
        }
        if (weightSum <= 0.0f || !std::isfinite(total))
        {
            return;
        }

        const float remaining = NonNegative(total - occupied);
        for (size_t i = 0; i < sizes.size(); ++i)
        {
            if (i < defs.size() && defs[i].type == GridUnitType::Star)
            {
                const float weight = static_cast<float>(std::max(0.0, defs[i].value));
                sizes[i] = remaining * weight / weightSum;
            }
        }
    };

    fitStars(columnSizes, ResolveDefinitions(m_columns, columnCount), finalSize.Width, m_columnSpacing);
    fitStars(rowSizes, ResolveDefinitions(m_rows, rowCount), finalSize.Height, m_rowSpacing);

    std::vector<float> columnOffsets(static_cast<size_t>(columnCount), 0.0f);
    for (int c = 1; c < columnCount; ++c)
    {
        columnOffsets[static_cast<size_t>(c)] =
            columnOffsets[static_cast<size_t>(c - 1)] + columnSizes[static_cast<size_t>(c - 1)] + m_columnSpacing;
    }

    std::vector<float> rowOffsets(static_cast<size_t>(rowCount), 0.0f);
    for (int r = 1; r < rowCount; ++r)
    {
        rowOffsets[static_cast<size_t>(r)] =
            rowOffsets[static_cast<size_t>(r - 1)] + rowSizes[static_cast<size_t>(r - 1)] + m_rowSpacing;
    }

    const Point origin = context.LayoutOrigin();

    for (const auto &child : context.Children())
    {
        if (!child || child->Visibility() == gui::Visibility::Collapsed)
        {
            continue;
        }

        const ChildProps props = PropsFor(child.get());
        const int col = std::min(props.column, columnCount - 1);
        const int colEnd = std::min(col + props.columnSpan, columnCount);
        const int row = std::min(props.row, rowCount - 1);
        const int rowEnd = std::min(row + props.rowSpan, rowCount);

        float slotWidth = m_columnSpacing * static_cast<float>(std::max(0, colEnd - col - 1));
        for (int c = col; c < colEnd; ++c)
        {
            slotWidth += columnSizes[static_cast<size_t>(c)];
        }

        float slotHeight = m_rowSpacing * static_cast<float>(std::max(0, rowEnd - row - 1));
        for (int r = row; r < rowEnd; ++r)
        {
            slotHeight += rowSizes[static_cast<size_t>(r)];
        }

        const Thickness margin = child->Margin();
        const float availableWidth = NonNegative(slotWidth - margin.Left - margin.Right);
        const float availableHeight = NonNegative(slotHeight - margin.Top - margin.Bottom);

        const Size desired = child->DesiredSize();
        const float width = child->HorizontalAlignment() == gui::HorizontalAlignment::Stretch
                                ? availableWidth
                                : std::min(NonNegative(desired.Width), availableWidth);
        const float height = child->VerticalAlignment() == gui::VerticalAlignment::Stretch
                                 ? availableHeight
                                 : std::min(NonNegative(desired.Height), availableHeight);

        float x = columnOffsets[static_cast<size_t>(col)] + static_cast<float>(margin.Left);
        float y = rowOffsets[static_cast<size_t>(row)] + static_cast<float>(margin.Top);

        switch (child->HorizontalAlignment())
        {
        case gui::HorizontalAlignment::Center:
            x += (availableWidth - width) * 0.5f;
            break;
        case gui::HorizontalAlignment::Right:
            x += availableWidth - width;
            break;
        default:
            break;
        }

        switch (child->VerticalAlignment())
        {
        case gui::VerticalAlignment::Center:
            y += (availableHeight - height) * 0.5f;
            break;
        case gui::VerticalAlignment::Bottom:
            y += availableHeight - height;
            break;
        default:
            break;
        }

        child->Arrange(Rect{ x, y, width, height }, origin);
    }

    float totalWidth = m_columnSpacing * static_cast<float>(std::max(0, columnCount - 1));
    float totalHeight = m_rowSpacing * static_cast<float>(std::max(0, rowCount - 1));
    for (float width : columnSizes)
    {
        totalWidth += width;
    }
    for (float height : rowSizes)
    {
        totalHeight += height;
    }

    return Size{ totalWidth, totalHeight };
}

} // namespace gui
