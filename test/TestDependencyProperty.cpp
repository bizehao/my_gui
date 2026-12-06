//====================================================================
//  DependencyObject / DependencyProperty 控制台演示
//
//  不创建窗口，直接打印依赖属性系统的行为：
//    1. 默认值
//    2. SetValue 触发 PropertyChanged 回调（含 old/new）
//    3. CoerceValueCallback 把越界值强转到合法范围
//    4. Inherits 属性沿逻辑父对象向下继承
//    5. ClearValue 回退到继承 / 默认值
//    6. ReadLocalValue 读取未设置时返回 UnsetValue
//    7. 子类 override OnPropertyChanged 联动“渲染失效”（演示与控件集成的钩子）
//====================================================================

#include <gui/Core/DependencyObject.h>

#include <algorithm>
#include <iostream>
#include <string>

using namespace gui;

namespace
{
	std::string Narrow(const std::wstring &ws)
	{
		return std::string(ws.begin(), ws.end());
	}

	bool IsUnset(const std::any &v)
	{
		return v.type() == typeid(UnsetValueTag);
	}

	//---------- 演示用依赖对象 ----------
	// 一个带逻辑父指针的轻量对象，用来演示属性继承
	class DemoElement : public DependencyObject
	{
	public:
		void SetParent(DemoElement *p) { m_parent = p; }
		DependencyObject *GetParentObject() const override { return m_parent; }

		// Title：普通属性，带默认值 + 变更回调
		static const DependencyProperty &TitleProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<std::wstring>(
				L"Title", typeid(DemoElement),
				PropertyMetadata(std::any(std::wstring(L"untitled")), OnTitleChanged));
			return p;
		}
		std::wstring Title() const { return GetValue<std::wstring>(TitleProperty()); }
		void Title(std::wstring v) { SetValue(TitleProperty(), v); }

		// Percentage：带强转回调（限制 0~100）+ 变更回调
		static const DependencyProperty &PercentageProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<int>(
				L"Percentage", typeid(DemoElement),
				PropertyMetadata(std::any(0), OnPercentageChanged, CoercePercentage));
			return p;
		}
		int Percentage() const { return GetValue<int>(PercentageProperty()); }
		void Percentage(int v) { SetValue(PercentageProperty(), v); }

		// Tag：可继承属性，无回调
		static const DependencyProperty &TagProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<int>(
				L"Tag", typeid(DemoElement),
				PropertyMetadata(std::any(-1), {}, {},
								 PropertyMetadataOptions{.Inherits = true}));
			return p;
		}
		int Tag() const { return GetValue<int>(TagProperty()); }
		void Tag(int v) { SetValue(TagProperty(), v); }

	private:
		DemoElement *m_parent = nullptr;

		static void OnTitleChanged(DependencyObject &o, const DependencyPropertyChangedEventArgs &e)
		{
			auto &self = static_cast<DemoElement &>(o);
			std::wcout << L"  [Title changed] " << e.Property.Name()
					   << L": '" << std::any_cast<std::wstring>(e.OldValue)
					   << L"' -> '" << std::any_cast<std::wstring>(e.NewValue)
					   << L"'\n";
			(void)self;
		}

		static void OnPercentageChanged(DependencyObject &, const DependencyPropertyChangedEventArgs &e)
		{
			std::cout << "  [Percentage changed] " << Narrow(e.Property.Name())
					  << ": " << std::any_cast<int>(e.OldValue)
					  << " -> " << std::any_cast<int>(e.NewValue) << "\n";
		}

		static std::any CoercePercentage(const DependencyObject &, const std::any &v)
		{
			int x = std::any_cast<int>(v);
			return std::any(std::clamp(x, 0, 100));
		}
	};

	//---------- 演示与控件集成的钩子 ----------
	// 子类 override OnPropertyChanged，按 AffectsRender 等元数据选项联动失效。
	class Widget : public DependencyObject
	{
	public:
		int RenderCount = 0;
		int MeasureCount = 0;

		static const DependencyProperty &OpacityProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<float>(
				L"Opacity", typeid(Widget),
				PropertyMetadata(std::any(1.0f), {}, {},
								 PropertyMetadataOptions{.AffectsRender = true}));
			return p;
		}
		static const DependencyProperty &WidthProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<float>(
				L"Width", typeid(Widget),
				PropertyMetadata(std::any(0.0f), {}, {},
								 PropertyMetadataOptions{.AffectsMeasure = true}));
			return p;
		}

		float Opacity() const { return GetValue<float>(OpacityProperty()); }
		void Opacity(float v) { SetValue(OpacityProperty(), v); }
		float Width() const { return GetValue<float>(WidthProperty()); }
		void Width(float v) { SetValue(WidthProperty(), v); }

		void OnPropertyChanged(const DependencyPropertyChangedEventArgs &e) override
		{
			const auto &opt = e.Property.GetMetadata().Options;
			if (opt.AffectsRender) ++RenderCount;
			if (opt.AffectsMeasure) ++MeasureCount;
		}
	};
} // namespace

int main()
{
	std::cout << "==== 1. 默认值 ====\n";
	DemoElement el;
	std::wcout << L"  Title  default = '" << el.Title() << L"'\n";
	std::cout << "  Percentage default = " << el.Percentage() << "\n";

	std::cout << "\n==== 2. SetValue 触发变更回调 ====\n";
	el.Title(L"hello");
	el.Title(L"hello"); // 相同值：不应再触发回调

	std::cout << "\n==== 3. 强转（越界值被 clamp 到 0~100）====\n";
	el.Percentage(150); // 期望强转为 100
	std::cout << "  Percentage after Set(150) = " << el.Percentage() << "\n";
	el.Percentage(-20); // 期望强转为 0
	std::cout << "  Percentage after Set(-20) = " << el.Percentage() << "\n";

	std::cout << "\n==== 4. 继承（Inherits）====\n";
	DemoElement parent, child;
	child.SetParent(&parent);
	std::cout << "  child.Tag (inherited, parent unset) = " << child.Tag()
			  << "  (default -1)\n";
	parent.Tag(7);
	std::cout << "  parent.Tag = 7  ->  child.Tag = " << child.Tag() << "\n";
	child.Tag(99); // 子设本地值，覆盖继承
	std::cout << "  child.Tag = 99 (local overrides inherit) = " << child.Tag() << "\n";

	std::cout << "\n==== 5. ClearValue 回退 ====\n";
	child.ClearValue(DemoElement::TagProperty());
	std::cout << "  child.Tag after ClearValue = " << child.Tag()
			  << "  (falls back to inherited 7)\n";

	std::cout << "\n==== 6. ReadLocalValue / UnsetValue ====\n";
	DemoElement fresh;
	std::cout << "  fresh has local Title? "
			  << (IsUnset(fresh.ReadLocalValue(DemoElement::TitleProperty())) ? "no (UnsetValue)" : "yes")
			  << "\n";
	fresh.Title(L"x");
	std::cout << "  after set, local Title = '"
			  << Narrow(std::any_cast<std::wstring>(fresh.ReadLocalValue(DemoElement::TitleProperty())))
			  << "'\n";

	std::cout << "\n==== 7. OnPropertyChanged 联动失效 ====\n";
	Widget w;
	std::cout << "  before: RenderCount=" << w.RenderCount << " MeasureCount=" << w.MeasureCount << "\n";
	w.Opacity(0.5f); // AffectsRender
	w.Opacity(0.5f); // 相同值不触发
	w.Width(120.f);  // AffectsMeasure
	std::cout << "  after:  RenderCount=" << w.RenderCount << " MeasureCount=" << w.MeasureCount << "\n";

	std::cout << "\nDone.\n";
	return 0;
}
