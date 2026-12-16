#pragma once
#include <d2d1_1.h>
#include <dwrite_3.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <winrt/Windows.UI.Composition.h>

namespace gui {
	/// 进程级 D2D / D3D / DWrite 设备。
	///
	/// 参考 FUI（fredemmott/FUI）Direct2DRenderer::DeviceResources 的组织方式：
	///   * D3D11 设备 / 上下文、D2D 工厂 / 设备 / 设备上下文收进一个 DeviceResources，
	///     整个进程共用一份，不再散落在单例的公开字段里；
	///   * CompositionGraphicsDevice 按 Compositor 缓存 —— 之前每次 CreateDrawingSurface
	///     都新建一个，等于每画一个控件就再造一套合成设备；
	///   * 控件绘制统一走 SurfaceDrawScope（RAII）：创建 / 缩放绘制表面、BeginDraw / EndDraw、
	///     平移到表面实际内存位置、擦透明，都收敛在一处，控件只写真正的绘制代码。
	///
	/// 设备惰性创建：第一次调用 Init/Get 时才建，启动到托盘、一个窗口都没有时进程里
	/// 根本没有 D3D / D2D / DXGI / DWrite 这一套东西。
	/// 最后一个窗口关掉时设备会被销毁（D2D::Dispose），下次调用自动重建。
	/// 必须在 UI 线程使用。
	class D2D
	{
	public:
		/// 共享图形设备资源。整个进程一套，设备重建时整体替换。
		struct DeviceResources
		{
			Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice;
			Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3dContext;
			Microsoft::WRL::ComPtr<IDXGIFactory2> dxgiFactory;
			Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory;
			Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice;
			Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2dContext;
		};

		/// 一次 CompositionDrawingSurface 绘制的 RAII 作用域。
		///
		///   D2D::SurfaceDrawScope draw(m_surface, m_visual, dipW, dipH, DpiScale());
		///   if (!draw) return;
		///   draw->DrawTextLayout(...);   // 已默认擦成透明，坐标是 DIP
		///
		/// 坐标系约定：布局统一 DIP（设备无关像素），视觉树与位图都是物理像素，根视觉不缩放。
		/// surface 尺寸取内容视觉的实际物理尺寸，与视觉严格 1:1，合成器不做重采样；
		/// 表达式尚未求值时才回退到传入的 dipWidth/dipHeight。
		/// 绘制坐标仍是 DIP，由 D2D 按 SetDpi(96*scale) 换算成物理像素栅格化（单位换算而非视觉缩放），
		/// 再用 Translation(atlasOffset / scale) 平移到 surface 在图集中的实际位置。
		/// 控件绘制代码只需写 DIP。
		///
		/// 离场自动 EndDraw；surface 首次创建时还会把它设成 visual 的画刷。
		class SurfaceDrawScope
		{
		public:
			SurfaceDrawScope(winrt::Windows::UI::Composition::CompositionDrawingSurface &surface,
				const winrt::Windows::UI::Composition::SpriteVisual &visual,
				float dipWidth, float dipHeight, float dpiScale = 1.0f);
			~SurfaceDrawScope();

			SurfaceDrawScope(const SurfaceDrawScope &) = delete;
			SurfaceDrawScope &operator=(const SurfaceDrawScope &) = delete;

			ID2D1DeviceContext *operator->() const noexcept { return m_context.Get(); }
			ID2D1DeviceContext *Context() const noexcept { return m_context.Get(); }
			explicit operator bool() const noexcept { return m_context != nullptr; }
			D2D1_SIZE_U Size() const noexcept { return m_size; }

		private:
			winrt::Windows::UI::Composition::CompositionDrawingSurface &m_surface;
			Microsoft::WRL::ComPtr<ID2D1DeviceContext> m_context;
			D2D1_SIZE_U m_size{};
		};

		~D2D();

		static void Init();
		static D2D &Get() noexcept;

		/// 销毁整套设备，把显卡驱动在本进程里的分配一并还给系统。调用方持有的位图 /
		/// 画刷 / 字体会随之失效，所以只能在确认没人再用它们的时候调 —— 也就是没有任何窗口的时候。
		static void Dispose();

		/// 追加自定义字体（图标字体这类），资源名即 vcxproj 里的资源标识。
		/// 只登记资源名、不触碰设备，因此启动时调它不会把整套 D3D 拉起来；设备每次重建
		/// 都会按登记的名字重新加载一遍。
		/// 它们单独成一个集合，不与系统字体合并 —— 合并要把系统字体集在进程内重建一份，
		/// 元数据能占好几 MB。代价是取 TextFormat 时必须按族名分流，见 GetTextFormat。
		static void AddFonts(const std::vector<std::wstring> &fontResourceNames);

		/// 按字体族名挑 TextFormat：族名属于 AddFonts 加进来的自定义字体，就给绑了自定义
		/// 集合的那个；其余（空族名、系统字体名）一律给 baseTextFormat。
		/// 之所以要分流：TextFormat 创建时就把字体集合定死了，而 IDWriteTextLayout::
		/// SetFontFamilyName 只能在同一集合内换族名、换不了集合 —— 拿系统那个 format
		/// 建出来的 layout 再设图标族名是找不到的，会退回默认字体（图标显示成方块）。
		/// 返回值永不为空（最差也是 baseTextFormat），寿命跟着 D2D 单例，调用方不必持有。
		IDWriteTextFormat *GetTextFormat(const std::wstring &fontFamily);

		/// DWrite 工厂 —— 直接调 CreateTextLayout 等高级 API 时用它。
		Microsoft::WRL::ComPtr<IDWriteFactory5> DWriteFactory() const noexcept { return dwriteFactory; }

		/// D2D 和 D3D11 分别缓存合成设备，BeginDraw 返回的接口类型由设备决定。
		enum class SurfaceBackend { Direct2D, Direct3D11 };
		winrt::Windows::UI::Composition::CompositionDrawingSurface CreateDrawingSurface(
			const winrt::Windows::UI::Composition::Compositor &comp, int w, int h,
			SurfaceBackend backend = SurfaceBackend::Direct2D);

		/// 创建一条用于合成的 swap chain（双缓冲 + FLIP_DISCARD）。
		/// CompositionDrawingSurface 是单缓冲的：BeginDraw 拿到的就是合成器正在读的那张纹理，
		/// 一帧里"擦干净→逐个重画"的中间态可能被采样到，高频重绘时表现为整帧闪烁。
		/// swap chain 则是画在后台缓冲上、Present 时才整帧原子换出，适合每帧重画的窗口。
		/// 代价是多一块与窗口等大的纹理，所以只给需要的窗口用，图标/文本仍走 CreateDrawingSurface。
		Microsoft::WRL::ComPtr<IDXGISwapChain1> CreateSwapChain(UINT w, UINT h);

		/// 把 swap chain 包成能塞给 CreateSurfaceBrush 的合成表面，视觉树用法与 DrawingSurface 完全一致。
		winrt::Windows::UI::Composition::ICompositionSurface CreateSurfaceForSwapChain(
			const winrt::Windows::UI::Composition::Compositor &comp, IDXGISwapChain1 *swap);

		/// 用默认 TextFormat + 指定字号建一个 IDWriteTextLayout。
		static Microsoft::WRL::ComPtr<IDWriteTextLayout> MakeTextLayout(
			const std::wstring &text, float fontSize, float w = FLT_MAX, float h = FLT_MAX);

		/// 用指定 TextFormat 建 layout（字体集合由 format 决定）。
		static Microsoft::WRL::ComPtr<IDWriteTextLayout> MakeTextLayout(
			const std::wstring &text, IDWriteTextFormat *format, float w = FLT_MAX, float h = FLT_MAX);

		/// 共享设备资源（只读访问，设备重建期间不要缓存引用）。
		const DeviceResources &Resources() const noexcept { return m_devices; }

	private:
		D2D();
		void InitDevice();
		void InitFont();
		/// 按 fontNames 里登记的资源名重建自定义字体集合。设备每次重建都要跑一遍，
		/// 所以是全量重建而不是增量追加。
		void LoadFonts();
		/// 按 customFontCollection 里实际有的字体族名，逐族建一个 TextFormat 登记进 customFormats。
		void MakeCustomFormats();
		/// 取（必要时创建）某个 Compositor 的合成图形设备；按 ICompositor* 缓存。
		winrt::Windows::UI::Composition::CompositionGraphicsDevice GetGraphicsDevice(
			const winrt::Windows::UI::Composition::Compositor &comp, SurfaceBackend backend);

		/// AddFonts 登记的字体资源名。存成静态的，这样设备销毁重建之后自定义字体不会丢。
		static std::vector<std::wstring> fontNames;

		DeviceResources m_devices;
		using GraphicsDevices = std::unordered_map<void *, winrt::Windows::UI::Composition::CompositionGraphicsDevice>;
		GraphicsDevices m_graphicsDevices, m_d3dGraphicsDevices;

		// 自定义字体的族名（小写）-> 绑了 customFontCollection 的 TextFormat。
		// 族名不是猜的，是从字体文件里枚举出来的，各本地化名字都登记了一份。
		std::unordered_map<std::wstring, Microsoft::WRL::ComPtr<IDWriteTextFormat>> customFormats;
		// 自定义字体的内存加载器。必须活到集合和 layout 都不用了为止，所以存成员而不是局部变量。
		Microsoft::WRL::ComPtr<IDWriteInMemoryFontFileLoader> fontLoader;
		Microsoft::WRL::ComPtr<IDWriteFactory5> dwriteFactory;
		// 默认 TextFormat，用的是 DWrite 的系统字体集合（CreateTextFormat 时传 nullptr）。
		Microsoft::WRL::ComPtr<IDWriteTextFormat> baseTextFormat;
		// 只装 AddFonts 加进来的自定义字体，不含系统字体。
		Microsoft::WRL::ComPtr<IDWriteFontCollection1> customFontCollection;
	};
}
