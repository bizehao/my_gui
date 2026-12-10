#pragma once

#include "gui/Core/ContentControl.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace gui
{
    /// 容器控件：持有一组子元素，并作为 flex 容器参与 Yoga 布局。
    ///
    /// 参考 Microsoft.UI.Xaml.Controls.Panel 与 React Native 的 flex 容器：
    ///   * 自身不再挂载可替换的 Layout 插件，flex 属性直接坐在 Panel 上；
    ///   * 子元素按 Yoga 节点顺序参与主轴 / 交叉轴排布；
    ///   * 全局只有这一种布局模型（flex）。
    ///
    /// 必须在 UI 线程使用。
    class Panel final : public ContentControl
    {
    public:
        Panel();
        //==================== 子元素 ====================

        /// 添加子元素（已存在则忽略）；若 Panel 已挂载，会把该子元素视觉挂到自身视觉下
        void AddChild(std::shared_ptr<Control> child);
        /// 按指针移除子元素（释放其视觉父子关系）
        void RemoveChild(Control *child);
        /// 移除所有子元素
        void ClearChildren();
        /// 子元素数量
        std::size_t ChildCount() const noexcept;
        /// 按下标取子元素，越界返回 nullptr
        Control *GetChild(std::size_t index) const noexcept;

        /// 命中测试：后添加的子元素在上层优先命中，都不命中再测试自身
        Control *HitTest(Point pointInRoot) override;

        //==================== Flex 容器属性 ====================

        /// 主轴方向，默认 Column（与 React Native 一致）
        void FlexDirection(gui::FlexDirection value);
        gui::FlexDirection FlexDirection() const noexcept { return m_flexDirection; }

        /// 换行策略，默认 NoWrap
        void Wrap(FlexWrap value);
        FlexWrap Wrap() const noexcept { return m_wrap; }

        /// 主轴对齐，默认 Start
        void JustifyContent(FlexJustify value);
        FlexJustify JustifyContent() const noexcept { return m_justify; }

        /// 单行内交叉轴对齐，默认 Stretch
        void AlignItems(FlexAlign value);
        FlexAlign AlignItems() const noexcept { return m_alignItems; }

        /// 多行时行与行之间的对齐，默认 Start
        void AlignContent(FlexAlign value);
        FlexAlign AlignContent() const noexcept { return m_alignContent; }

        /// 行间距，默认 0
        void RowGap(float value);
        float RowGap() const noexcept { return m_rowGap; }

        /// 列间距，默认 0
        void ColumnGap(float value);
        float ColumnGap() const noexcept { return m_columnGap; }

        /// 叠加模式：所有子元素绝对定位并铺满容器（替代旧 FrameLayout）
        void Overlay(bool value);
        bool Overlay() const noexcept { return m_overlay; }

    protected:
        void ApplyContainerFlex(YGNodeRef node) override;

    private:
        std::vector<std::shared_ptr<Control>> m_children;

        gui::FlexDirection m_flexDirection = gui::FlexDirection::Column;
        FlexWrap m_wrap = FlexWrap::NoWrap;
        FlexJustify m_justify = FlexJustify::Start;
        FlexAlign m_alignItems = FlexAlign::Stretch;
        FlexAlign m_alignContent = FlexAlign::Start;
        float m_rowGap = 0.0f;
        float m_columnGap = 0.0f;
        bool m_overlay = false;
    };
} // namespace gui
