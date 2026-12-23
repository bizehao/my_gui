#pragma once

#include "gui/Core/Types.h"
#include "GlassMaterial.h"
#include <functional>
#include <optional>

struct ID2D1DeviceContext;

namespace gui
{
    class Control;

    /// 绘制容器的背景（DIP 坐标）。回调只绘制，不调用 BeginDraw / EndDraw。
    using GlassPainter = std::function<void(ID2D1DeviceContext*, Size)>;

    /// 可选接口。滑块、开关只在滑钮上方绘制透镜，坐标相对于控件左上角。
    struct GlassThumbProvider
    {
        virtual std::optional<Rect> GlassThumb() const = 0;
    protected:
        ~GlassThumbProvider() = default;
    };

    /// Kit 玻璃附加行为。配置随控件存活，合成资源只在挂载期间持有。
    class Glass final
    {
    public:
        static void Set(Control& control, GlassMaterial material = {});
        static void Clear(Control& control);
        static std::optional<GlassMaterial> Get(const Control& control);
        static bool HasRefraction(const Control& control);

        static void SetBackdrop(Control& control, GlassPainter painter);
        static void RefreshBackdrop(Control& control);
        /// 手动修改样式或视觉滚动偏移后，安排下一帧同步。
        static void Invalidate(Control& control);

        /// Internal renderer entry point used by glass controls.
        static void Sync(Control& control, float dpi, Color background);
        static void Detach(Control& control);
        static void SetPointer(Control& control, Point root);

    private:
    };
}
