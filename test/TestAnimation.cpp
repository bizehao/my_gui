//====================================================================
//  属性动画演示：ObjectAnimator / ValueAnimator / AnimatorSet
//
//    * 圆角呼吸：ObjectAnimator + RepeatMode::Reverse
//    * 数值 / 颜色：ValueAnimator 更新事件、ObjectAnimator 写 Slider / TextBlock
//    * 编排：AnimatorSet::Play(...).With(...).Before(...)，播完自动重播
//====================================================================

#include <gui/Animation/AnimatorSet.h>
#include <gui/Animation/ObjectAnimator.h>
#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>

#include <format>
#include <memory>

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

    FlexNode Row(std::initializer_list<FlexItem> items)
    {
        return Flex_(gui::FlexDirection::Row, 16)
            .AlignItems(gui::FlexAlign::Center)
            .Children(items);
    }
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int nCmdShow)
{
    gui::App::Init();
    gui::App &app = gui::App::Get();

    gui::Window wnd(L"属性动画演示");
    wnd.SetMinSize(640, 600);
    wnd.SetSize(800, 680);
    wnd.SetCenter();

    //----------------------------------------------------------------
    // 1. 圆角呼吸：ObjectAnimator + 无限循环 + 倒放
    //----------------------------------------------------------------
    auto roundBox = Rect_().Size(120, 72).Background("#FF4F6BED").Corner(4);
    auto roundBreath = gui::ObjectAnimator::OfFloat(roundBox.self,
        &gui::Control::CornerRadius, &gui::Control::CornerRadius, { 4.0f, 36.0f });
    roundBreath->Duration(900)
        .RepeatCount(-1)
        .RepeatMode(gui::RepeatMode::Reverse)
        .SetInterpolator(gui::Interpolators::AccelerateDecelerate())
        .Start();

    //----------------------------------------------------------------
    // 2. 数值进度：ValueAnimator 更新事件 + ObjectAnimator 写 double 属性
    //----------------------------------------------------------------
    auto percentText = Text_(L"0%").FontSize(20).FontWeight(gui::FontWeight::SemiBold).Foreground("#FF111827");
    auto percentAnim = gui::ValueAnimator::OfFloat({ 0.0f, 100.0f });
    percentAnim->Duration(1600)
        .RepeatCount(-1)
        .RepeatMode(gui::RepeatMode::Reverse)
        .SetInterpolator(gui::Interpolators::AccelerateDecelerate());
    percentAnim->AddUpdateListener([percentText](gui::ValueAnimator &animator)
    {
        percentText.self->Text(std::format(L"{:.0f}%", animator.AnimatedFloat()));
    });
    percentAnim->Start();

    auto sliderValueText = Text_(L"0").FontSize(14).Foreground("#FF6B7280");
    auto slider = Slider_().Minimum(0).Maximum(100).Value(0);
    auto sliderAnim = gui::ObjectAnimator::OfFloat(slider.self,
        &gui::Slider::Value, &gui::Slider::Value, { 0.0f, 100.0f });
    sliderAnim->Duration(1600)
        .RepeatCount(-1)
        .RepeatMode(gui::RepeatMode::Reverse)
        .SetInterpolator(gui::Interpolators::CubicBezier(0.4f, 0.0f, 0.2f, 1.0f));
    sliderAnim->AddUpdateListener([sliderValueText](gui::ValueAnimator &animator)
    {
        sliderValueText.self->Text(std::format(L"{:.0f}", animator.AnimatedFloat()));
    });
    sliderAnim->Start();

    //----------------------------------------------------------------
    // 3. 颜色：ObjectAnimator 写 Color 属性
    //----------------------------------------------------------------
    auto colorTitle = Text_(L"Color Animator").FontSize(18)
        .FontWeight(gui::FontWeight::SemiBold).Foreground("#FF111827");
    auto colorAnim = gui::ObjectAnimator::OfColor(colorTitle.self,
        &gui::TextBlock::Foreground, &gui::TextBlock::Foreground,
        {
            gui::Colors::FromArgb(0xFF, 0x11, 0x18, 0x27),
            gui::Colors::FromArgb(0xFF, 0x4F, 0x6B, 0xED),
            gui::Colors::FromArgb(0xFF, 0xE0, 0x4F, 0x8A),
        });
    colorAnim->Duration(2400).RepeatCount(-1).Start();

    //----------------------------------------------------------------
    // 4. 编排队列：a、b 同时圆角展开，两者都结束后 c 加粗边框，然后循环
    //----------------------------------------------------------------
    auto boxA = Rect_().Size(56, 56).Background("#FF4F6BED").Corner(2);
    auto boxB = Rect_().Size(56, 56).Background("#FF34C759").Corner(2);
    auto boxC = Rect_().Size(56, 56).Background("#FFF2F2F7").Border(1, "#FF9CA3AF").Corner(2);

    auto roundA = gui::ObjectAnimator::OfFloat(boxA.self,
        &gui::Control::CornerRadius, &gui::Control::CornerRadius, { 2.0f, 28.0f });
    roundA->Duration(450).SetInterpolator(gui::Interpolators::Overshoot(1.6f));
    auto roundB = gui::ObjectAnimator::OfFloat(boxB.self,
        &gui::Control::CornerRadius, &gui::Control::CornerRadius, { 2.0f, 28.0f });
    roundB->Duration(450).SetInterpolator(gui::Interpolators::Overshoot(1.6f));
    auto thickC = gui::ObjectAnimator::OfFloat(boxC.self,
        &gui::Control::BorderThickness, &gui::Control::BorderThickness, { 1.0f, 8.0f });
    thickC->Duration(450).SetInterpolator(gui::Interpolators::AccelerateDecelerate());

    auto set = std::make_shared<gui::AnimatorSet>();
    set->Play(roundA).With(roundB).Before(thickC);

    // 播完回到起点再播一次（依赖式编排 + onEnd 重启）
    std::weak_ptr<gui::AnimatorSet> weakSet = set;
    set->AddListener(gui::AnimatorListener{
        .onEnd = [weakSet](gui::Animator &)
        {
            if (auto restarted = weakSet.lock())
            {
                restarted->Start();
            }
        } });
    set->Start();

    //----------------------------------------------------------------
    // 布局
    //----------------------------------------------------------------
    auto root = Flex_(gui::FlexDirection::Column, 14)
        .Grow(1).Basis(0)
        .Padding(24)
        .Background("#FFF3F5F9")
        .Children({
            Text_(L"属性动画").FontSize(22).Foreground("#FF111827"),
            Text_(L"ValueAnimator / ObjectAnimator / AnimatorSet（对齐 Android 属性动画）")
                .FontSize(12).Foreground("#FF6B7280"),

            Card().Children({
                Text_(L"ObjectAnimator：圆角呼吸").FontSize(14).Foreground("#FF111827"),
                Row({ roundBox, Text_(L"RepeatMode::Reverse").FontSize(12).Foreground("#FF6B7280") }),
            }),

            Card().Children({
                Text_(L"ValueAnimator：更新事件驱动").FontSize(14).Foreground("#FF111827"),
                Row({ percentText, FlexItem(slider).Grow(1), sliderValueText }),
                colorTitle,
            }),

            Card().Children({
                Text_(L"AnimatorSet：Play / With / Before").FontSize(14).Foreground("#FF111827"),
                Row({ boxA, boxB, boxC }),
                Text_(L"a、b 同时展开圆角，结束后 c 加粗边框，完成后自动重播")
                    .FontSize(12).Foreground("#FF6B7280"),
            }),
        });

    wnd.RootPanel()->AddChild(root);

    wnd.Show(nCmdShow);
    return app.Run();
}
