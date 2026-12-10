#include "gui/Layout/FrameLayout.h"

namespace gui
{
    //====================================================================
    // 构造 / 析构
    //====================================================================

    FrameLayout::FrameLayout()
    {
        // FrameLayout 不按索引方向排列：子元素全部叠加在同一区域
        IndexBasedLayoutOrientation(gui::IndexBasedLayoutOrientation::None);
    }

    FrameLayout::~FrameLayout() = default;

    //====================================================================
    // 测量 / 排列
    //
    // 直接复用 Layout 基类默认实现：
    //   所有可见子元素共享容器空间，各自按对齐方式 + Margin 放置。
    // 单独写出来只是让 FrameLayout 作为显式子类存在，后续若要加属性
    // （如 ClipToBounds 默认 true、ZIndex 支持等）方便直接改这里。
    //====================================================================

    Size FrameLayout::MeasureOverride(LayoutContext &context, Size availableSize)
    {
        for (const std::shared_ptr<Control>& child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }
			child->Measure(availableSize);
        }
        return availableSize;
    }

    Size FrameLayout::ArrangeOverride(LayoutContext &context, Size finalSize)
    {
        // 所有可见子元素共享同一槽位；margin 与对齐由 Control::Arrange 统一处理
        for (const std::shared_ptr<Control>& child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            child->Arrange(Rect{ 0.0f, 0.0f, finalSize.Width, finalSize.Height });
        }

        return finalSize;
    }

} // namespace gui
