#pragma once

// 动画集合（对齐 Android AnimatorSet）：把多个动画按并排 / 顺序 / 依赖关系编排播放。
//
//   // 同时播放
//   auto set = AnimatorSet::PlayTogether({a, b});
//
//   // 顺序播放
//   auto set = AnimatorSet::PlaySequentially({a, b, c});
//
//   // 依赖式编排（同 Android AnimatorSet.Builder）
//   set->Play(a).With(b).Before(c);   // a、b 同时开始，c 在两者都结束后开始
//   set->Play(d).After(a);            // d 在 a 结束后开始
//   set->Start();
//
// 子动画由集合统一驱动，不需要（也不应该）单独 Start()。
// 排期按各子动画的 TotalDuration 预先算好起始时间；无限循环的子动画会让集合一直运行。

#include "gui/Animation/Animator.h"

#include <initializer_list>
#include <memory>
#include <vector>

namespace gui
{
    class AnimatorSet : public Animator
    {
    public:
        /// 一组同时开始的动画；整组等 afterGroups 全部结束才启动
        struct Group
        {
            std::vector<std::shared_ptr<Animator>> animators;
            std::vector<int> afterGroups;
        };

        /// 依赖构建器：记住当前分组，继续 With / Before / After
        class Builder
        {
        public:
            Builder(AnimatorSet *set, int group)
                : m_set(set)
                , m_group(group)
            {
            }

            /// 与当前分组同时开始
            Builder &With(std::shared_ptr<Animator> animator);
            /// 指定动画接在当前分组之后开始
            Builder &Before(std::shared_ptr<Animator> animator);
            /// 当前分组接在指定动画之后开始
            Builder &After(std::shared_ptr<Animator> animator);

        private:
            AnimatorSet *m_set = nullptr;
            int m_group = -1;
        };

        AnimatorSet();
        ~AnimatorSet() override;

        //==================== 常用编排 ====================

        static std::shared_ptr<AnimatorSet> PlayTogether(std::initializer_list<std::shared_ptr<Animator>> animators);
        static std::shared_ptr<AnimatorSet> PlaySequentially(std::initializer_list<std::shared_ptr<Animator>> animators);
        static std::shared_ptr<AnimatorSet> PlaySequentially(const std::vector<std::shared_ptr<Animator>> &animators);

        /// 返回以 animator 所在分组为起点的构建器；animator 还没加入时新建分组
        Builder Play(std::shared_ptr<Animator> animator);

        //==================== Animator ====================

        void Start() override;
        void Cancel() override;
        void End() override;
        bool IsRunning() const noexcept override { return m_running; }
        bool IsStarted() const noexcept override { return m_started; }
        void Advance(long long deltaMs) override;
        long long TotalDuration() const noexcept override;

        /// 已编排的分组（诊断 / 测试用）
        const std::vector<Group> &Groups() const noexcept { return m_groups; }

    private:
        struct Item
        {
            std::shared_ptr<Animator> animator;
            long long start = 0;
            long long lastLocal = 0;
            bool started = false;
            bool finished = false;
        };

        void StartContained() override;
        void StartInternal(bool registerClock);
        /// 返回动画所在分组；未加入返回 -1
        int FindGroup(const Animator *animator) const;
        /// 新建分组（animator 可为空），返回分组索引
        int AddGroup(std::shared_ptr<Animator> animator);
        /// 把动画放进指定分组；已在别的分组时返回其现有分组
        int AddToGroup(int group, std::shared_ptr<Animator> animator);
        /// 计算每个分组的起始时间，返回整组总时长
        long long BuildSchedule(std::vector<long long> &starts) const;
        long long GroupDuration(int group) const;
        bool AllFinished() const noexcept;

        std::vector<Group> m_groups;
        std::vector<Item> m_items;
        long long m_elapsed = 0;
        bool m_running = false;
        bool m_started = false;
    };
} // namespace gui
