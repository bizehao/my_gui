//====================================================================
//  Control 的依赖属性实现
//
//  这里集中放：属性描述符注册（默认值 + 变更回调）、CLR 包装 setter / getter，
//  以及属性变化后对布局 / 合成视觉的失效处理。
//  变更回调统一用 lambda 写在注册处（lambda 处于 Control 成员函数上下文，
//  可直接访问 Control 的 protected 成员），不再单独声明命名回调函数。
//====================================================================

#include "gui/Core/Control.h"

#include <any>
#include <string>
#include <utility>

namespace gui
{
	//==================== 尺寸约束 ====================

	const DependencyProperty& Control::PreferredWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"PreferredWidth",
			PropertyMetadata(std::any(NaN), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::PreferredHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"PreferredHeight",
			PropertyMetadata(std::any(NaN), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::MinWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinWidth",
			PropertyMetadata(std::any(0.0), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::MinHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MinHeight",
			PropertyMetadata(std::any(0.0), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::MaxWidthProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxWidth",
			PropertyMetadata(std::any(PositiveInfinity), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::MaxHeightProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<double, Control>(
			L"MaxHeight",
			PropertyMetadata(std::any(PositiveInfinity), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	void Control::PreferredWidth(double value) { SetValue(PreferredWidthProperty(), value); }
	double Control::PreferredWidth() const { return GetValue<double>(PreferredWidthProperty()); }

	void Control::PreferredHeight(double value) { SetValue(PreferredHeightProperty(), value); }
	double Control::PreferredHeight() const { return GetValue<double>(PreferredHeightProperty()); }

	void Control::MinWidth(double value) { SetValue(MinWidthProperty(), value); }
	double Control::MinWidth() const { return GetValue<double>(MinWidthProperty()); }

	void Control::MinHeight(double value) { SetValue(MinHeightProperty(), value); }
	double Control::MinHeight() const { return GetValue<double>(MinHeightProperty()); }

	void Control::MaxWidth(double value) { SetValue(MaxWidthProperty(), value); }
	double Control::MaxWidth() const { return GetValue<double>(MaxWidthProperty()); }

	void Control::MaxHeight(double value) { SetValue(MaxHeightProperty(), value); }
	double Control::MaxHeight() const { return GetValue<double>(MaxHeightProperty()); }

	//==================== 对齐与外边距 ====================

	const DependencyProperty& Control::HorizontalAlignmentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::HorizontalAlignment, Control>(
			L"HorizontalAlignment",
			PropertyMetadata(std::any(gui::HorizontalAlignment::Stretch), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::VerticalAlignmentProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::VerticalAlignment, Control>(
			L"VerticalAlignment",
			PropertyMetadata(std::any(gui::VerticalAlignment::Stretch), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::MarginProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"Margin",
			PropertyMetadata(std::any(Thickness{}), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					control.InvalidateMeasure();
				}
			}));
		return p;
	}

	void Control::HorizontalAlignment(gui::HorizontalAlignment value) { SetValue(HorizontalAlignmentProperty(), value); }
	gui::HorizontalAlignment Control::HorizontalAlignment() const { return GetValue<gui::HorizontalAlignment>(HorizontalAlignmentProperty()); }

	void Control::VerticalAlignment(gui::VerticalAlignment value) { SetValue(VerticalAlignmentProperty(), value); }
	gui::VerticalAlignment Control::VerticalAlignment() const { return GetValue<gui::VerticalAlignment>(VerticalAlignmentProperty()); }

	void Control::Margin(Thickness value) { SetValue(MarginProperty(), value); }
	Thickness Control::Margin() const { return GetValue<Thickness>(MarginProperty()); }

	//==================== 视觉样式 ====================

	const DependencyProperty& Control::VisibilityProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<gui::Visibility, Control>(
			L"Visibility",
			PropertyMetadata(std::any(gui::Visibility::Visible), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.m_elementVisual.IsVisible(control.Visibility() == gui::Visibility::Visible);
				control.InvalidateMeasure();
			}));
		return p;
	}

	const DependencyProperty& Control::IsEnabledProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"IsEnabled",
			PropertyMetadata(std::any(true), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				const bool enabled = control.IsEnabled();
				control.SetPseudoClass(PseudoClass::Disabled, !enabled);
				control.SetPseudoClass(PseudoClass::PointerOver, enabled);
				control.SetPseudoClass(PseudoClass::Pressed, enabled);
			}));
		return p;
	}

	const DependencyProperty& Control::IsHitTestVisibleProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"IsHitTestVisible",
			PropertyMetadata(std::any(true)));
		return p;
	}

	void Control::Visibility(gui::Visibility value) { SetValue(VisibilityProperty(), value); }
	gui::Visibility Control::Visibility() const { return GetValue<gui::Visibility>(VisibilityProperty()); }

	void Control::IsEnabled(bool value) { SetValue(IsEnabledProperty(), value); }
	bool Control::IsEnabled() const { return GetValue<bool>(IsEnabledProperty()); }

	void Control::IsHitTestVisible(bool value) { SetValue(IsHitTestVisibleProperty(), value); }
	bool Control::IsHitTestVisible() const { return GetValue<bool>(IsHitTestVisibleProperty()); }

	//==================== 标识与内边距 ====================

	const DependencyProperty& Control::NameProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<std::wstring, Control>(
			L"Name",
			PropertyMetadata(std::any(std::wstring{})));
		return p;
	}

	const DependencyProperty& Control::PaddingProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<Thickness, Control>(
			L"Padding",
			PropertyMetadata(std::any(Thickness{}), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.SyncContentInsets();
				control.InvalidateMeasure();

				// 视觉 StrokeThickness 跟随 border 厚度
				const float scale = control.DpiScale();
				const float bt = control.BorderThickness() * scale;
				control.m_chromeShape.StrokeThickness(bt);
				if (bt >= 1.0f)
				{
					control.m_chromeShape.StrokeMiterLimit(bt);
				}
			}));
		return p;
	}

	const DependencyProperty& Control::BorderThicknessProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"BorderThickness",
			PropertyMetadata(std::any(0.0f), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (!control.IsAttached())
				{
					return;
				}
				control.SyncContentInsets();
				control.InvalidateMeasure();

				// 视觉 StrokeThickness 跟随 border 厚度
				const float scale = control.DpiScale();
				const float bt = control.BorderThickness() * scale;
				control.m_chromeShape.StrokeThickness(bt);
				if (bt >= 1.0f)
				{
					control.m_chromeShape.StrokeMiterLimit(bt);
				}
			}));
		return p;
	}

	const DependencyProperty& Control::ClipToBoundsProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<bool, Control>(
			L"ClipToBounds",
			PropertyMetadata(std::any(false), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					// 纯视觉属性，尺寸没变，不需要重排，直接同步裁剪
					control.SyncClip();
				}
			}));
		return p;
	}

	const DependencyProperty& Control::CornerRadiusProperty()
	{
		static const DependencyProperty p = DependencyProperty::Register<float, Control>(
			L"CornerRadius",
			PropertyMetadata(std::any(0.0f), [](DependencyObject& sender, const DependencyPropertyChangedEventArgs&) {
				auto& control = static_cast<Control&>(sender);
				if (control.IsAttached())
				{
					// 纯视觉属性，不触发重排
					control.SyncCornerRadius();
				}
			}));
		return p;
	}

	void Control::Name(std::wstring value)
	{
		// 走非模板重载，把字符串移动进 any，避免多一次拷贝
		SetValue(NameProperty(), std::any(std::move(value)));
	}
	std::wstring Control::Name() const { return GetValue<std::wstring>(NameProperty()); }

	void Control::Padding(gui::Thickness value) { SetValue(PaddingProperty(), value); }
	gui::Thickness Control::Padding() const { return GetValue<Thickness>(PaddingProperty()); }

	void Control::BorderThickness(float value) { SetValue(BorderThicknessProperty(), value); }
	float Control::BorderThickness() const { return GetValue<float>(BorderThicknessProperty()); }

	void Control::ClipToBounds(bool value) { SetValue(ClipToBoundsProperty(), value); }
	bool Control::ClipToBounds() const { return GetValue<bool>(ClipToBoundsProperty()); }

	void Control::CornerRadius(float value) { SetValue(CornerRadiusProperty(), value); }
	float Control::CornerRadius() const { return GetValue<float>(CornerRadiusProperty()); }
} // namespace gui
