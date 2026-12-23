#include <gui/Core/App.h>
#include <gui/Core/CompositionHost.h>
#include <gui/Dsl.h>
#include <cstdio>

bool VerifyKitPixels();

int main() try
{
    gui::App::Init();
    if (!VerifyKitPixels()) return 11;
    auto hwnd = CreateWindowExW(0,L"Static",L"",WS_POPUP,0,0,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!hwnd) return 1;
    gui::CompositionHost host;
    host.InitComposition(hwnd);
    host.HandleDpiChanged(96);
    host.HandleSize(800,600);
    auto& root = *host.RootPanel();
    using namespace gui::ui;
    auto button = GlassButton_(L"Glass").Size(160,48).Corner(24).self;
    root.AddChild(button);
    host.HandlePaint();
    if (gui::Glass::HasRefraction(*button)) return 2;
    int paints = 0;
    gui::Glass::SetBackdrop(root, [&](ID2D1DeviceContext* dc, gui::Size) {
        ++paints;
        dc->Clear(D2D1::ColorF(.4f,.5f,.8f));
    });
    host.HandlePaint();
    if (!gui::Glass::HasRefraction(*button) || paints != 1) return 3;
    auto toggle = GlassSwitch_(L"Light").Size(160,36).self;
    auto slider = GlassSlider_().Size(240,36).self;
    root.AddChild(toggle);
    root.AddChild(slider);
    host.HandlePaint();
    if (!gui::Glass::HasRefraction(*slider) || !gui::Glass::HasRefraction(*toggle)) return 12;
    host.HandleMouseDown(WM_LBUTTONDOWN,MAKELPARAM(16,66));
    host.HandleMouseUp(WM_LBUTTONUP,MAKELPARAM(16,66));
    host.HandleMouseDown(WM_LBUTTONDOWN,MAKELPARAM(120,102));
    host.HandleMouseUp(WM_LBUTTONUP,MAKELPARAM(120,102));
    host.HandlePaint();
    if (!toggle->IsChecked() || std::abs(slider->Value()-50) > 1) return 13;
    host.HandleMouseMove(0,MAKELPARAM(30,20));
    host.HandleMouseDown(WM_LBUTTONDOWN,MAKELPARAM(30,20));
    host.HandlePaint();
    host.HandleMouseUp(WM_LBUTTONUP,MAKELPARAM(30,20));
    host.HandlePaint();
    if (paints != 1) return 4;
    gui::Glass::RefreshBackdrop(root);
    host.HandlePaint();
    if (paints != 2) return 5;
    root.RemoveChild(button.get());
    if (gui::Glass::HasRefraction(*button)) return 6;
    root.AddChild(button);
    host.HandlePaint();
    if (!gui::Glass::HasRefraction(*button)) return 7;
    host.HandleDpiChanged(144);
    host.HandleSize(1200,900);
    host.HandlePaint();
    if (!gui::Glass::HasRefraction(*button) || paints != 3) return 14;
    gui::Glass::SetBackdrop(root, {});
    host.HandlePaint();
    if (gui::Glass::HasRefraction(*button)) return 8;
    gui::Glass::Clear(*button);
    host.HandlePaint();
    if (gui::Glass::Get(*button)) return 9;
    host.HandleDestroy();
    DestroyWindow(hwnd);
    std::puts("Kit glass tests passed");
    return 0;
}
catch (const winrt::hresult_error& e)
{
    std::fprintf(stderr,"Kit HRESULT 0x%08x %ls\n", unsigned(e.code().value), e.message().c_str());
    return 10;
}
