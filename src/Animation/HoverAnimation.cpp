#include "gui/Animation/HoverAnimation.h"

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>

#include <algorithm>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>

using winrt::Windows::Foundation::Numerics::float3;
using winrt::Windows::UI::Composition::Visual;

namespace gui
{
    namespace
    {
        struct Entry
        {
            std::weak_ptr<Control> owner; ///< 用于识别控件已销毁，防止指针复用串状态
            HoverAnimation::Settings settings;
        };

        /// 附加属性侧表：控件 -> 配置。只在 UI 线程访问。
        std::unordered_map<const Control *, Entry> &States()
        {
            static std::unordered_map<const Control *, Entry> states;
            return states;
        }

        /// 惰性清理已销毁控件的条目
        void PruneExpired()
        {
            auto &states = States();
            for (auto it = states.begin(); it != states.end();)
            {
                it = it->second.owner.expired() ? states.erase(it) : std::next(it);
            }
        }
    } // namespace

    void HoverAnimation::Set(Control &control, const Settings &settings)
    {
        Settings applied = settings;
        applied.scale = std::max(0.0f, applied.scale);
        applied.dampingRatio = std::clamp(applied.dampingRatio, 0.0f, 1.0f);
        if (applied.period.count() <= 0)
        {
            applied.period = std::chrono::milliseconds(60);
        }

        // scale 为 0 或 1 时没有动画意义，直接移除
        if (applied.scale <= 0.0f || applied.scale == 1.0f)
        {
            Clear(control);
            return;
        }

        PruneExpired();

        Entry entry;
        try
        {
            entry.owner = control.shared_from_this();
        }
        catch (const std::bad_weak_ptr &)
        {
            // 控件不是由 shared_ptr 持有（极少见）：退化为不校验生命周期
        }
        entry.settings = applied;
        States()[&control] = std::move(entry);

        // Control 只提供通用的伪类观察者接口，不知道 HoverAnimation 的存在
        control.SetPseudoClassObserver([](Control &c, PseudoClass value, bool on) {
            HandlePseudoClassChanged(c, value, on);
        });
    }

    void HoverAnimation::SetScale(Control &control, float scale)
    {
        Settings settings;
        settings.scale = scale;
        Set(control, settings);
    }

    std::optional<HoverAnimation::Settings> HoverAnimation::Get(const Control &control)
    {
        PruneExpired();
        const auto &states = States();
        const auto it = states.find(&control);
        if (it == states.end())
        {
            return std::nullopt;
        }
        return it->second.settings;
    }

    void HoverAnimation::Clear(Control &control)
    {
        States().erase(&control);
        control.SetPseudoClassObserver(nullptr);

        // 立即复位，避免停在放大状态
        const auto visual = control.GetVisual();
        if (visual)
        {
            if (const Visual chrome = visual.Parent())
            {
                chrome.Scale(float3{ 1.0f, 1.0f, 1.0f });
            }
        }
    }

    void HoverAnimation::HandlePseudoClassChanged(Control &control, PseudoClass value, bool on)
    {
        if (value != PseudoClass::PointerOver)
        {
            return;
        }
        const auto it = States().find(&control);
        if (it == States().end())
        {
            return;
        }
        Animate(control, on ? it->second.settings.scale : 1.0f, it->second.settings);
    }

    void HoverAnimation::Animate(Control &control, float scale, const Settings &settings)
    {
        // GetVisual() 是控件内容层的视觉；它的 Parent 是承载底色/边框/文本的 chrome 层，
        // 缩放它即可整体放大，不需要访问 Control 的私有视觉成员。
        const auto content = control.GetVisual();
        if (!content)
        {
            return;
        }
        const Visual target = content.Parent();
        if (!target)
        {
            return;
        }

        auto spring = target.Compositor().CreateSpringVector3Animation();
        spring.FinalValue(float3{ scale, scale, 1.0f });
        spring.DampingRatio(settings.dampingRatio);
        spring.Period(settings.period);
        target.StartAnimation(L"Scale", spring);
    }

} // namespace gui
