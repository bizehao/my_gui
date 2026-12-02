#include "gui/Controls/TextBlock.h"
#include "gui/Rendering/D2D.h"
#include <gui/Util/Colors.h>
#include <windows.ui.composition.interop.h>

namespace gui
{
	TextBlock::TextBlock()
	{
	}
	TextBlock::~TextBlock()
	{
	}
	void TextBlock::Text(const std::wstring& value)
	{
		if (m_text == value) return;
		m_text = value;
		MakeTextLayout();
		InvalidateMeasure();
		InvalidateRender();
	}
	const std::wstring& TextBlock::Text() const noexcept
	{
		return m_text;
	}

	void TextBlock::FontSize(float val)
	{
		if (m_fontSize == val) return;
		m_fontSize = val;
		if (m_textLayout.Get()) {
			m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
		}
		InvalidateMeasure();
		InvalidateRender();
	}

	float TextBlock::FontSize() const noexcept
	{
		return m_fontSize;
	}

	void TextBlock::FontFamily(const std::wstring& val)
	{
		if (m_fontFamily == val) return;
		m_fontFamily = val;
		// 换族名可能意味着换字体集合（图标字体自成一个集合），只改 layout 上的族名不够，
		// 那样在系统集合里找不到图标字体，会退回默认字体显示成方块
		MakeTextLayout();
		InvalidateMeasure();
		InvalidateRender();
	}

	const std::wstring& TextBlock::FontFamily() const noexcept
	{
		return m_fontFamily;
	}

	void TextBlock::Foreground(Color color)
	{
		m_color = color;
		InvalidateRender();
	}

	Color TextBlock::Foreground() const noexcept
	{
		return m_color;
	}

	void TextBlock::MakeTextLayout()
	{
		auto d2d = D2D::Get();
		if (!d2d.dwriteFactory) return;
		auto format = d2d.GetTextFormat(m_fontFamily);
		d2d.dwriteFactory->CreateTextLayout(m_text.data(), (UINT32)m_text.length(), format, FLT_MAX, FLT_MAX, m_textLayout.ReleaseAndGetAddressOf());
		if (!m_textLayout) return;
		m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
		if (!m_fontFamily.empty()) {
			// format 已经是对应集合的了，这句是为了在同一集合内指定具体族名
			// （比如系统集合里从默认的雅黑换成别的）
			m_textLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
		}
	}

	Size TextBlock::MeasureOverride(Size availableSize)
	{
		if (!m_textLayout) return { 0.f, 0.f };
		DWRITE_TEXT_METRICS m;
		m_textLayout->GetMetrics(&m);
		// 向上取整到整像素，返回给 yoga 用于布局（下游会得到整数 x/y）。
		return { std::ceil(m.width), std::ceil(m.height) };
	}

	void TextBlock::RenderOverride()
	{
		// 此时 w/h 已经是 measureCB 返回的整数像素，一次到位创建/resize。
		const int pxW = static_cast<int>(ActualWidth());
		const int pxH = static_cast<int>(ActualHeight());
		if (pxW <= 0 || pxH <= 0) return;
		if (!m_surface) {
			auto d2d = D2D::Get();
			m_surface = d2d.CreateDrawingSurface(m_visual.Compositor(), (float)pxW, (float)pxH);
			auto brush = m_visual.Compositor().CreateSurfaceBrush(m_surface);
			m_visual.Brush(brush);
		}
		else {
			auto sz = m_surface.SizeInt32();
			if (sz.Width != pxW || sz.Height != pxH) {
				m_surface.Resize({ pxW, pxH });
			}
		}

		auto s = m_surface.as<ABI::Windows::UI::Composition::ICompositionDrawingSurfaceInterop>();
		Microsoft::WRL::ComPtr<ID2D1DeviceContext> ctx;
		POINT offset{};
		s->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(ctx.GetAddressOf()), &offset);
		auto trans = D2D1::Matrix3x2F::Translation((float)offset.x, (float)offset.y);
		ctx->SetTransform(trans);
		ctx->Clear(0);    // surface 只画字，背景由外层容器负责
		Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
		ctx->CreateSolidColorBrush(Colors::ToD2DColor(m_color), brush.GetAddressOf());
		// metric = surface 尺寸，从 (0,0) 起画即可
		ctx->DrawTextLayout({ 0.f, 0.f }, m_textLayout.Get(), brush.Get());
		s->EndDraw();
	}
}