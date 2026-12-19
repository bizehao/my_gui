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
    ///   * 容器的 Flex 依赖属性在值变化时直接更新对应的 Yoga 样式；
    ///   * 子元素按 Yoga 节点顺序参与主轴 / 交叉轴排布；
    ///   * 全局只有这一种布局模型（flex）。
    ///
    /// 必须在 UI 线程使用。
    class Panel final : public ContentControl
    {
    public:
        Panel();

        //==================== Flex 容器依赖属性 ====================

        static const DependencyProperty& OverflowProperty();
        static const DependencyProperty& FlexDirectionProperty();
        static const DependencyProperty& WrapProperty();
        static const DependencyProperty& JustifyContentProperty();
        static const DependencyProperty& AlignItemsProperty();
        static const DependencyProperty& AlignContentProperty();
        static const DependencyProperty& RowGapProperty();
        static const DependencyProperty& ColumnGapProperty();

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

        //==================== 容器属性 ====================

        /// 子元素溢出处理，默认 Hidden；仅由 Panel 作为父节点应用。
        void Overflow(gui::Overflow value);
        gui::Overflow Overflow() const;

        //==================== Flex 容器属性 ====================

        /// 主轴方向，默认 Column（与 React Native 一致）
        void FlexDirection(gui::FlexDirection value);
        gui::FlexDirection FlexDirection() const;

        /// 换行策略，默认 NoWrap
        void Wrap(FlexWrap value);
        FlexWrap Wrap() const;

        /// 主轴对齐，默认 Start
        void JustifyContent(FlexJustify value);
        FlexJustify JustifyContent() const;

        /// 单行内交叉轴对齐，默认 Stretch
        void AlignItems(FlexAlign value);
        FlexAlign AlignItems() const;

        /// 多行时行与行之间的对齐，默认 Start
        void AlignContent(FlexAlign value);
        FlexAlign AlignContent() const;

        /// 行间距，默认 0
        void RowGap(float value);
        float RowGap() const;

        /// 列间距，默认 0
        void ColumnGap(float value);
        float ColumnGap() const;

        std::span<const std::shared_ptr<Control>> Children() const override;

    protected:
        /// 布局完成：子元素边框盒发生变化，命中索引需要重建
        void OnLayoutApplied() override;
        /// 子元素 ZIndex 变化：重排视觉叠放并让命中顺序失效
        void OnChildZIndexChanged(Control &child) override;

    private:
        /// 命中测试加速：按子元素边框盒建立的四叉树。
        /// 坐标与子元素 m_bounds 一致（Panel 内容区本地坐标），滚动平移不影响索引。
        class ChildQuadTree
        {
        public:
            /// 用一批子元素边框盒重建整棵树
            void Build(const std::vector<Rect> &rects);
            /// 收集包含 point 的子元素下标（重叠时返回多个，顺序不保证）
            void Query(Point point, std::vector<std::size_t> &out) const;

        private:
            struct Node
            {
                Rect bounds{};
                std::vector<std::size_t> items;
                std::unique_ptr<Node> children[4];
                bool leaf = true;
            };

            static constexpr int kMaxDepth = 10;              ///< 最大细分深度
            static constexpr std::size_t kLeafCapacity = 8;   ///< 单节点最多容纳的元素数
            static constexpr float kMinNodeSize = 8.0f;       ///< 小于该尺寸不再细分

            void Insert(Node &node, std::size_t index, int depth);
            void Subdivide(Node &node);
            static void QueryNode(const Node &node, Point point,
                                  const std::vector<Rect> &rects, std::vector<std::size_t> &out);
            static bool ContainsPoint(const Rect &rect, Point point) noexcept;
            static bool ContainsRect(const Rect &outer, const Rect &inner) noexcept;

            std::unique_ptr<Node> m_root;
            std::vector<Rect> m_rects; ///< 与子元素下标一一对应
        };

        /// 子元素数量达到该值时启用四叉树，少于该值线性扫描更快
        static constexpr std::size_t kSpatialIndexThreshold = 16;

        /// 布局 / 子元素变化后按需重建命中索引
        void RebuildSpatialIndexIfNeeded();

        /// 命中顺序（低 ZIndex 在前，同值按添加顺序）：从后往前遍历即从顶层到底层。
        /// 仅当存在非 0 ZIndex 时与添加顺序不同，构建一次后缓存。
        const std::vector<std::size_t> &HitOrder();
        /// 命中顺序缓存失效（子元素增删或 ZIndex 变化）
        void InvalidateHitOrder() noexcept { m_hitOrderDirty = true; }

        std::vector<std::shared_ptr<Control>> m_children;

        ChildQuadTree m_spatialIndex;
        bool m_spatialIndexDirty = true;
        std::vector<std::size_t> m_hitCandidates; ///< 查询候选缓冲，避免每次命中都分配
        std::vector<std::size_t> m_contentsChildren; ///< 无布局盒的子项需要递归命中
        std::vector<std::size_t> m_hitOrder;      ///< 按 ZIndex 排序的命中顺序
        bool m_hitOrderDirty = true;
    };
} // namespace gui
