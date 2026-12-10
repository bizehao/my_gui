#include "gui/Layout/StackLayout.h"

#include <algorithm>

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    StackLayout::StackLayout()
    {
        // 默认主轴方向同步到基类的 IndexBasedLayoutOrientation
        IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation::Vertical);
    }

    StackLayout::~StackLayout() = default;

    //====================================================================
    // 属性
    //====================================================================

    gui::Orientation StackLayout::Orientation() const noexcept
    {
        return m_orientation;
    }

    void StackLayout::Orientation(gui::Orientation value)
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

    float StackLayout::Spacing() const noexcept
    {
        return m_spacing;
    }

    void StackLayout::Spacing(float value)
    {
        const float clamped = (value < 0.0f) ? 0.0f : value;
        if (m_spacing == clamped)
        {
            return;
        }
        m_spacing = clamped;
        InvalidateMeasure();
    }

    //====================================================================
    // 测量
    //
    // DesiredSize 已包含 Margin，因此这里直接累加即可：
    // 主轴：子元素期望尺寸之和 + spacing；交叉轴：取最大值。
    //====================================================================

    Size StackLayout::MeasureOverride(LayoutContext &context, Size availableSize)
    {
        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);

        const float availSizeMain = horizontal ? availableSize.Width : availableSize.Height;
        const float availSizeCross = horizontal ? availableSize.Height : availableSize.Width;

        float mainUsed = 0.0f; // 主轴已用（含之前子元素的占位与 spacing）
        float crossMax = 0.0f; // 交叉轴最大值
        int visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            // 子元素之间的间距（第一个前面不加）
            if (visibleCount > 0)
            {
                mainUsed += m_spacing;
            }

            // 剩余主轴空间直接作为子元素可用空间（margin 由 Control::Measure 内部扣减）
            const float availMain = std::max(0.0f, availSizeMain - mainUsed);
            const Size childAvail = horizontal ? Size{ availMain, availSizeCross }
                                               : Size{ availSizeCross, availMain };
            child->Measure(childAvail);

            const Size desired = child->DesiredSize();
            mainUsed += horizontal ? desired.Width : desired.Height;
            crossMax = std::max(crossMax, horizontal ? desired.Height : desired.Width);
            ++visibleCount;
        }

        return horizontal ? Size{ mainUsed, crossMax } : Size{ crossMax, mainUsed };
    }

    //====================================================================
    // 排列
    //
    // 排列范围取“所有可见子元素的包围盒”，而不是父容器给的 finalSize：
    // 否则交叉轴上的 Stretch 会把子元素撑到整个容器大小。
    // 每个子元素只分配槽位：margin 与交叉轴对齐由 Control::Arrange 统一处理。
    //====================================================================

    Size StackLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
    {
        (void)finalSize;

        const bool horizontal = (m_orientation == gui::Orientation::Horizontal);

        // 第一遍：按 DesiredSize（含 margin）累加内容包围盒
        float contentMain = 0.0f;
        float contentCross = 0.0f;
        int visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            if (visibleCount > 0)
            {
                contentMain += m_spacing;
            }

            const Size desired = child->DesiredSize();
            contentMain += horizontal ? desired.Width : desired.Height;
            contentCross = std::max(contentCross, horizontal ? desired.Height : desired.Width);
            ++visibleCount;
        }

        // 第二遍：沿主轴依次分配槽位
        //   主轴：期望尺寸（保证元素完整放下）
        //   交叉轴：内容包围盒尺寸（供 Stretch / Center / Bottom 等在 Control::Arrange 内使用）
        float mainPos = 0.0f;
        visibleCount = 0;

        for (const std::shared_ptr<Control> &child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            if (visibleCount > 0)
            {
                mainPos += m_spacing;
            }

            const Size desired = child->DesiredSize();
            const float mainExtent = horizontal ? desired.Width : desired.Height;

            const Rect slot = horizontal
                ? Rect{ mainPos, 0.0f, mainExtent, contentCross }
                : Rect{ 0.0f, mainPos, contentCross, mainExtent };

            child->Arrange(slot);
            mainPos += mainExtent;
            ++visibleCount;
        }

        return horizontal ? Size{ contentMain, contentCross } : Size{ contentCross, contentMain };
    }

} // namespace gui
