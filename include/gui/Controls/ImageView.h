#pragma once

#include "gui/Core/Control.h"

#include <d2d1_3.h>
#include <wrl.h>
#include <winrt/Windows.UI.Composition.h>

#include <string>

namespace gui
{
    /// 图片拉伸方式（对齐 WinUI 的 Stretch）。
    enum class Stretch
    {
        None,          ///< 原始大小居中，超出内容区的部分被裁剪
        Fill,          ///< 铺满内容区，不保持宽高比
        Uniform,       ///< 等比缩放到完全放得下（默认）
        UniformToFill, ///< 等比缩放到铺满内容区，超出部分被裁剪
    };

    /// 图片控件：显示位图（png / jpg / bmp / gif 首帧）或 SVG。
    ///
    ///   * Source 是文件路径：绝对路径直接用；相对路径优先按 exe 所在目录解析，
    ///     那里没有文件再按当前工作目录（与主题 XML 的 res/ 约定一致）。扩展名为
    ///     .svg 时走 Direct2D 的 SVG 文档，其余交给 WIC 解码；
    ///   * 尺寸：没有显式 Width / Height 时取图片自然尺寸（像素按 96 DPI 折算成 DIP），
    ///     两边都被约束时等比缩放到放得下；
    ///   * 绘制按 Stretch 把图片变换到内容区，位图用线性插值；
    ///   * 图片在第一次测量 / 绘制时惰性加载并缓存；D2D 设备重建（最后一个窗口关闭后
    ///     D2D::Dispose）会自动按新设备重新加载。
    ///
    /// 暂不支持：圆角 / 自定义裁剪（用父容器 CornerRadius + ClipToBounds）、九宫格、
    /// 动图逐帧播放、SVG 交互元素与着色。
    /// 必须在 UI 线程使用。
    class ImageView : public Control
    {
        /// rttr 反射支持：属性按名写入前需要运行期知道具体类型。
        RTTR_ENABLE(Control)

    public:
        static const DependencyProperty &SourceProperty();
        static const DependencyProperty &StretchProperty();

        ImageView();
        ~ImageView() override;

        ImageView(const ImageView &) = delete;
        ImageView &operator=(const ImageView &) = delete;

        //==================== 图片 ====================

        /// 图片路径；空字符串等价于不显示
        void Source(std::wstring value);
        std::wstring Source() const;

        /// 拉伸方式，默认 Uniform
        void Stretch(gui::Stretch value);
        gui::Stretch Stretch() const;

        //==================== 状态 ====================

        /// 图片自然尺寸（DIP）；未加载成功时为 {0, 0}
        Size NaturalSize() const noexcept { return m_natural; }

        /// 是否已成功加载
        bool HasImage() const noexcept { return m_loaded; }

        /// 最近一次加载失败的原因；成功时为空
        const std::wstring &LoadError() const noexcept { return m_error; }

    protected:
        Size MeasureOverride(const MeasureConstraints &constraints) override;
        bool HasIntrinsicSize() const noexcept override { return true; }
        void RenderOverride() override;

    private:
        /// 确保与当前 D2D 设备匹配的图片已加载；返回是否可用
        bool EnsureLoaded();
        /// 丢掉已加载的位图 / SVG（设备重建或换 Source 时）
        void ReleaseImage();

        std::wstring m_source;
        gui::Stretch m_stretch = gui::Stretch::Uniform;

        Microsoft::WRL::ComPtr<ID2D1Bitmap1> m_bitmap;   ///< 位图（栅格）
        Microsoft::WRL::ComPtr<ID2D1SvgDocument> m_svg;  ///< SVG 文档（矢量）
        Microsoft::WRL::ComPtr<ID2D1Device> m_device;    ///< 内容所属设备，用于检测设备重建
        Size m_natural{};
        std::wstring m_error;

        bool m_loaded = false;
        /// 记录加载尝试：同一设备、同一 Source 失败过就不再重复读盘
        bool m_attempted = false;
        std::wstring m_attemptedSource;

        winrt::Windows::UI::Composition::CompositionDrawingSurface m_surface{ nullptr };
    };
} // namespace gui