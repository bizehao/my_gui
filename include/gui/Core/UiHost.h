#pragma once

#include <cstdint>
#include <functional>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    /// 渲染宿主接口：为控件提供合成器、根视觉以及布局/渲染请求入口。
    ///
    /// 控件通过 Attach(UiHost*) 挂到宿主上；控件自身不创建 Compositor，
    /// 统一由宿主提供，便于无窗口场景（测试）和真实窗口共用同一套控件逻辑。
    class UiHost
    {
    public:
        virtual ~UiHost() = default;

        /// 请求下一帧进行布局。
        virtual void RequestLayout() = 0;

        /// 请求下一帧进行渲染。
        virtual void RequestRender() = 0;

        /// 注册周期性回调（intervalMs 毫秒），返回定时器 id；0 表示宿主不支持或注册失败。
        /// 供需要自走时的控件（如 Clock）在 OnAttached / OnDetached 里成对使用。
        /// 默认实现不提供定时器，无窗口的测试宿主无需关心。
        virtual uintptr_t RegisterTimer(uint32_t /*intervalMs*/, std::function<void()> /*callback*/) = 0;

        /// 注销 RegisterTimer 返回的定时器。
        virtual void UnregisterTimer(uintptr_t /*id*/) = 0;

        /// 把根坐标系（窗口客户区）中的点转换为屏幕坐标。
        /// 无窗口的测试宿主默认原样返回（即仍视为根坐标）。
        virtual Point ClientToScreen(Point point) const noexcept = 0;
    };
} // namespace gui
