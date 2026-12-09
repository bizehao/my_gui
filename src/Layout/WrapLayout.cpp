#include "gui/Layout/WrapLayout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace gui
{
    namespace
    {
        /// 一行的排布信息（横向排列 = 一行；纵向排列 = 一列）
        struct LineInfo
        {
            float main = 0.0f;  ///< 主轴已用长度（含子项间距，不含末尾间距）
            float cross = 0.0f; ///< 交叉轴长度（行高 / 列宽，含 margin）
            int count = 0;      ///< 该行可见子元素数量
        };

        /// 主轴可用空间：非有限值或非正数视为不限（单行/单列）
        float WrapExtent(float value)
        {
            return (std::isfinite(value) && value > 0.0f)
                       ? value
                       : std::numeric_limits<float>::infinity();
        }

    } // namespace

    //====================================================================
    // 构造 / 析构
    //====================================================================

    WrapLayout::WrapLayout()
    {
        // 默认横向排列，同步到基类的索引排列方向
        IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation::Horizontal);
    }

    WrapLayout::~WrapLayout() = default;

    //====================================================================
    // 属性
    //====================================================================

    gui::Orientation WrapLayout::Orientation() const noexcept
    {
        return m_orientation;
    }

    void WrapLayout::Orientation(gui::Orientation value)
    {
        if (m_orientation == value)
        {
            return;
        }
        m_orientation = value;
        IndexBasedLayoutOrientation(value == gui::Orientation::Horizontal
                                        ? gui::IndexBasedLayoutOrientation::Horizontal
                                        : gui::IndexBasedLayoutOrientation::Vertical);
        InvalidateMeasure();
    }

    float WrapLayout::RowGap() const noexcept
    {
        return m_rowGap;
    }

    void WrapLayout::RowGap(float value)
    {
        const float clamped = (value < 0.0f) ? 0.0f : value;
        if (m_rowGap == clamped)
        {
            return;
        }
        m_rowGap = clamped;
        InvalidateMeasure();
    }

    float WrapLayout::ColumnGap() const noexcept
    {
        return m_columnGap;
    }

    void WrapLayout::ColumnGap(float value)
    {
        const float clamped = (value < 0.0f) ? 0.0f : value;
        if (m_columnGap == clamped)
        {
            return;
        }
        m_columnGap = clamped;
        InvalidateMeasure();
    }

    //====================================================================
    // 测量
    //
    // 子元素按自然尺寸测量（主轴受限、交叉轴不限），然后按主轴可用空间逐行累加：
    // 放不下且当前行已有元素时换行。容器期望尺寸 = 最宽一行 × 所有行高之和（含行间距）。
    //====================================================================

    Size WrapLayout::MeasureOverride(LayoutContext &context, Size availableSize)
    {
        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);
        const float mainGap = horizontal ? m_columnGap : m_rowGap;
        const float lineGap = horizontal ? m_rowGap : m_columnGap;

        const float availMain = WrapExtent(horizontal ? availableSize.Width : availableSize.Height);

        float lineMain = 0.0f;
        float lineCross = 0.0f;
        bool lineHasItems = false;
        float maxLineMain = 0.0f;
        float totalCross = 0.0f;
        int lineCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            const Thickness margin = child->Margin();

            // 主轴受限、交叉轴不限，保证 DesiredSize 反映内容自然尺寸
            child->Measure(horizontal ? Size{ availMain, PositiveInfinity }
                                      : Size{ PositiveInfinity, availMain });

            const Size desired = child->DesiredSize();
            const float marginMain = horizontal ? (margin.Left + margin.Right) : (margin.Top + margin.Bottom);
            const float marginCross = horizontal ? (margin.Top + margin.Bottom) : (margin.Left + margin.Right);

            const float childMain = (horizontal ? desired.Width : desired.Height) + marginMain;
            const float childCross = (horizontal ? desired.Height : desired.Width) + marginCross;

            // 当前行已有元素且放不下 → 换行
            if (lineHasItems && lineMain + mainGap + childMain > availMain)
            {
                maxLineMain = std::max(maxLineMain, lineMain);
                totalCross += lineCross + (lineCount > 0 ? lineGap : 0.0f);
                ++lineCount;

                lineMain = 0.0f;
                lineCross = 0.0f;
                lineHasItems = false;
            }

            lineMain += (lineHasItems ? mainGap : 0.0f) + childMain;
            lineCross = std::max(lineCross, childCross);
            lineHasItems = true;
        }

        if (lineHasItems)
        {
            maxLineMain = std::max(maxLineMain, lineMain);
            totalCross += lineCross + (lineCount > 0 ? lineGap : 0.0f);
            ++lineCount;
        }

        return horizontal ? Size{ maxLineMain, totalCross } : Size{ totalCross, maxLineMain };
    }

    //====================================================================
    // 排列
    //
    // 以 finalSize 的主轴长度重新分行（与测量同一换行规则），再逐行放置：
    // 交叉轴按子元素对齐方式 + margin 定位，行高/列宽取该行最大值。
    //====================================================================

    Size WrapLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
    {
        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);
        const float mainGap = horizontal ? m_columnGap : m_rowGap;
        const float lineGap = horizontal ? m_rowGap : m_columnGap;

        const float availMain = WrapExtent(horizontal ? finalSize.Width : finalSize.Height);

        // 第一遍：按换行规则分组，得到每行/列的主轴长度与交叉轴长度
        std::vector<LineInfo> lines;
        {
            LineInfo current;
            bool lineHasItems = false;

            for (const std::shared_ptr<Control> &child : context.Children())
            {
                if (!child || child->Visibility() == gui::Visibility::Collapsed)
                {
                    continue;
                }

                const Thickness margin = child->Margin();
                const Size desired = child->DesiredSize();
                const float marginMain = horizontal ? (margin.Left + margin.Right) : (margin.Top + margin.Bottom);
                const float marginCross = horizontal ? (margin.Top + margin.Bottom) : (margin.Left + margin.Right);

                const float childMain = (horizontal ? desired.Width : desired.Height) + marginMain;
                const float childCross = (horizontal ? desired.Height : desired.Width) + marginCross;

                if (lineHasItems && current.main + mainGap + childMain > availMain)
                {
                    lines.push_back(current);
                    current = LineInfo{};
                    lineHasItems = false;
                }

                current.main += (lineHasItems ? mainGap : 0.0f) + childMain;
                current.cross = std::max(current.cross, childCross);
                ++current.count;
                lineHasItems = true;
            }

            if (lineHasItems)
            {
                lines.push_back(current);
            }
        }

        // 第二遍：逐行放置
        float crossPos = 0.0f;
        float mainPos = 0.0f;
        size_t lineIndex = 0;
        int placedInLine = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            // 当前行放满 → 推进到下一行
            if (lineIndex < lines.size() && placedInLine == lines[lineIndex].count)
            {
                crossPos += lines[lineIndex].cross + lineGap;
                ++lineIndex;
                placedInLine = 0;
                mainPos = 0.0f;
            }

            if (lineIndex >= lines.size())
            {
                break;
            }

            const Thickness margin = child->Margin();
            const Size desired = child->DesiredSize();

            float x = 0.0f;
            float y = 0.0f;
            float width = 0.0f;
            float height = 0.0f;

            if (horizontal)
            {
                // 主轴 = 水平，交叉轴 = 垂直
                const float slotCross = std::max(0.0f, lines[lineIndex].cross - margin.Top - margin.Bottom);

                width = desired.Width;
                height = desired.Height;
                x = mainPos + margin.Left;
                y = crossPos + margin.Top;

                switch (child->VerticalAlignment())
                {
                case gui::VerticalAlignment::Stretch:
                    height = slotCross;
                    break;
                case gui::VerticalAlignment::Center:
                    y = crossPos + margin.Top + (slotCross - height) * 0.5f;
                    break;
                case gui::VerticalAlignment::Bottom:
                    y = crossPos + margin.Top + (slotCross - height);
                    break;
                case gui::VerticalAlignment::Top:
                default:
                    break;
                }

                mainPos += margin.Left + width + margin.Right + mainGap;
            }
            else
            {
                // 主轴 = 垂直，交叉轴 = 水平
                const float slotCross = std::max(0.0f, lines[lineIndex].cross - margin.Left - margin.Right);

                width = desired.Width;
                height = desired.Height;
                x = crossPos + margin.Left;
                y = mainPos + margin.Top;

                switch (child->HorizontalAlignment())
                {
                case gui::HorizontalAlignment::Stretch:
                    width = slotCross;
                    break;
                case gui::HorizontalAlignment::Center:
                    x = crossPos + margin.Left + (slotCross - width) * 0.5f;
                    break;
                case gui::HorizontalAlignment::Right:
                    x = crossPos + margin.Left + (slotCross - width);
                    break;
                case gui::HorizontalAlignment::Left:
                default:
                    break;
                }

                mainPos += margin.Top + height + margin.Bottom + mainGap;
            }

            child->Arrange(Rect{ x, y, width, height });
            ++placedInLine;
        }

        // 返回内容包围盒
        float totalCross = 0.0f;
        float maxMain = 0.0f;
        for (const LineInfo &line : lines)
        {
            totalCross += line.cross;
            maxMain = std::max(maxMain, line.main);
        }
        if (lines.size() > 1)
        {
            totalCross += lineGap * static_cast<float>(lines.size() - 1);
        }

        return horizontal ? Size{ maxMain, totalCross } : Size{ totalCross, maxMain };
    }

} // namespace gui
