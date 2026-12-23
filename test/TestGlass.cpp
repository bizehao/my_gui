// Kit 玻璃演示。背景直接在 GPU 纹理上绘制，所有子控件共用同一张折射源。
#include <gui/Core/App.h>
#include <gui/Core/Window.h>
#include <gui/Dsl.h>
#include <d2d1_1helper.h>

using namespace gui;
using namespace gui::ui;

namespace
{
    void Landscape(ID2D1DeviceContext* dc, Size size, bool dusk)
    {
        using Microsoft::WRL::ComPtr;
        using D2D1::ColorF;
        const float w = size.Width, h = size.Height;
        dc->Clear(ColorF(dusk ? 0xf6cbbd : 0xb1dcfb));
        auto glow = [&](float x, float y, float radius, UINT32 rgb)
        {
            D2D1_GRADIENT_STOP stops[] = {{0,ColorF(rgb)}, {1,ColorF(rgb,0)}};
            ComPtr<ID2D1GradientStopCollection> colors;
            winrt::check_hresult(dc->CreateGradientStopCollection(stops,2,&colors));
            ComPtr<ID2D1RadialGradientBrush> brush;
            winrt::check_hresult(dc->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties({x*w,y*h},{},radius*w,radius*h),colors.Get(),&brush));
            dc->FillRectangle({0,0,w,h},brush.Get());
        };
        glow(.16f,.16f,.72f,0xfff6df);
        glow(.95f,.38f,.58f,dusk ? 0xec7f72 : 0x7394ff);
        glow(.24f,.78f,.61f,dusk ? 0xd887b2 : 0x56c2ca);
        ComPtr<ID2D1SolidColorBrush> pen;
        winrt::check_hresult(dc->CreateSolidColorBrush(ColorF(0xfff8d6),&pen));
        const float r = std::min(w,h)*.155f;
        dc->FillEllipse({{w*.78f,h*.23f},r,r},pen.Get());
        // 曲线横穿透镜边界，便于观察边缘偏折与色散。
        for (int i=0; i<3; ++i)
        {
            const float x = w*(.22f+.34f*i), y = h*(1.27f-.08f*i);
            pen->SetColor(ColorF(i==0 ? 0x277591 : i==1 ? 0x3166bb : 0x352f85,.63f));
            dc->FillEllipse({{x,y},w*.75f,h*.67f},pen.Get());
            pen->SetColor(ColorF(0xfffcf6,.53f));
            for (int j=0; j<9; ++j)
                dc->DrawEllipse({{x,y},w*.75f+9*j,h*.67f+9*j},pen.Get(),j==0 ? 3.f : 1.f);
        }
    }

    GlassButtonNode Pill(const wchar_t* text)
    {
        return GlassButton_(text, GlassMaterial().Blur(2).Fusion(20)).Height(46).Width(112)
            .Corner(23).BorderThickness(0).Background("#36FFFFFF").Foreground("#14263E");
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int show)
{
    App::Init();
    const bool verify = std::wstring_view(args) == L"--verify";
    bool dusk = false;
    Window wnd(L"Kit · 液态玻璃");
    wnd.SetSize(860,900);
    wnd.SetMinSize(760,760);
    wnd.SetCenter();
    auto* root = wnd.RootPanel();
    gui::Glass::SetBackdrop(*root, [&](auto* dc, Size size) { Landscape(dc,size,dusk); });
    root->JustifyContent(FlexJustify::Center);
    auto sample = GlassCard_(FlexDirection::Column, 12, 0, GlassMaterial().Blur(6))
        .Corner(32).Padding(28).Shadow(18,.14f,6)
        .Background("#42FFFFFF").Children({
            Text_(L"远山与海").FontSize(28).FontWeight(FontWeight::SemiBold).Foreground("#122842"),
            Text_(L"切换晨光与暮色，观察玻璃边缘的光线变化。").FontSize(14).Foreground("#CC14263E"),
            Flex_(FlexDirection::Row,0,6).Padding(6).Children({
                Pill(L"晨光").OnClick([&] { dusk = false; gui::Glass::RefreshBackdrop(*root); }),
                Pill(L"暮色").OnClick([&] { dusk = true; gui::Glass::RefreshBackdrop(*root); }),
            })
        }).self;

    auto update = [sample](float blur, float bend) {
        auto material = *gui::Glass::Get(*sample);
        gui::Glass::Set(*sample, material.Blur(blur).Refraction(bend));
    };
    auto blur = GlassSlider_().Maximum(22).Value(6).self;
    auto bend = GlassSlider_().Maximum(2).Value(.85).self;
    blur->ValueChanged([update, other=std::weak_ptr<GlassSlider>(bend)](double value) {
        if (auto slider = other.lock()) update(float(value),float(slider->Value()));
    });
    bend->ValueChanged([update,blur](double value) { update(float(blur->Value()),float(value)); });

    //==================== 更多玻璃控件 ====================

    auto note = GlassTextBox_(L"", GlassMaterial().Blur(5)).Height(46).Corner(23)
        .Padding(12).BorderThickness(0).Background("#33FFFFFF")
        .Foreground("#14263E").PlaceholderColor("#9914263E")
        .FontSize(14).Placeholder(L"写点什么，试试输入与选区…").self;

    auto selectable = [](auto node)
    {
        return node.Height(40).Corner(20).Padding(10)
            .Background("#2EFFFFFF").Foreground("#14263E");
    };
    auto glow = selectable(GlassCheckBox_(L"色散", GlassMaterial().Blur(4))).IsChecked(true).self;
    auto soft = selectable(GlassCheckBox_(L"柔光", GlassMaterial().Blur(4))).self;
    auto misty = selectable(GlassRadioButton_(L"晨雾", GlassMaterial().Blur(4)))
        .GroupName(L"preset").IsChecked(true).self;
    auto clear = selectable(GlassRadioButton_(L"清透", GlassMaterial().Blur(4)))
        .GroupName(L"preset").self;
    glow->CheckedChanged([sample](bool on) {
        auto material = *gui::Glass::Get(*sample);
        gui::Glass::Set(*sample, material.Dispersion(on ? .18f : 0.f));
    });
    soft->CheckedChanged([sample](bool on) {
        auto material = *gui::Glass::Get(*sample);
        gui::Glass::Set(*sample, material.Highlight(on ? 1.f : .35f));
    });
    misty->CheckedChanged([blur](bool on) { if (on) blur->Value(6); });
    clear->CheckedChanged([blur](bool on) { if (on) blur->Value(14); });

    auto corner = GlassStepper_(GlassMaterial().Blur(4)).Height(42).Corner(21)
        .BorderThickness(0).Background("#2EFFFFFF").Minimum(0).Maximum(36).Step(4).Value(32).self;
    corner->ValueChanged([sample](double value) { sample->CornerRadius(float(value)); });

    root->AddChild(Panel_(Stack_(Orientation::Vertical,18)).Width(680)
        .AlignSelf(FlexAlign::Center).Padding(12).Children({
            Text_(L"Liquid Glass").FontSize(38).FontWeight(FontWeight::SemiBold).Foreground("#14263E"),
            sample,
            GlassCard_(FlexDirection::Column,12,0,GlassMaterial().Blur(12)).Corner(30)
                .Background("#94FFFFFF").Padding(26).Shadow(18,.12f,6).Children({
                    Flex_(FlexDirection::Row,0,18).AlignItems(FlexAlign::Center).Children({
                        Text_(L"磨砂").Width(54).FontSize(15).Foreground("#14263E"),
                        FlexItem(blur).Grow(1).Basis(0),
                    }),
                    Flex_(FlexDirection::Row,0,18).AlignItems(FlexAlign::Center).Children({
                        Text_(L"折射").Width(54).FontSize(15).Foreground("#14263E"),
                        FlexItem(bend).Grow(1).Basis(0),
                    }),
                    Flex_(FlexDirection::Row,0,16).AlignItems(FlexAlign::Center)
                        .JustifyContent(FlexJustify::SpaceBetween).Children({
                            GlassSwitch_(L"边缘高光").IsChecked(true).Height(38)
                                .OnCheckedChanged([sample](bool on) {
                                    auto material = *gui::Glass::Get(*sample);
                                    gui::Glass::Set(*sample, material.Highlight(on ? 1.f : 0.f));
                                }),
                            GlassButton_(L"重置参数").Corner(21).Height(42).Width(112)
                                .Accent(true).BorderThickness(0)
                                .OnClick([blur,bend,corner] {
                                    blur->Value(6); bend->Value(.85); corner->Value(32);
                                })
                        })
                }),
            GlassCard_(FlexDirection::Column,12,0,GlassMaterial().Blur(8)).Corner(30)
                .Background("#7AFFFFFF").Padding(24).Shadow(18,.12f,6).Children({
                    Text_(L"输入与选择").FontSize(17).FontWeight(FontWeight::SemiBold).Foreground("#14263E"),
                    FlexItem(note),
                    Flex_(FlexDirection::Row,0,12).AlignItems(FlexAlign::Center).Children({
                        FlexItem(glow),
                        FlexItem(soft),
                    }),
                    Flex_(FlexDirection::Row,0,12).AlignItems(FlexAlign::Center).Children({
                        FlexItem(misty),
                        FlexItem(clear),
                    }),
                    Flex_(FlexDirection::Row,0,16).AlignItems(FlexAlign::Center).Children({
                        Text_(L"圆角").Width(54).FontSize(15).Foreground("#14263E"),
                        FlexItem(corner),
                        GlassButton_(L"清除").Corner(21).Height(42).Width(96)
                            .Background("#2EFFFFFF").BorderThickness(0)
                            .Foreground("#14263E").OnClick([note] { note->Text(L""); })
                    })
                })
        }));
    wnd.Show(verify ? SW_HIDE : show);
    if (verify)
    {
        ::SendMessageW(wnd.Handle(), WM_PAINT, 0, 0);
        const bool ready = gui::Glass::HasRefraction(*sample) && gui::Glass::HasRefraction(*blur) &&
            gui::Glass::HasRefraction(*bend) && gui::Glass::HasRefraction(*note) &&
            gui::Glass::HasRefraction(*corner) && gui::Glass::HasRefraction(*glow) &&
            gui::Glass::HasRefraction(*misty) && sample->ActualWidth() > 400 &&
            blur->ActualWidth() > 100 && note->ActualWidth() > 200;
        dusk = true;
        gui::Glass::RefreshBackdrop(*root);
        blur->Value(12);
        bend->Value(1.5);
        corner->Value(12);
        ::SendMessageW(wnd.Handle(), WM_PAINT, 0, 0);
        const bool updated = gui::Glass::Get(*sample)->Blur() == 12 &&
            gui::Glass::Get(*sample)->Refraction() == 1.5f && sample->CornerRadius() == 12.f;
        wnd.Close();
        return ready && updated ? 0 : 1;
    }
    return App::Get().Run();
}
