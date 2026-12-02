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
        for (const std::shared_ptr<Control>& child : context.Children())
        {
            if (!child || child->Visibility() == gui::Visibility::Collapsed)
            {
                continue;
            }

            const Thickness margin = child->Margin();
            const Size desired = child->DesiredSize();

            // 子元素在容器内的可用槽（扣除 margin），坐标相对容器内容区左上角
            const float slotX = margin.Left;
            const float slotY = margin.Top;
            const float slotW = std::max(0.0f, finalSize.Width - (margin.Left + margin.Right));
            const float slotH = std::max(0.0f, finalSize.Height - (margin.Top + margin.Bottom));

            float x = slotX;
            float width = desired.Width;
            switch (child->HorizontalAlignment())
            {
            case gui::HorizontalAlignment::Stretch:
                width = slotW;
                break;
            case gui::HorizontalAlignment::Center:
                x = slotX + (slotW - desired.Width) * 0.5f;
                break;
            case gui::HorizontalAlignment::Right:
                x = slotX + (slotW - desired.Width);
                break;
            case gui::HorizontalAlignment::Left:
            default:
                break;
            }

            float y = slotY;
            float height = desired.Height;
            switch (child->VerticalAlignment())
            {
            case gui::VerticalAlignment::Stretch:
                height = slotH;
                break;
            case gui::VerticalAlignment::Center:
                y = slotY + (slotH - desired.Height) * 0.5f;
                break;
            case gui::VerticalAlignment::Bottom:
                y = slotY + (slotH - desired.Height);
                break;
            case gui::VerticalAlignment::Top:
            default:
                break;
            }

            // 不超出可用槽
            width = std::min(width, slotW);
            height = std::min(height, slotH);

            // rect 相对容器内容区；LayoutOrigin() 是容器在根坐标系中的绝对位置，
            // 传入后子元素的 m_rootOrigin = 容器根坐标 + (x, y)，命中测试坐标正确
            child->Arrange(Rect{ x, y, width, height }, context.LayoutOrigin());
        }

        return finalSize;
    }

} // namespace gui
