//====================================================================
//  DependencyObject / DependencyProperty 控制台演示（纯 WinUI3 语义）
//
//  不创建窗口，直接打印依赖属性系统的行为：
//    1. 默认值
//    2. SetValue 触发 PropertyChanged 回调（含 old/new，同值去重）
//    3. ClearValue 回退到默认值
//    4. ReadLocalValue 读取未设置时返回 UnsetValue
//    5. 布局 / 渲染失效在 PropertyChangedCallback 里手动联动
//       （对应 WinUI3 的 InvalidateMeasure / InvalidateRender 模式）
//
//  与 WinUI3 对齐的裁剪：无 CoerceValueCallback 强转、
//  无 FrameworkPropertyMetadataOptions（Affects*/Inherits）、
//  无属性继承、无 OnPropertyChanged 虚方法。
//====================================================================

#include <gui/Core/DependencyObject.h>

#include <iostream>
#include <string>

using namespace gui;

namespace
{
	bool IsUnset(const std::any &v)
	{
		return v.type() == typeid(UnsetValueTag);
	}

	//---------- 演示用依赖对象 ----------
	class DemoElement : public DependencyObject
	{
	public:
		// Title：普通属性，带默认值 + 变更回调
		static const DependencyProperty &TitleProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<std::wstring, DemoElement>(
				L"Title",
				std::wstring(L"untitled"), OnTitleChanged);
			return p;
		}
		std::wstring Title() const { return GetValue<std::wstring>(TitleProperty()); }
		void Title(std::wstring v) { SetValue(TitleProperty(), v); }

	private:
		static void OnTitleChanged(DependencyObject &, const DependencyPropertyChangedEventArgs &e)
		{
			std::wcout << L"  [Title changed] " << e.Property.Name()
					   << L": '" << std::any_cast<std::wstring>(e.OldValue)
					   << L"' -> '" << std::any_cast<std::wstring>(e.NewValue)
					   << L"'\n";
		}
	};

	//---------- 回调里手动联动失效 ----------
	// WinUI3 没有 AffectsRender/AffectsMeasure 元数据选项，
	// 属性变化后在 PropertyChangedCallback 里自行 Invalidate。
	class Widget : public DependencyObject
	{
	public:
		int RenderCount = 0;
		int MeasureCount = 0;

		static const DependencyProperty &OpacityProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<float, Widget>(
				L"Opacity",
				1.0f, &Widget::OnOpacityChanged);
			return p;
		}
		static const DependencyProperty &WidthProperty()
		{
			static DependencyProperty p = DependencyProperty::Register<float, Widget>(
				L"Width",
				0.0f, &Widget::OnWidthChanged);
			return p;
		}

		float Opacity() const { return GetValue<float>(OpacityProperty()); }
		void Opacity(float v) { SetValue(OpacityProperty(), v); }
		float Width() const { return GetValue<float>(WidthProperty()); }
		void Width(float v) { SetValue(WidthProperty(), v); }

	private:
		static void OnOpacityChanged(DependencyObject &o, const DependencyPropertyChangedEventArgs &)
		{
			++static_cast<Widget &>(o).RenderCount; // 类比 InvalidateRender
		}
		static void OnWidthChanged(DependencyObject &o, const DependencyPropertyChangedEventArgs &)
		{
			++static_cast<Widget &>(o).MeasureCount; // 类比 InvalidateMeasure
		}
	};
} // namespace

int main()
{
	std::cout << "==== 1. 默认值 ====\n";
	DemoElement el;
	std::wcout << L"  Title  default = '" << el.Title() << L"'\n";

	std::cout << "\n==== 2. SetValue 触发变更回调（同值去重）====\n";
	el.Title(L"hello");
	el.Title(L"hello"); // 相同值：不应再触发回调

	std::cout << "\n==== 3. ClearValue 回退默认值 ====\n";
	el.ClearValue(DemoElement::TitleProperty());
	std::wcout << L"  Title after ClearValue = '" << el.Title() << L"'\n";

	std::cout << "\n==== 4. ReadLocalValue / UnsetValue ====\n";
	DemoElement fresh;
	std::cout << "  fresh has local Title? "
			  << (IsUnset(fresh.ReadLocalValue(DemoElement::TitleProperty())) ? "no (UnsetValue)" : "yes")
			  << "\n";
	fresh.Title(L"x");
	std::wcout << L"  after set, local Title = '"
			   << std::any_cast<std::wstring>(fresh.ReadLocalValue(DemoElement::TitleProperty()))
			   << L"'\n";

	std::cout << "\n==== 5. 回调里手动联动失效 ====\n";
	Widget w;
	std::cout << "  before: RenderCount=" << w.RenderCount << " MeasureCount=" << w.MeasureCount << "\n";
	w.Opacity(0.5f); // 回调 -> RenderCount++
	w.Opacity(0.5f); // 相同值不触发
	w.Width(120.f);  // 回调 -> MeasureCount++
	std::cout << "  after:  RenderCount=" << w.RenderCount << " MeasureCount=" << w.MeasureCount << "\n";

	std::cout << "\n==== 6. 实例级监听（RegisterPropertyChangedCallback）====\n";
	{
		DemoElement e;
		int a = 0, b = 0;
		const int64_t tokenA = e.RegisterPropertyChangedCallback(
			DemoElement::TitleProperty(),
			[&a](DependencyObject &sender, const DependencyPropertyChangedEventArgs &args) {
				(void)sender;
				(void)args;
				++a;
			});
		const int64_t tokenB = e.RegisterPropertyChangedCallback(
			DemoElement::TitleProperty(),
			[&b](DependencyObject &, const DependencyPropertyChangedEventArgs &) { ++b; });

		e.Title(L"one");   // 两个监听都触发
		e.Title(L"one");   // 同值：都不触发
		e.UnregisterPropertyChangedCallback(DemoElement::TitleProperty(), tokenA);
		e.Title(L"two");   // 只有 b 触发
		e.UnregisterPropertyChangedCallback(DemoElement::TitleProperty(), tokenB);
		e.Title(L"three"); // 都已注销：都不触发

		std::cout << "  listenerA=" << a << " (expect 1), listenerB=" << b << " (expect 2)\n";

		// 监听不影响属性级回调：Title 的元数据回调仍会输出
	}

	std::cout << "\n==== 7. SetDefaultValue：主题默认值不覆盖本地值 ====\n";
	int failures = 0;
	auto expect = [&failures](bool condition, const char *message) {
		if (!condition)
		{
			std::cerr << "  FAIL: " << message << '\n';
			++failures;
		}
	};

	DemoElement themed;
	themed.SetDefaultValue(DemoElement::TitleProperty(), std::wstring(L"light"));
	expect(themed.Title() == L"light", "未设置本地值时使用实例默认值");
	expect(!themed.HasLocalValue(DemoElement::TitleProperty()), "实例默认值不应写入本地值");

	themed.Title(L"custom");
	themed.SetDefaultValue(DemoElement::TitleProperty(), std::wstring(L"dark"));
	expect(themed.Title() == L"custom", "本地值必须优先于主题默认值");

	themed.ClearValue(DemoElement::TitleProperty());
	expect(themed.Title() == L"dark", "ClearValue 后回退到最新实例默认值");

	themed.SetDefaultValue(DemoElement::TitleProperty(), UnsetValue);
	expect(themed.Title() == L"untitled", "清除实例默认值后回退到元数据默认值");

	Widget themedWidget;
	themedWidget.SetDefaultValue(Widget::OpacityProperty(), 0.8f);
	expect(themedWidget.RenderCount == 1, "无本地值时默认值变化触发回调");
	themedWidget.Opacity(0.5f);
	expect(themedWidget.RenderCount == 2, "设置本地值触发回调");
	themedWidget.SetDefaultValue(Widget::OpacityProperty(), 0.2f);
	expect(themedWidget.RenderCount == 2, "有本地值时默认值变化不触发回调");
	themedWidget.ClearValue(Widget::OpacityProperty());
	expect(themedWidget.Opacity() == 0.2f && themedWidget.RenderCount == 3,
		   "清除本地值后回到最新默认值并触发回调");

	std::cout << "\nDone.\n";
	return failures == 0 ? 0 : 1;
}
