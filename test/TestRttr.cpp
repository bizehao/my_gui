//====================================================================
// rttr 按名访问的回归程序（主工程内实跑）
//
// 链接真实 gui 静态库、真实控件类型，访问 src/Core/Reflection.cpp 里
// RTTR_REGISTRATION 注册的类 / 属性 / 枚举，验证标记语言依赖的
// 「按名查类型 → 按名写属性 → 枚举名字互转」整条链路。
//
// 构建：cmake --build out/build/x64-debug --target TestRttr
// 运行：out/build/x64-debug/bin/TestRttr.exe（--raw 关闭 SEH 兜底，便于挂调试器）
//====================================================================

#include <cstdio>
#include <memory>
#include <string>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <rttr/type>
#include <winrt/base.h>

#include "gui/Core/Reflection.h"
#include "gui/Core/Panel.h"
#include "gui/Core/Types.h"
#include "gui/Controls/Button.h"
#include "gui/Controls/TextBlock.h"
#include "gui/Controls/TextBox.h"
#include "gui/Rendering/D2D.h"

using namespace rttr;

//====================================================================
// 各步场景
//====================================================================
static void Step1_TypeLookup()
{
	for (const char *name : { "Panel", "Button", "Card", "TextBlock", "TextBox" })
	{
		const type t = type::get_by_name(name);
		std::printf("  %-10s valid=%d props=%d ctors=%d\n", name,
					t.is_valid() ? 1 : 0,
					static_cast<int>(t.get_properties().size()),
					static_cast<int>(t.get_constructor().is_valid() ? 1 : 0));
	}
}

static void Step2_Enums()
{
	const enumeration dir = type::get<gui::FlexDirection>().get_enumeration();
	std::printf("  FlexDirection valid=%d Row->%s\n", dir.is_valid() ? 1 : 0,
				dir.value_to_name(gui::FlexDirection::Row).data());

	const enumeration vis = type::get<gui::Visibility>().get_enumeration();
	std::printf("  Visibility valid=%d Collapsed->%lld\n", vis.is_valid() ? 1 : 0,
				static_cast<long long>(vis.name_to_value("Collapsed").to_int()));
}

/// 元素工厂造实例：控件不可拷贝 / 不可移动，rttr 的 type::create() 造不出来
static std::shared_ptr<gui::Control> Create(const wchar_t *name)
{
	const gui::ControlEntry *entry = gui::FindControl(name);
	return entry ? entry->factory() : nullptr;
}

static void Step3_CreateControls()
{
	for (const wchar_t *name : { L"Panel", L"Button", L"Card", L"TextBlock", L"TextBox" })
	{
		const auto control = Create(name);
		std::printf("  create %-10ls ok=%d\n", name, control ? 1 : 0);
	}
}

static void Step4_TextBlockProps()
{
	const auto control = Create(L"TextBlock");
	if (!control)
	{
		std::printf("  create 失败\n");
		return;
	}

	// 与标记加载器一致：实例是基类指针，属性在派生类里，靠 rttr 的继承信息转型
	gui::Control *target = control.get();
	const type t = type::get<gui::TextBlock>();

	const property text = t.get_property("Text");
	const bool textSet = text.set_value(target, std::wstring(L"你好 rttr"));
	const bool fontSet = t.get_property("FontFamily").set_value(target, std::wstring(L"Segoe UI"));
	const bool colorSet = t.get_property("Foreground").set_value(target, gui::Color{ 255, 255, 0, 0 });
	std::printf("  set Text=%d FontFamily=%d Foreground=%d\n", textSet ? 1 : 0,
				fontSet ? 1 : 0, colorSet ? 1 : 0);
	std::printf("  Text = %d chars\n",
				static_cast<int>(text.get_value(target).get_value<std::wstring>().size()));
}

static void Step5_TextBoxProps()
{
	const auto control = Create(L"TextBox");
	if (!control)
	{
		std::printf("  create 失败\n");
		return;
	}

	gui::Control *target = control.get();
	const type t = type::get<gui::TextBox>();

	t.get_property("Placeholder").set_value(target, std::wstring(L"输入点什么"));
	t.get_property("Text").set_value(target, std::wstring(L"abc"));
	std::printf("  Text = %d chars, placeholder = %d chars\n",
				static_cast<int>(t.get_property("Text").get_value(target).get_value<std::wstring>().size()),
				static_cast<int>(t.get_property("Placeholder").get_value(target).get_value<std::wstring>().size()));
}

static void Step6_AllTypes()
{
	const auto types = type::get_types();
	std::printf("  registered types = %d\n", static_cast<int>(types.size()));

	int controls = 0;
	for (const type &t : types)
	{
		if (t.get_name() == "Panel" || t.get_name() == "Button" || t.get_name() == "Card" ||
			t.get_name() == "TextBlock" || t.get_name() == "TextBox")
		{
			++controls;
			std::printf("  %.12s props=%d\n", t.get_name().data(),
						static_cast<int>(t.get_properties().size()));
		}
	}
	std::printf("  controls = %d\n", controls);
}

//====================================================================
// 执行框架
//====================================================================
using StepFn = void (*)();

struct Step
{
	const char *label;
	StepFn fn;
};

static const Step kSteps[] = {
	{ "1 按名查控件类型", Step1_TypeLookup },
	{ "2 枚举互转", Step2_Enums },
	{ "3 元素工厂造控件", Step3_CreateControls },
	{ "4 TextBlock 属性按名读写", Step4_TextBlockProps },
	{ "5 TextBox 属性按名读写", Step5_TextBoxProps },
	{ "6 get_types 全量遍历", Step6_AllTypes },
};

static bool RunGuarded(const Step &step)
{
	std::printf("[run ] %s ... ", step.label);
	std::fflush(stdout);

	__try
	{
		step.fn();
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		std::printf("\n[FAIL] \"%s\" 崩溃，异常码 0x%08lX\n", step.label, GetExceptionCode());
		std::fflush(stdout);
		return false;
	}

	std::fflush(stdout);
	return true;
}

int main(int argc, char **argv)
{
	const bool raw = (argc > 1 && std::string(argv[1]) == "--raw");

	std::printf("TestRttr（主工程内实跑）\n");
	std::printf("  MSVC = %d, C++ = %ld, rttr = %s\n", _MSC_VER, _MSVC_LANG, RTTR_VERSION_STR);
	std::printf("  模式 = %s\n\n", raw ? "raw（不兜异常）" : "guarded（SEH 兜住）");
	std::fflush(stdout);

	// 控件文案属性会走 D2D/DWrite 建 TextLayout，控制台里得先把设备拉起来
	winrt::init_apartment(winrt::apartment_type::single_threaded);
	gui::D2D::Init();

	// 注册内容在 src/Core/Reflection.cpp（RTTR_REGISTRATION 静态注册）

	int failed = 0;
	for (const Step &step : kSteps)
	{
		if (raw)
		{
			std::printf("[run ] %s ...\n", step.label);
			std::fflush(stdout);
			step.fn();
			continue;
		}

		if (!RunGuarded(step))
		{
			++failed;
		}
	}

	std::printf("\n完成：%d 步崩溃\n", failed);
	return failed == 0 ? 0 : 1;
}
