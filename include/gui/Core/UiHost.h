#pragma once

#include <windows.h>

#include "gui/Core/Types.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

namespace gui
{
    class Control;
    class CompositionHost;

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
        /// 具体重排哪棵子树由宿主实现决定：主树宿主连带浮层（popup 位置依赖锚点坐标），
        /// 浮层（popup / tooltip）宿主只重排浮层。
        virtual void RequestLayout() = 0;

        /// 请求下一帧进行渲染。
        virtual void RequestRender() = 0;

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

        /// 底层窗口渲染宿主：Popup 等浮层机制需要拿到它来入栈 / 定位。
        /// 无窗口的测试宿主返回 nullptr。
        virtual CompositionHost* WindowHost() const noexcept { return nullptr; }

        virtual float GetDpiScale() const noexcept = 0;

        virtual UINT LogicalToPhysicalMap(UINT value) const noexcept = 0;
    };
} // namespace gui
