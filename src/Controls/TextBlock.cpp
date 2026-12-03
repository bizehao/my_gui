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

	void TextBlock::FontWeight(gui::FontWeight value)
	{
		if (m_fontWeight == value) return;
		m_fontWeight = value;
		if (m_textLayout) {
			m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(value), { 0, INT_MAX });
		}
		InvalidateMeasure();
		InvalidateRender();
	}

	gui::FontWeight TextBlock::FontWeight() const noexcept
	{
		return m_fontWeight;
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
		if (!IsAttached())
		{
			return;
		}
		auto d2d = D2D::Get();
		auto format = d2d.GetTextFormat(m_fontFamily);
		m_textLayout = D2D::MakeTextLayout(m_text, format);
		if (!m_textLayout) return;
		m_textLayout->SetFontSize(m_fontSize, { 0, INT_MAX });
		m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(m_fontWeight), { 0, INT_MAX });
		if (!m_fontFamily.empty()) {
			// format 已经是对应集合的了，这句是为了在同一集合内指定具体族名
			// （比如系统集合里从默认的雅黑换成别的）
			m_textLayout->SetFontFamilyName(m_fontFamily.data(), { 0, INT_MAX });
		}
	}

	Size TextBlock::MeasureOverride(Size availableSize)
	{
		if (!m_textLayout)
		{
			MakeTextLayout();
		}
		DWRITE_TEXT_METRICS m;
		m_textLayout->GetMetrics(&m);
		auto ww = m_uiHost->LogicalToPhysicalMap(static_cast<UINT>(m.width));
		auto hh = m_uiHost->LogicalToPhysicalMap(static_cast<UINT>(m.height));
		return { static_cast<float>(ww), static_cast<float>(hh) };
	}

	void TextBlock::RenderOverride()
	{
		// ActualWidth / ActualHeight 都是 layout 尺寸
		const int pxW = static_cast<int>(ActualWidth());
		const int pxH = static_cast<int>(ActualHeight());
		if (pxW <= 0 || pxH <= 0) return;

		D2D::SurfaceDrawScope draw(m_surface, m_visual, pxW, pxH);
		if (!draw) return;

		Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
		draw->CreateSolidColorBrush(Colors::ToD2DColor(m_color), brush.GetAddressOf());
		// metric = surface 尺寸，从 (0,0) 起画即可
		draw->DrawTextLayout({ 0.f, 0.f }, m_textLayout.Get(), brush.Get());
	}
}