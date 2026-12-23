# Kit 玻璃控件

运行 `TestGlass` 可以切换晨光和暮色背景、调整卡片的折射与磨砂强度，并试用输入框、复选框、单选框和步进器的玻璃外观。构建沿用工程的 MSVC 与 Windows SDK，CMake 调用 SDK 的 `fxc` 将着色器编入静态库。部署时无需携带 HLSL 源文件。

玻璃版控件使用独立类型。`GlassButton`、`GlassCard`、`GlassSlider`、`GlassSwitch`、`GlassCheckBox`、`GlassRadioButton`、`GlassTextBox` 和 `GlassStepper` 复用常规控件的布局与输入逻辑，玻璃材质和合成资源由 Kit 管理器维护。背景由玻璃层替换，控件自身的文案、标记与数值仍按原逻辑绘制在玻璃之上。

## 使用

```cpp
using namespace gui;
using namespace gui::ui;

auto* root = wnd.RootPanel();
gui::Glass::SetBackdrop(*root, [](ID2D1DeviceContext* dc, Size size) {
    dc->Clear(D2D1::ColorF(0x9acdfa));
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
    winrt::check_hresult(dc->CreateSolidColorBrush(D2D1::ColorF(0x3871bf), &brush));
    dc->FillEllipse({{size.Width * .5f, 35.f}, 64.f, 64.f}, brush.Get());
});
root->AddChild(GlassButton_(L"确定").Height(46).Corner(23));
root->AddChild(GlassSlider_().Value(60));
root->AddChild(GlassSwitch_(L"启用").IsChecked(true));
root->AddChild(GlassCheckBox_(L"色散").IsChecked(true));
root->AddChild(GlassRadioButton_(L"晨雾").GroupName(L"preset"));
root->AddChild(GlassTextBox_().Height(46).Corner(23).Placeholder(L"输入…"));
root->AddChild(GlassStepper_().Minimum(0).Maximum(36).Step(4).Value(32).Height(42).Corner(21));
```

- 八个玻璃控件默认使用默认材质，可通过构造参数或 `.Material(...)` 修改。普通控件不提供玻璃 DSL 链式方法。
- `GlassTextBox` 的玻璃层不参与焦点与选区逻辑：输入、光标、拖选和多行滚动仍由 `TextBox` 负责，玻璃只替换背景；控件失焦后玻璃保持原样。
- `GlassCheckBox` / `GlassRadioButton` 的标记与文案仍在玻璃之上绘制，选中状态、互斥分组和 Space 键行为与普通控件一致。
- `GlassStepper` 保持 `[-] 数值 [+]` 的三段命中区域与逐按钮悬停反馈；玻璃只替换外框背景，禁用态与非禁用态的数值颜色仍按 Fluent 规则切换。
- `GlassBackdrop` 用 DIP 坐标绘制容器的背景。框架管理绘制上下文及 BeginDraw 和 EndDraw。回调内可画图像、渐变或几何图形。捕获的数据应至少与回调一样长寿。
- 透镜采样最近的 `GlassBackdrop` 纹理。背景尺寸或 DPI 改变后会重绘。数据变化后调用 `gui::Glass::RefreshBackdrop(*root)`。静止时不需要定时器。
- 任意兄弟控件、窗口外桌面和其他透镜都不在该纹理内。没有指定背景源时，使用窗口内实时背景模糊、染色和光照，这条路径没有折射和色散。`gui::Glass::HasRefraction(control)` 可在首帧之后查询。
- `Background` 作为染色。建议用半透明色。高不透明度的控件背景会自动降低覆盖率。滑块和开关使用局部玻璃滑钮。
- 采用同一非零融合半径的兄弟透镜可以连接，每块最多考虑四个邻居。预留足够空间，避免父容器裁剪投影和连接处。

## 材质

```cpp
auto material = GlassMaterial().Blur(6).Refraction(.85f)
    .Dispersion(.2f).Highlight(1).Fusion(20);
```

| 参数 | 默认值 | 范围 |
| --- | --- | --- |
| Blur | 5 | 0–40 DIP |
| Refraction | 0.85 | 0–2 |
| Dispersion | 0.18 | 0–1 |
| Highlight | 1 | 0–2 |
| Fusion | 0 | 0–48 DIP |

## 验证

在已配置的 VS 开发环境中运行以下命令。

```powershell
cmake --build out/build/x64-debug --target TestKit TestGlass
ctest --test-dir out/build/x64-debug -R Kit --output-on-failure
```

`KitGlass` 检查 GPU 离屏像素、交互、DPI 和重新挂载。`KitGallery` 在隐藏窗口里加载示例并验证材质更新。
