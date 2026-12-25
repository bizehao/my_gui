#include "gui/Controls/TextBlock.h"
#include "gui/Rendering/D2D.h"
#include <gui/Util/Colors.h>
#include <windows.ui.composition.interop.h>

namespace gui
{
	const DependencyProperty& TextBlock::TextProperty()
	{
		static const auto p = DependencyProperty::Register<std::wstring, TextBlock>(L"Text", L"", [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
			auto& c = static_cast<TextBlock&>(d); c.m_text = std::any_cast<std::wstring>(e.NewValue);
			c.MakeTextLayout(); c.InvalidateMeasure(); c.InvalidateRender();
		}); return p;
	}
	const DependencyProperty& TextBlock::FontSizeProperty()
	{
		static const auto p = DependencyProperty::Register<float, TextBlock>(L"FontSize", fluent::TextBlockFontSize, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
			auto& c = static_cast<TextBlock&>(d); c.m_fontSize = std::any_cast<float>(e.NewValue);
			if (c.m_textLayout) c.m_textLayout->SetFontSize(c.m_fontSize, { 0, INT_MAX });
			c.InvalidateMeasure(); c.InvalidateRender();
		}); return p;
	}
	const DependencyProperty& TextBlock::FontWeightProperty()
	{
		static const auto p = DependencyProperty::Register<gui::FontWeight, TextBlock>(L"FontWeight", gui::FontWeight::Normal, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
			auto& c = static_cast<TextBlock&>(d); c.m_fontWeight = std::any_cast<gui::FontWeight>(e.NewValue);
			if (c.m_textLayout) c.m_textLayout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(c.m_fontWeight), { 0, INT_MAX });
			c.InvalidateMeasure(); c.InvalidateRender();
		}); return p;
	}
	const DependencyProperty& TextBlock::FontFamilyProperty()
	{
		static const auto p = DependencyProperty::Register<std::wstring, TextBlock>(L"FontFamily", L"", [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
			auto& c = static_cast<TextBlock&>(d); c.m_fontFamily = std::any_cast<std::wstring>(e.NewValue);
			// 换族名可能意味着换字体集合（图标字体自成一个集合），只改 layout 上的族名不够，
			// 那样在系统集合里找不到图标字体，会退回默认字体显示成方块
			c.MakeTextLayout(); c.InvalidateMeasure(); c.InvalidateRender();
		}); return p;
	}
	const DependencyProperty& TextBlock::ForegroundProperty()
	{
		static const auto p = DependencyProperty::Register<Color, TextBlock>(L"Foreground", fluent::TextFillColorPrimary, [](DependencyObject& d, const DependencyPropertyChangedEventArgs& e) {
			auto& c = static_cast<TextBlock&>(d); c.m_color = std::any_cast<Color>(e.NewValue); c.InvalidateRender();
		}); return p;
	}

	TextBlock::TextBlock()
	{
		
	}
	TextBlock::~TextBlock()
	{
	}
	void TextBlock::Text(const std::wstring& value)
	{
		SetValue(TextProperty(), value);
	}
	const std::wstring& TextBlock::Text() const noexcept
	{
		return m_text;
	}

	void TextBlock::FontSize(float val)
	{
		SetValue(FontSizeProperty(), val);
	}

	float TextBlock::FontSize() const noexcept
	{
		return m_fontSize;
	}

	void TextBlock::FontWeight(gui::FontWeight value)
	{
		SetValue(FontWeightProperty(), value);
	}

	gui::FontWeight TextBlock::FontWeight() const noexcept
	{
		return m_fontWeight;
	}

	void TextBlock::FontFamily(const std::wstring& val)
	{
		SetValue(FontFamilyProperty(), val);
	}

	const std::wstring& TextBlock::FontFamily() const noexcept
	{
		return m_fontFamily;
	}

	void TextBlock::Foreground(Color color)
	{
		SetValue(ForegroundProperty(), color);
	}

	Color TextBlock::Foreground() const noexcept
	{
		return m_color;
	}

	void TextBlock::ApplyThemeDefaults()
	{
		// 只更新默认值层；用户通过 Foreground() 写入的本地值仍然优先。
		SetDefaultValue(ForegroundProperty(), fluent::TextFillColorPrimary);
	}

	void TextBlock::MakeTextLayout()
	{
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

	Size TextBlock::MeasureOverride(const MeasureConstraints&)
	{
		if (!m_textLayout)
		{
			MakeTextLayout();
		}
		// 尺寸被完全约束（例如四边偏移均为零的绝对定位子项）时 Yoga 可能不调用 measure，
		// 这里仍要容忍 layout 尚未建立。
		if (!m_textLayout)
		{
			return {};
		}
		DWRITE_TEXT_METRICS m;
		m_textLayout->GetMetrics(&m);
		// DirectWrite 的文本尺寸与布局尺寸都使用 DIP，布局层不再换算成物理像素
		// （乘 DpiScale 会让期望尺寸放大一倍，视觉与位图随之膨胀，文字反而被拉伸发虚）
		return { std::ceilf(m.width), std::ceilf(m.height) };
	}

	void TextBlock::RenderOverride()
	{
		auto contentSize = ContentSize();
		const float width = contentSize.Width;
		const float height = contentSize.Height;
		if (width <= 0.0f || height <= 0.0f) return;

		// Yoga 对尺寸已被父级完全约束的叶子可能不调用 measure，这里兜底建立文本布局，
		// 否则 DrawTextLayout 会收到空的 layout 指针。
		if (!m_textLayout)
		{
			MakeTextLayout();
		}
		if (!m_textLayout)
		{
			return;
		}

		D2D::SurfaceDrawScope draw(m_surface, m_contentVisual, width, height, DpiScale());
		if (!draw) return;

		Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
		draw->CreateSolidColorBrush(Colors::ToD2DColor(m_color), brush.GetAddressOf());
		// metric = surface 尺寸，从 (0,0) 起画即可
		draw->DrawTextLayout({ 0.f, 0.f }, m_textLayout.Get(), brush.Get());
	}
}
