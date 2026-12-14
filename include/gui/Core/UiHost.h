#pragma once

#include <windows.h>
#include <cstdint>
#include <functional>

#include "gui/Core/Types.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    class Control;

    /// 渲染宿主接口：为控件提供合成器、根视觉以及布局/渲染请求入口。
    ///
    /// 控件通过 Attach(UiHost*) 挂到宿主上；控件自身不创建 Compositor，
    /// 统一由宿主提供，便于无窗口场景（测试）和真实窗口共用同一套控件逻辑。
    ///
    /// 输入事件（键盘 / IME / 窗口焦点）也从这里分发 —— 窗口宿主实现它，
    /// 测试宿主可以返回 nullptr / 空实现。
    class UiHost
    {
    public:
        virtual ~UiHost() = default;

        /// 请求下一帧进行布局。
        virtual void RequestLayout() = 0;

        /// 请求下一帧进行渲染。
        virtual void RequestRender() = 0;

        /// 注册周期性回调（intervalMs 毫秒），返回定时器 id；0 表示宿主不支持或注册失败。
        /// 供需要自走时的控件（如 Clock、TextBox 光标闪烁）在 OnAttached / OnDetached 里成对使用。
        /// 默认实现不提供定时器，无窗口的测试宿主无需关心。
        virtual uintptr_t RegisterTimer(uint32_t /*intervalMs*/, std::function<void()> /*callback*/) = 0;

        /// 注销 RegisterTimer 返回的定时器。
        virtual void UnregisterTimer(uintptr_t /*id*/) = 0;

        /// 把根坐标系中的 DIP 点转换为物理像素屏幕坐标。
        /// 无窗口的测试宿主默认原样返回（即仍视为根坐标）。
        virtual Point ClientToScreen(Point point) const noexcept = 0;

        /// 宿主窗口句柄。无窗口宿主返回 nullptr。IME、SetFocus、SetCapture 都要用它。
        virtual HWND HostHandle() const noexcept = 0;

        /// 登记"当前接收键盘/IME输入的控件"。TextBox 等输入控件 focus() 时调用，
        /// blur() 或被别的输入控件抢占时自动解除。
        /// 宿主只做登记与派发，焦点视觉（光标闪烁、高亮边框等）由控件自己维护。
        virtual void SetKeyboardTarget(Control* ctl) = 0;

        /// 控件（及其子树）即将从视觉树摘下：宿主必须清掉仍指向它的裸指针缓存
        /// （悬停 / 按下 / 键盘 / 调试高亮目标），否则下一次鼠标移动会解引用已销毁的控件。
        /// 默认实现为空，无窗口的测试宿主无需关心。
        virtual void OnControlDetached(Control& /*control*/) {}

        virtual float GetDpiScale() const noexcept = 0;

        virtual UINT LogicalToPhysicalMap(UINT value) const noexcept = 0;
    };
} // namespace gui
