#include "gui/Animation/AnimatorSet.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <utility>

namespace gui
{
    namespace
    {
        /// 无限循环子动画的饱和上限：避免排期加法溢出
        constexpr long long kInfinite = std::numeric_limits<long long>::max() / 8;

        long long SaturatingAdd(long long a, long long b)
        {
            if (a >= kInfinite - b)
            {
                return kInfinite;
            }
            return a + b;
        }
    } // namespace

    AnimatorSet::AnimatorSet() = default;
    AnimatorSet::~AnimatorSet() = default;

    //====================================================================
    // 编排
    //====================================================================

    std::shared_ptr<AnimatorSet> AnimatorSet::PlayTogether(
        std::initializer_list<std::shared_ptr<Animator>> animators)
    {
        auto set = std::make_shared<AnimatorSet>();
        const int group = set->AddGroup(nullptr);
        for (const auto &animator : animators)
        {
            set->AddToGroup(group, animator);
        }
        return set;
    }

    std::shared_ptr<AnimatorSet> AnimatorSet::PlaySequentially(
        std::initializer_list<std::shared_ptr<Animator>> animators)
    {
        return PlaySequentially(std::vector<std::shared_ptr<Animator>>(animators));
    }

    std::shared_ptr<AnimatorSet> AnimatorSet::PlaySequentially(
        const std::vector<std::shared_ptr<Animator>> &animators)
    {
        auto set = std::make_shared<AnimatorSet>();
        int previous = -1;
        for (const auto &animator : animators)
        {
            const int group = set->AddGroup(animator);
            if (previous >= 0)
            {
                set->m_groups[group].afterGroups.push_back(previous);
            }
            previous = group;
        }
        return set;
    }

    AnimatorSet::Builder AnimatorSet::Play(std::shared_ptr<Animator> animator)
    {
        int group = FindGroup(animator.get());
        if (group < 0)
        {
            group = AddGroup(std::move(animator));
        }
        return Builder(this, group);
    }

    AnimatorSet::Builder &AnimatorSet::Builder::With(std::shared_ptr<Animator> animator)
    {
        m_set->AddToGroup(m_group, std::move(animator));
        return *this;
    }

    AnimatorSet::Builder &AnimatorSet::Builder::Before(std::shared_ptr<Animator> animator)
    {
        // 当前分组在 animator 之前：animator 所在分组等当前分组结束
        int target = m_set->FindGroup(animator.get());
        if (target < 0)
        {
            target = m_set->AddGroup(std::move(animator));
        }
        m_set->m_groups[target].afterGroups.push_back(m_group);
        return *this;
    }

    AnimatorSet::Builder &AnimatorSet::Builder::After(std::shared_ptr<Animator> animator)
    {
        // 当前分组在 animator 之后：当前分组等 animator 所在分组结束
        int dependency = m_set->FindGroup(animator.get());
        if (dependency < 0)
        {
            dependency = m_set->AddGroup(std::move(animator));
        }
        m_set->m_groups[m_group].afterGroups.push_back(dependency);
        return *this;
    }

    int AnimatorSet::AddGroup(std::shared_ptr<Animator> animator)
    {
        Group group;
        if (animator)
        {
            group.animators.push_back(std::move(animator));
        }
        m_groups.push_back(std::move(group));
        return static_cast<int>(m_groups.size()) - 1;
    }

    int AnimatorSet::AddToGroup(int group, std::shared_ptr<Animator> animator)
    {
        if (!animator)
        {
            return group;
        }
        const int existing = FindGroup(animator.get());
        if (existing >= 0)
        {
            return existing;
        }
        if (group < 0 || group >= static_cast<int>(m_groups.size()))
        {
            return AddGroup(std::move(animator));
        }
        m_groups[group].animators.push_back(std::move(animator));
        return group;
    }

    int AnimatorSet::FindGroup(const Animator *animator) const
    {
        if (!animator)
        {
            return -1;
        }
        for (std::size_t g = 0; g < m_groups.size(); ++g)
        {
            for (const auto &item : m_groups[g].animators)
            {
                if (item.get() == animator)
                {
                    return static_cast<int>(g);
                }
            }
        }
        return -1;
    }

    //====================================================================
    // 排期
    //====================================================================

    long long AnimatorSet::GroupDuration(int group) const
    {
        long long longest = 0;
        for (const auto &animator : m_groups[group].animators)
        {
            if (animator)
            {
                longest = std::max(longest, animator->TotalDuration());
            }
        }
        return longest;
    }

    long long AnimatorSet::BuildSchedule(std::vector<long long> &starts) const
    {
        const int count = static_cast<int>(m_groups.size());
        starts.assign(count, 0);
        if (count == 0)
        {
            return 0;
        }

        // 0 = 未处理，1 = 处理中（用于检测环依赖），2 = 已完成
        std::vector<int> state(count, 0);
        std::function<long long(int)> endOf;

        std::function<long long(int)> startOf = [&](int group) -> long long
        {
            if (state[group] == 2)
            {
                return starts[group];
            }
            if (state[group] == 1)
            {
                // 环依赖：忽略这条边，避免无限递归
                return 0;
            }

            state[group] = 1;
            long long start = 0;
            for (const int dependency : m_groups[group].afterGroups)
            {
                if (dependency >= 0 && dependency < count && dependency != group)
                {
                    start = std::max(start, endOf(dependency));
                }
            }
            starts[group] = start;
            state[group] = 2;
            return start;
        };

        endOf = [&](int group) -> long long
        {
            return SaturatingAdd(startOf(group), GroupDuration(group));
        };

        long long total = 0;
        for (int group = 0; group < count; ++group)
        {
            total = std::max(total, endOf(group));
        }
        return total;
    }

    long long AnimatorSet::TotalDuration() const noexcept
    {
        std::vector<long long> starts;
        return BuildSchedule(starts);
    }

    //====================================================================
    // 播放控制
    //====================================================================

    void AnimatorSet::Start()
    {
        StartInternal(true);
    }

    void AnimatorSet::StartContained()
    {
        StartInternal(false);
    }

    void AnimatorSet::StartInternal(bool registerClock)
    {
        if (m_groups.empty())
        {
            return;
        }

        if (m_running)
        {
            Cancel();
        }

        std::vector<long long> starts;
        const long long total = BuildSchedule(starts);

        m_items.clear();
        for (std::size_t group = 0; group < m_groups.size(); ++group)
        {
            for (const auto &animator : m_groups[group].animators)
            {
                if (!animator)
                {
                    continue;
                }
                Item item;
                item.animator = animator;
                item.start = starts[group];
                m_items.push_back(std::move(item));
            }
        }

        m_elapsed = 0;
        m_running = true;
        m_started = true;

        NotifyStart();

        if (registerClock && !RegisterWithClock())
        {
            // 没有帧时钟：把整组动画直接推到终点
            for (auto &item : m_items)
            {
                if (!item.started)
                {
                    item.started = true;
                    item.animator->StartContained();
                    if (!item.animator->IsRunning())
                    {
                        item.finished = true;
                    }
                }
            }
            Advance(total + 1);
            return;
        }

        // 起始时间为 0 的子动画立即开始，不必等下一帧
        for (auto &item : m_items)
        {
            if (item.start <= 0)
            {
                item.started = true;
                item.animator->StartContained();
                if (!item.animator->IsRunning())
                {
                    item.finished = true;
                }
            }
        }

        if (!m_running)
        {
            // onStart 里取消了集合
            return;
        }

        if (AllFinished())
        {
            m_running = false;
            m_started = false;
            UnregisterFromClock();
            NotifyEnd();
        }
    }

    void AnimatorSet::Cancel()
    {
        if (!m_running)
        {
            return;
        }

        m_running = false;
        m_started = false;
        UnregisterFromClock();

        // 拷一份再取消：子动画的 onCancel 里可能重启 / 改动集合
        std::vector<std::shared_ptr<Animator>> children;
        children.reserve(m_items.size());
        for (const auto &item : m_items)
        {
            if (item.animator)
            {
                children.push_back(item.animator);
            }
        }
        for (const auto &child : children)
        {
            child->Cancel();
        }
        NotifyCancel();
    }

    void AnimatorSet::End()
    {
        if (!m_running)
        {
            return;
        }

        m_running = false;
        m_started = false;
        UnregisterFromClock();

        std::vector<std::shared_ptr<Animator>> children;
        children.reserve(m_items.size());
        for (const auto &item : m_items)
        {
            if (item.animator)
            {
                children.push_back(item.animator);
            }
        }
        for (const auto &child : children)
        {
            child->End();
        }
        NotifyEnd();
    }

    void AnimatorSet::Advance(long long deltaMs)
    {
        if (!m_running)
        {
            return;
        }

        if (deltaMs > 0)
        {
            m_elapsed += deltaMs;
        }

        for (auto &item : m_items)
        {
            if (item.finished || !item.animator)
            {
                continue;
            }

            const long long local = m_elapsed - item.start;
            if (local < 0)
            {
                continue;
            }

            if (!item.started)
            {
                item.started = true;
                item.animator->StartContained();
                if (!item.animator->IsRunning())
                {
                    // 目标已销毁 / 空动画：直接算作完成，避免集合卡住
                    item.finished = true;
                    continue;
                }
            }

            const long long childDelta = local - item.lastLocal;
            item.lastLocal = local;
            if (childDelta > 0)
            {
                item.animator->Advance(childDelta);
            }

            if (!item.animator->IsRunning())
            {
                item.finished = true;
            }
        }

        if (!m_running)
        {
            // 子动画的回调里取消了整个集合
            return;
        }

        if (AllFinished())
        {
            m_running = false;
            m_started = false;
            UnregisterFromClock();
            NotifyEnd();
        }
    }

    bool AnimatorSet::AllFinished() const noexcept
    {
        for (const auto &item : m_items)
        {
            if (item.animator && !item.finished)
            {
                return false;
            }
        }
        return true;
    }
} // namespace gui
