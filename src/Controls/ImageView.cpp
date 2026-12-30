#include "gui/Controls/ImageView.h"

#include "gui/Rendering/D2D.h"

#include <d2d1helper.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <string_view>
#include <vector>

namespace gui
{
    using Microsoft::WRL::ComPtr;

    namespace
    {
        /// 进程级 WIC 工厂：只负责把文件解码成 IWICBitmapSource，与 D2D 设备无关
        IWICImagingFactory *WicFactory()
        {
            static ComPtr<IWICImagingFactory> factory = []
            {
                ComPtr<IWICImagingFactory> created;
                ::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(created.GetAddressOf()));
                return created;
            }();
            return factory.Get();
        }

        /// 相对路径按 exe 目录解析（那里没有就保持原样，退回当前工作目录）：
        /// XML / DSL 里写 "icon.svg" 就能直接命中随程序发布的资源。
        std::wstring ResolveAssetPath(const std::wstring &path)
        {
            if (path.empty() || path[0] == L'\\' || path[0] == L'/' || path.find(L':') != std::wstring::npos)
            {
                return path;
            }

            wchar_t buffer[MAX_PATH]{};
            const DWORD length = ::GetModuleFileNameW(nullptr, buffer, MAX_PATH);
            if (length == 0 || length >= MAX_PATH)
            {
                return path;
            }

            std::wstring candidate(buffer, length);
            const size_t slash = candidate.find_last_of(L"\\/");
            if (slash == std::wstring::npos)
            {
                return path;
            }
            candidate.resize(slash + 1);
            candidate += path;
            return ::GetFileAttributesW(candidate.c_str()) == INVALID_FILE_ATTRIBUTES ? path : candidate;
        }

        /// 扩展名是否 .svg（大小写不敏感）
        bool HasSvgExtension(const std::wstring &path)
        {
            constexpr std::wstring_view suffix = L".svg";
            if (path.size() <= suffix.size())
            {
                return false;
            }
            std::wstring tail = path.substr(path.size() - suffix.size());
            std::transform(tail.begin(), tail.end(), tail.begin(),
                           [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
            return tail == suffix;
        }

        bool ReadAllBytes(const std::wstring &path, std::vector<BYTE> &bytes)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
            {
                return false;
            }
            file.seekg(0, std::ios::end);
            const std::streamoff size = file.tellg();
            if (size <= 0)
            {
                return false;
            }
            file.seekg(0, std::ios::beg);
            bytes.resize(static_cast<size_t>(size));
            file.read(reinterpret_cast<char *>(bytes.data()), size);
            return file.good();
        }

        /// 字节 → COM 内存流（Direct2D 的 SVG 接口只接受 IStream）
        ComPtr<IStream> StreamOf(const std::vector<BYTE> &bytes)
        {
            ComPtr<IStream> stream;
            if (FAILED(::CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf())))
            {
                return nullptr;
            }
            ULONG written = 0;
            if (FAILED(stream->Write(bytes.data(), static_cast<ULONG>(bytes.size()), &written)))
            {
                return nullptr;
            }
            LARGE_INTEGER begin{};
            stream->Seek(begin, STREAM_SEEK_SET, nullptr);
            return stream;
        }

        /// 按 Stretch 把图片自然尺寸映射到内容区（居中）
        D2D1_RECT_F FitRect(gui::Stretch mode, float width, float height, Size natural)
        {
            if (natural.Width <= 0.0f || natural.Height <= 0.0f)
            {
                return D2D1::RectF(0.0f, 0.0f, width, height);
            }

            float drawWidth = natural.Width;
            float drawHeight = natural.Height;
            switch (mode)
            {
            case gui::Stretch::Fill:
                drawWidth = width;
                drawHeight = height;
                break;
            case gui::Stretch::None:
                break;
            case gui::Stretch::Uniform:
            case gui::Stretch::UniformToFill:
            {
                const float scaleX = width / natural.Width;
                const float scaleY = height / natural.Height;
                const float scale = mode == gui::Stretch::Uniform
                                        ? std::min(scaleX, scaleY)
                                        : std::max(scaleX, scaleY);
                drawWidth = natural.Width * scale;
                drawHeight = natural.Height * scale;
                break;
            }
            }

            const float left = (width - drawWidth) * 0.5f;
            const float top = (height - drawHeight) * 0.5f;
            return D2D1::RectF(left, top, left + drawWidth, top + drawHeight);
        }
    } // namespace

    //====================================================================
    // 依赖属性
    //====================================================================

    const DependencyProperty &ImageView::SourceProperty()
    {
        static const auto p = DependencyProperty::Register<std::wstring, ImageView>(L"Source", std::wstring{},
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<ImageView &>(d);
                c.m_source = c.GetValue<std::wstring>(SourceProperty());
                // 换图片：丢掉旧内容，重新允许读盘
                c.ReleaseImage();
                c.m_attempted = false;
                c.InvalidateMeasure();
                c.InvalidateRender();
            });
        return p;
    }

    const DependencyProperty &ImageView::StretchProperty()
    {
        static const auto p = DependencyProperty::Register<gui::Stretch, ImageView>(L"Stretch", gui::Stretch::Uniform,
            [](DependencyObject &d, const DependencyPropertyChangedEventArgs &) {
                auto &c = static_cast<ImageView &>(d);
                c.m_stretch = c.GetValue<gui::Stretch>(StretchProperty());
                c.InvalidateRender();
            });
        return p;
    }

    ImageView::ImageView() = default;

    ImageView::~ImageView() = default;

    //====================================================================
    // 属性
    //====================================================================

    void ImageView::Source(std::wstring value)
    {
        SetValue(SourceProperty(), value);
    }

    std::wstring ImageView::Source() const
    {
        return GetValue<std::wstring>(SourceProperty());
    }

    void ImageView::Stretch(gui::Stretch value)
    {
        SetValue(StretchProperty(), value);
    }

    gui::Stretch ImageView::Stretch() const
    {
        return GetValue<gui::Stretch>(StretchProperty());
    }

    //====================================================================
    // Measure
    //====================================================================

    Size ImageView::MeasureOverride(const MeasureConstraints &constraints)
    {
        if (!EnsureLoaded())
        {
            return Size{};
        }

        const Size natural = m_natural;
        if (natural.Width <= 0.0f || natural.Height <= 0.0f)
        {
            return Size{};
        }

        // 两边都被父级约束时等比缩到放得下；只约束一边则返回自然尺寸，交给 Yoga 处理
        const float availWidth = constraints.Available.Width;
        const float availHeight = constraints.Available.Height;
        const bool boundedWidth = constraints.WidthMode != MeasureMode::Undefined
                                  && std::isfinite(availWidth) && availWidth > 0.0f;
        const bool boundedHeight = constraints.HeightMode != MeasureMode::Undefined
                                   && std::isfinite(availHeight) && availHeight > 0.0f;
        if (boundedWidth && boundedHeight)
        {
            const float scale = std::min(availWidth / natural.Width, availHeight / natural.Height);
            if (scale < 1.0f)
            {
                return Size{ natural.Width * scale, natural.Height * scale };
            }
        }
        return natural;
    }

    //====================================================================
    // Render
    //====================================================================

    void ImageView::RenderOverride()
    {
        const Size content = ContentSize();
        if (content.Width <= 0.0f || content.Height <= 0.0f)
        {
            return;
        }
        // 设备可能刚重建过，绘制前再确认一次内容
        if (!EnsureLoaded())
        {
            return;
        }

        D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, content.Width, content.Height, DpiScale());
        if (!draw)
        {
            return;
        }

        const D2D1_RECT_F dest = FitRect(m_stretch, content.Width, content.Height, m_natural);
        // None / UniformToFill 会超出内容区，统一裁剪
        draw->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, content.Width, content.Height),
                                  D2D1_ANTIALIAS_MODE_ALIASED);

        if (m_bitmap)
        {
            draw->DrawBitmap(m_bitmap.Get(), dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        }
        else if (m_svg)
        {
            ComPtr<ID2D1DeviceContext5> context5;
            if (SUCCEEDED(draw.Context()->QueryInterface(IID_PPV_ARGS(context5.GetAddressOf()))))
            {
                const float scaleX = (dest.right - dest.left) / m_natural.Width;
                const float scaleY = (dest.bottom - dest.top) / m_natural.Height;
                // 必须叠加在 SurfaceDrawScope 已有的变换之上（含 DPI 缩放与图集平移）：
                // 直接 SetTransform 会把内容画到图集原点，控件里就什么都看不到。
                D2D1_MATRIX_3X2_F saved{};
                context5->GetTransform(&saved);
                const auto transform = D2D1::Matrix3x2F::Scale(scaleX, scaleY)
                                       * D2D1::Matrix3x2F::Translation(dest.left, dest.top);
                context5->SetTransform(transform * saved);
                context5->DrawSvgDocument(m_svg.Get());
                context5->SetTransform(saved);
            }
        }

        draw->PopAxisAlignedClip();
    }

    //====================================================================
    // 加载
    //====================================================================

    bool ImageView::EnsureLoaded()
    {
        if (m_source.empty())
        {
            ReleaseImage();
            return false;
        }

        ID2D1Device *device = D2D::Get().Resources().d2dDevice.Get();
        if (!device)
        {
            return false;
        }
        // 设备重建后旧的位图 / SVG 都不能再用
        if (m_loaded && m_device.Get() == device)
        {
            return true;
        }
        // 同一设备、同一 Source 已经失败过：不要每次布局都去读盘
        if (m_attempted && m_device.Get() == device && m_attemptedSource == m_source)
        {
            return false;
        }

        ReleaseImage();
        m_attempted = true;
        m_attemptedSource = m_source;
        m_device = device;

        // 相对路径优先按 exe 目录解析（见 ResolveAssetPath）
        const std::wstring path = ResolveAssetPath(m_source);

        ID2D1DeviceContext *d2dContext = D2D::Get().Resources().d2dContext.Get();
        if (!d2dContext)
        {
            m_error = L"D2D 设备上下文未就绪";
            return false;
        }

        if (HasSvgExtension(m_source))
        {
            // SVG 文档由 ID2D1DeviceContext5 创建（Win10 1703+）
            ComPtr<ID2D1DeviceContext5> context5;
            if (FAILED(d2dContext->QueryInterface(IID_PPV_ARGS(context5.GetAddressOf()))))
            {
                m_error = L"当前系统不支持 Direct2D SVG（需要 Windows 10 1703 及以上）";
                return false;
            }

            std::vector<BYTE> bytes;
            if (!ReadAllBytes(path, bytes))
            {
                m_error = L"读不到 SVG 文件：" + path;
                return false;
            }
            ComPtr<IStream> stream = StreamOf(bytes);
            if (!stream)
            {
                m_error = L"创建 SVG 内存流失败";
                return false;
            }

            // 视口传 {0,0}：由文档按根元素的 width/height / viewBox 推导自然尺寸
            ComPtr<ID2D1SvgDocument> document;
            HRESULT hr = context5->CreateSvgDocument(stream.Get(), D2D1::SizeF(0.0f, 0.0f), document.GetAddressOf());
            if (FAILED(hr) || !document)
            {
                // 少数实现不接受空视口，退回一个默认尺寸再试
                document.Reset();
                LARGE_INTEGER begin{};
                stream->Seek(begin, STREAM_SEEK_SET, nullptr);
                hr = context5->CreateSvgDocument(stream.Get(), D2D1::SizeF(100.0f, 100.0f), document.GetAddressOf());
                if (FAILED(hr) || !document)
                {
                    m_error = L"SVG 解析失败：" + path;
                    return false;
                }
            }

            // Direct2D 不会自己从 SVG 里推导尺寸：视口传 {0,0} 时固定按 100x100。
            // 因此先读根元素的 width / height，没有再读 viewBox，最后才兜底 100x100，
            // 并把文档视口对齐到该尺寸 —— 绘制时只需按「自然尺寸 → 目标矩形」缩放。
            Size natural{};
            ComPtr<ID2D1SvgElement> root;
            document->GetRoot(root.GetAddressOf());
            if (root)
            {
                D2D1_SVG_LENGTH width{};
                D2D1_SVG_LENGTH height{};
                if (SUCCEEDED(root->GetAttributeValue(L"width", &width))
                    && SUCCEEDED(root->GetAttributeValue(L"height", &height))
                    && width.value > 0.0f && height.value > 0.0f)
                {
                    natural = Size{ width.value, height.value };
                }
                else
                {
                    D2D1_SVG_VIEWBOX viewbox{};
                    if (SUCCEEDED(root->GetAttributeValue(L"viewBox", D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX,
                                                          &viewbox, sizeof(viewbox)))
                        && viewbox.width > 0.0f && viewbox.height > 0.0f)
                    {
                        natural = Size{ viewbox.width, viewbox.height };
                    }
                }
            }
            if (natural.Width <= 0.0f || natural.Height <= 0.0f)
            {
                natural = Size{ 100.0f, 100.0f };
            }
            document->SetViewportSize(D2D1::SizeF(natural.Width, natural.Height));

            m_svg = document;
            m_natural = natural;
            m_loaded = true;
            m_error.clear();
            return true;
        }

        IWICImagingFactory *wic = WicFactory();
        if (!wic)
        {
            m_error = L"WIC 不可用（缺少 COM 初始化？）";
            return false;
        }

        ComPtr<IWICBitmapDecoder> decoder;
        HRESULT hr = wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                    WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf());
        if (FAILED(hr) || !decoder)
        {
            m_error = L"打不开图片文件：" + path;
            return false;
        }

        ComPtr<IWICBitmapFrameDecode> frame;
        hr = decoder->GetFrame(0, frame.GetAddressOf());
        if (FAILED(hr) || !frame)
        {
            m_error = L"解不出图片首帧：" + path;
            return false;
        }

        // 统一转成 32bpp 预乘 BGRA，避免 CreateBitmapFromWicBitmap 遇到少见格式失败
        ComPtr<IWICFormatConverter> converter;
        hr = wic->CreateFormatConverter(converter.GetAddressOf());
        if (SUCCEEDED(hr) && converter)
        {
            hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                       nullptr, 0.0f, WICBitmapPaletteTypeCustom);
            if (FAILED(hr))
            {
                converter.Reset();
            }
        }

        ComPtr<ID2D1Bitmap1> bitmap;
        hr = d2dContext->CreateBitmapFromWicBitmap(converter ? static_cast<IWICBitmapSource *>(converter.Get())
                                                             : static_cast<IWICBitmapSource *>(frame.Get()),
                                                   nullptr, bitmap.GetAddressOf());
        if (FAILED(hr) || !bitmap)
        {
            m_error = L"创建 D2D 位图失败：" + path;
            return false;
        }

        m_bitmap = bitmap;
        m_natural = Size{ bitmap->GetSize().width, bitmap->GetSize().height };
        m_loaded = true;
        m_error.clear();
        return true;
    }

    void ImageView::ReleaseImage()
    {
        m_bitmap.Reset();
        m_svg.Reset();
        m_device.Reset();
        m_natural = Size{};
        m_loaded = false;
    }
} // namespace gui