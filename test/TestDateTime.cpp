//====================================================================
//  CalendarView / DatePicker / TimePicker 演示
//====================================================================

#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

namespace
{
	using namespace gui::ui;

	CardNode Card()
	{
		return Card_(gui::FlexDirection::Column, 10)
			.Background("#FFFFFFFF")
			.Corner(12)
			.Border(1, "#FFE5E7EB")
			.Padding(16)
			.Shadow(14.0f, 0.08f, 4.0f);
	}

	TextBlockNode Hint(std::wstring text)
	{
		return Text_(std::move(text)).FontSize(12).Foreground("#FF6B7280");
	}

	TextBlockNode Value(std::wstring text)
	{
		return Text_(std::move(text)).FontSize(12).Foreground("#FF374151");
	}

	std::wstring Describe(std::optional<gui::Date> value)
	{
		return value.has_value() ? L"当前值：" + value->ToString() : L"当前值：空";
	}

	std::wstring Describe(std::optional<gui::TimeOfDay> value)
	{
		return value.has_value() ? L"当前值：" + value->ToString() : L"当前值：空";
	}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
	gui::App::Init();
	gui::App &app = gui::App::Get();

	gui::Window wnd(L"CalendarView / DatePicker / TimePicker 演示");
	wnd.SetMinSize(1000, 700);
	wnd.SetSize(1140, 900);
	wnd.SetCenter();

	const gui::Date today = gui::Date::Today();

	//==================== 月历 ====================

	auto calendarValue = Value(Describe(today));
	auto calendar = CalendarView_()
		.SelectedDate(today)
		.OnSelectedDateChanged([calendarValue](std::optional<gui::Date> value) mutable
		{
			calendarValue.self->Text(Describe(value));
		});

	// 限定范围：本月 5 号 ~ 下个月 20 号
	auto limited = CalendarView_()
		.SelectedDate(today)
		.MinDate(today.AddDays(-10))
		.MaxDate(today.AddMonths(1).AddDays(10));

	//==================== DatePicker ====================

	auto dateValue = Value(Describe(today));
	auto datePicker = DatePicker_()
		.Date(today)
		.OnDateChanged([dateValue](std::optional<gui::Date> value) mutable
		{
			dateValue.self->Text(Describe(value));
		});

	auto datePickerEmpty = DatePicker_()
		.PlaceholderText(L"请选择日期")
		.MinDate(today.AddDays(-7))
		.MaxDate(today.AddDays(30));

	//==================== TimePicker ====================

	auto timeValue = Value(Describe(gui::TimeOfDay{ 9, 30 }));
	auto timePicker = TimePicker_()
		.Time(9, 30)
		.OnTimeChanged([timeValue](std::optional<gui::TimeOfDay> value) mutable
		{
			timeValue.self->Text(Describe(value));
		});

	auto timePicker12 = TimePicker_()
		.Time(14, 5)
		.Use24Hour(false)
		.Width(160);

	auto disabledPicker = DatePicker_()
		.Date(today)
		.Enabled(false);

	auto disabledTime = TimePicker_()
		.Time(8, 0)
		.Enabled(false);

	auto root = Flex_(gui::FlexDirection::Column, 14)
		.Grow(1).Basis(0)
		.Padding(24)
		.Background("#FFF3F5F9")
		.Children({
			Text_(L"CalendarView / DatePicker / TimePicker").FontSize(22).Foreground("#FF111827"),
			Hint(L"月历点日期格选中、点左右箭头翻月；选择器点击输入框打开浮层"),

			Card().Children({
				Text_(L"CalendarView").FontSize(14).Foreground("#FF111827"),
				Flex_(gui::FlexDirection::Row, 24)
					.AlignItems(gui::FlexAlign::Start)
					.Children({
						Flex_(gui::FlexDirection::Column, 8)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								calendar,
								calendarValue,
							}),
						Flex_(gui::FlexDirection::Column, 8)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"MinDate / MaxDate 限制范围（今天 -10 天 ~ +1 个月 +10 天）"),
								limited,
							}),
					}),
			}),

			Card().Children({
				Text_(L"DatePicker / TimePicker").FontSize(14).Foreground("#FF111827"),
				Flex_(gui::FlexDirection::Row, 20)
					.AlignItems(gui::FlexAlign::Start)
					.Children({
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"DatePicker"),
								datePicker,
								dateValue,
							}),
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"24 小时制"),
								timePicker,
								timeValue,
							}),
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"12 小时制"),
								timePicker12,
							}),
					}),
			}),

			Card().Children({
				Text_(L"空值（占位文本）/ 禁用").FontSize(14).Foreground("#FF111827"),
				Flex_(gui::FlexDirection::Row, 20)
					.AlignItems(gui::FlexAlign::Start)
					.Children({
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"未选日期 + 范围限制"),
								datePickerEmpty,
							}),
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"IsEnabled(false)"),
								disabledPicker,
							}),
						Flex_(gui::FlexDirection::Column, 6)
							.AlignItems(gui::FlexAlign::Start)
							.Children({
								Hint(L"IsEnabled(false)"),
								disabledTime,
							}),
					}),
			}),
		});

	wnd.RootPanel()->AddChild(root);

	wnd.Show(nCmdShow);
	return app.Run();
}
