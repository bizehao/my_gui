// StackLayout headless 逻辑测试：不创建窗口/宿主，直接驱动 Measure/Arrange，
// 断言子元素的 DesiredSize / ActualOffset / 实际尺寸是否符合预期。
//
// 之所以能脱离宿主运行：Control::Measure 是纯逻辑；Control::Arrange 在无视觉时
// SyncVisual 会早退，布局结果（m_bounds / m_rootOrigin）仍会正确写入。

#include "gui/Controls/Panel.h"
#include "gui/Layout/StackLayout.h"

#include <cmath>
#include <cstdio>
#include <memory>

namespace
{
int g_pass = 0;
int g_fail = 0;

bool Near(float a, float b)
{
    return std::fabs(a - b) < 0.001f;
}

#define CHECK(cond)                                                                   \
    do                                                                                \
    {                                                                                 \
        if (cond)                                                                     \
        {                                                                             \
            ++g_pass;                                                                 \
        }                                                                             \
        else                                                                          \
        {                                                                             \
            ++g_fail;                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                             \
    } while (0)

#define CHECK_NEAR(actual, expected)                                                  \
    do                                                                                \
    {                                                                                 \
        const float _a = static_cast<float>(actual);                                  \
        const float _e = static_cast<float>(expected);                                \
        if (Near(_a, _e))                                                             \
        {                                                                             \
            ++g_pass;                                                                 \
        }                                                                             \
        else                                                                          \
        {                                                                             \
            ++g_fail;                                                                 \
            std::printf("FAIL %s:%d: %s = %f, expected %f\n", __FILE__, __LINE__,   \
                        #actual, _a, _e);                                            \
        }                                                                             \
    } while (0)

std::shared_ptr<gui::Control> MakeChild(double w, double h)
{
    auto c = std::make_shared<gui::Control>();
    c->PreferredWidth(w);
    c->PreferredHeight(h);
    return c;
}

//====================================================================
// 测试 A：垂直堆叠 + Collapsed 跳过 + 交叉轴默认 Stretch
//====================================================================
void TestVerticalBasic()
{
    auto panel = std::make_shared<gui::Panel>();
    auto stack = std::make_shared<gui::StackLayout>();
    stack->Orientation(gui::Orientation::Vertical);
    stack->Spacing(0.0f);
    panel->Layout(stack);

    auto c1 = MakeChild(100, 50);
    auto c2 = MakeChild(80, 40);
    c2->Visibility(gui::Visibility::Collapsed); // 应被跳过，不计入间距
    auto c3 = MakeChild(90, 60);
    panel->AddChild(c1);
    panel->AddChild(c2);
    panel->AddChild(c3);

    panel->Measure(gui::Size{ 200.0f, 300.0f });
    const gui::Size d = panel->DesiredSize();
    // 交叉轴(宽) = max(100, 90) = 100；主轴(高) = 50 + 60 = 110
    CHECK_NEAR(d.Width, 100.0f);
    CHECK_NEAR(d.Height, 110.0f);

    panel->Arrange(gui::Rect{ 0, 0, 200, 110 }, gui::Point{});

    // c1：交叉轴 Stretch → 宽 200；主轴起点 → (0,0)，高 50
    CHECK_NEAR(c1->ActualOffset().X, 0.0f);
    CHECK_NEAR(c1->ActualOffset().Y, 0.0f);
    CHECK_NEAR(c1->ActualWidth(), 200.0f);
    CHECK_NEAR(c1->ActualHeight(), 50.0f);

    // c2 collapsed：从未被 Arrange，保持默认 0
    CHECK_NEAR(c2->ActualWidth(), 0.0f);
    CHECK_NEAR(c2->ActualHeight(), 0.0f);

    // c3：紧跟 c1 → y = 50；交叉轴 Stretch → 宽 200；高 60
    CHECK_NEAR(c3->ActualOffset().X, 0.0f);
    CHECK_NEAR(c3->ActualOffset().Y, 50.0f);
    CHECK_NEAR(c3->ActualWidth(), 200.0f);
    CHECK_NEAR(c3->ActualHeight(), 60.0f);
}

//====================================================================
// 测试 B：水平堆叠 + spacing + margin + 交叉轴 Center/Stretch
//====================================================================
void TestHorizontalSpacingAndMargin()
{
    auto panel = std::make_shared<gui::Panel>();
    auto stack = std::make_shared<gui::StackLayout>();
    stack->Orientation(gui::Orientation::Horizontal);
    stack->Spacing(10.0f);
    panel->Layout(stack);

    auto c1 = MakeChild(100, 50);
    c1->Margin(gui::Thickness{ 0, 5, 0, 0 }); // Left = 5
    c1->VerticalAlignment(gui::VerticalAlignment::Center);
    auto c2 = MakeChild(80, 30);
    c2->Margin(gui::Thickness{ 10, 0, 0, 0 }); // Top = 10
    panel->AddChild(c1);
    panel->AddChild(c2);

    panel->Measure(gui::Size{ 500.0f, 200.0f });
    const gui::Size d = panel->DesiredSize();
    // 主轴(宽) = c1(100+5) + spacing10 + c2(80) = 195
    // 交叉轴(高) = max(c1:50, c2:30+10) = 50
    CHECK_NEAR(d.Width, 195.0f);
    CHECK_NEAR(d.Height, 50.0f);

    panel->Arrange(gui::Rect{ 0, 0, 195, 50 }, gui::Point{});

    // c1：x = 0 + Left5 = 5；交叉轴 Center 且内容等高 → y = 0；尺寸 100x50
    CHECK_NEAR(c1->ActualOffset().X, 5.0f);
    CHECK_NEAR(c1->ActualOffset().Y, 0.0f);
    CHECK_NEAR(c1->ActualWidth(), 100.0f);
    CHECK_NEAR(c1->ActualHeight(), 50.0f);

    // c2：主轴位置 = c1占(5+100) + spacing10 = 115；交叉轴 Stretch 扣 Top10 → 高 40，y = 10
    CHECK_NEAR(c2->ActualOffset().X, 115.0f);
    CHECK_NEAR(c2->ActualOffset().Y, 10.0f);
    CHECK_NEAR(c2->ActualWidth(), 80.0f);
    CHECK_NEAR(c2->ActualHeight(), 40.0f);

    // 间距验证：c1 右边缘 105，c2 左边缘 115 → 间隙正好 10
    CHECK_NEAR(c2->ActualOffset().X - (c1->ActualOffset().X + c1->ActualWidth()), 10.0f);
}

//====================================================================
// 测试 C：交叉轴 Bottom 对齐（容器交叉轴大于内容）
//====================================================================
void TestCrossAxisBottom()
{
    auto panel = std::make_shared<gui::Panel>();
    auto stack = std::make_shared<gui::StackLayout>();
    stack->Orientation(gui::Orientation::Horizontal);
    panel->Layout(stack);

    auto c1 = MakeChild(100, 50);
    c1->VerticalAlignment(gui::VerticalAlignment::Bottom);
    panel->AddChild(c1);

    panel->Measure(gui::Size{ 300.0f, 200.0f });
    panel->Arrange(gui::Rect{ 0, 0, 300, 200 }, gui::Point{});

    // 交叉轴槽高 200，Bottom → y = 200 - 50 = 150；不 Stretch → 高保持 50
    CHECK_NEAR(c1->ActualOffset().Y, 150.0f);
    CHECK_NEAR(c1->ActualHeight(), 50.0f);
    CHECK_NEAR(c1->ActualWidth(), 100.0f);
}

//====================================================================
// 测试 D：属性（方向切换同步 IndexBasedLayoutOrientation、负 spacing clamp）
//====================================================================
void TestProperties()
{
    auto stack = std::make_shared<gui::StackLayout>();

    CHECK(stack->Orientation() == gui::Orientation::Vertical);
    CHECK(stack->IndexBasedLayoutOrientation() == gui::IndexBasedLayoutOrientation::Vertical);

    stack->Orientation(gui::Orientation::Horizontal);
    CHECK(stack->Orientation() == gui::Orientation::Horizontal);
    CHECK(stack->IndexBasedLayoutOrientation() == gui::IndexBasedLayoutOrientation::Horizontal);

    stack->Spacing(-5.0f); // 负值应 clamp 为 0
    CHECK_NEAR(stack->Spacing(), 0.0f);

    stack->Spacing(12.0f);
    CHECK_NEAR(stack->Spacing(), 12.0f);
}
} // namespace

//int main()
//{
//    TestVerticalBasic();
//    TestHorizontalSpacingAndMargin();
//    TestCrossAxisBottom();
//    TestProperties();
//
//    std::printf("\n=== StackLayout 测试：%d passed, %d failed ===\n", g_pass, g_fail);
//    return g_fail == 0 ? 0 : 1;
//}
