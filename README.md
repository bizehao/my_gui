# my_gui

用 C++23 写的原生 Windows 桌面 GUI 库。窗口由 WTL/ATL 承载，界面渲染在 Windows.UI.Composition 的视觉树上：每个控件一块 CompositionDrawingSurface，内容用 Direct2D 画；布局交给 Yoga（Flexbox 语义）；界面可以用运行时加载的 XAML 子集描述，也可以直接用 C++ 或类型安全的 DSL 构建。

目标是「WinUI 的观感与开发体验，原生 C++ 的体积与掌控力」——不引入托管运行时，也没有自己的脚本层或中间语言。

## 效果图

### 控件总览 · GalleryExample

左侧按控件切换，右侧实时渲染该控件的演示。

![控件总览](docs/images/gallery.png)

### 深海观测台 · HadalExample

声呐极坐标图、水听器曲线与虚拟化记录列表全部由 Direct2D 自绘，数据为本地模拟。

![深海观测台](docs/images/hadal.png)

### 音乐与频谱 · MusicPlayerExample

WASAPI 回环采集 + FFT，20 种 2D/3D 频谱样式，右侧是虚拟化音乐库。

![音乐与频谱](docs/images/musicplayer.png)

### HLSL 实时预览 · D3DViewExample

左侧 D3D11 画面由右侧编辑的像素着色器直出，停止输入即自动编译。

![HLSL 实时预览](docs/images/d3dview.png)

### 最小 XML 界面 · ButtonXmlExample

一个 XML 文件描述的界面：主题切换、图片（含 SVG）、可拖动分栏。

![最小 XML 界面](docs/images/buttonxml.png)

## 为什么用它

| 优势 | 说明 |
| --- | --- |
| 真·GPU 合成 | 控件是 Composition 树里的 SpriteVisual，没有 HWND 子窗口，也没有整窗重绘。每块表面带脏标记、按需重绘，滚动和动画不会牵动其它控件 |
| 现代布局语义 | Yoga 提供的 Flexbox：FlexDirection / Gap / FlexGrow / AlignItems / JustifyContent / 百分比 / auto，与 Web、React Native 的心智模型一致，告别手写 WM_SIZE 坐标计算 |
| 界面可在运行时描述 | 内置 XAML 子集加载器 + rttr 反射，按元素名实例化控件。改 .xml 不用重新编译；同一份界面也能在 C++ 里用链式 DSL 写，编译期就能查错 |
| 主题是数据 | 颜色、字号、圆角、内边距全在 res/Theme/Fluent.xml 里，{StaticResource} / {ThemeResource} 两种引用；切换明暗或自定义主题只重放绑定，界面实例与事件绑定保持不变 |
| 一切皆依赖属性 | 样式、动画、主题绑定、标记语言写入都建立在 DependencyProperty 上，自定义控件接入这些能力不需要额外适配 |
| 3D 是一等公民 | D3DView 把 HLSL 像素着色器直接画进界面（复用合成设备，无 CPU 回读、无子交换链），适合频谱、可视化、实时预览 |
| 依赖极少 | 只有 Yoga（布局）、rttr（反射）、WTL 与 Windows SDK。没有 Qt、没有 WebView、没有中间层运行时 |

## 快速开始

环境要求：Windows 10 2004+ / Windows 11、MSVC（C++23）、Windows SDK 10（需要 fxc 与 cppwinrt 头文件）、WTL、vcpkg 中的 yoga。

~~~powershell
# MY_VCPKG_ROOT 指向 vcpkg 安装目录（CMakePresets.json 会读它）
cmake --preset x64-debug
cmake --build out/build/x64-debug --target ButtonXmlExample
.\out\build\x64-debug\bin\ButtonXmlExample.exe
~~~

x64-release 预设同样可用；示例与测试的构建目标见各自的 README。

### 用 XML 描述界面

~~~xml
<Panel FlexDirection="Column" RowGap="20" Padding="24">
    <TextBlock FontSize="30" FontWeight="Bold" Foreground="#E81123" Text="三个按钮"/>

    <Panel FlexDirection="Row" ColumnGap="10">
        <Button Name="Light" Text="浅色"/>
        <Button Name="Dark"  Text="深色"/>
        <Button Name="About" Text="关于" CornerRadius="{StaticResource ButtonRadius}"/>
    </Panel>

    <ImageView Source="icon.svg" Stretch="Uniform" Width="32" Height="32"/>
</Panel>
~~~

~~~cpp
gui::App::Init();

gui::markup::Document doc = gui::markup::LoadFile(L"buttons.xml");   // 失败抛 MarkupError（带行列号）
gui::Window window(L"XML 布局");
window.RootPanel()->AddChild(doc.root);

doc.Find<gui::Button>(L"Dark").Click([] { gui::theme::SetDark(true); });  // 切主题：绑定自动重放
window.Show(SW_SHOW);
return gui::App::Get().Run();
~~~

### 用 DSL 构建界面

~~~cpp
using namespace gui::ui;

window.RootPanel()->AddChild(
    Panel_(Stack_(Vertical, 10))
        .Padding(10)
        .Background("#77565596")
        .Children({
            Text_(L"Hello my_gui").FontSize(24),
            Button_(L"OK").OnClick([] { /* ... */ }),
            ImageView_(L"icon.svg", gui::Stretch::Uniform).Size(32, 32),
        })
);
~~~

### 用纯 C++

~~~cpp
auto button = std::make_shared<gui::Button>();
button->Text(L"点我");
button->Click([] { /* ... */ });
window.RootPanel()->AddChild(button);
~~~

## 控件

| 分类 | 控件 |
| --- | --- |
| 布局与容器 | Panel（Flex / 绝对定位）、Card（圆角容器，可带背景模糊）、SplitContainer（可拖动分栏）、ScrollView、TabView、TreeView、VirtualListView（虚拟化长列表） |
| 文本 | TextBlock、TextBox |
| 按钮与选择 | Button、CheckBox、RadioButton、Switch |
| 取值 | Slider、Stepper、ColorPicker |
| 日期时间 | CalendarView、DatePicker、TimePicker、Clock |
| 媒体与图形 | ImageView（PNG / JPG / BMP / GIF 与 SVG）、D3DView（HLSL 像素着色器） |
| 玻璃材质 | GlassButton、GlassCard、GlassSlider、GlassSwitch、GlassCheckBox、GlassRadioButton、GlassTextBox、GlassStepper |
| 浮层与外壳 | Popup、ContextMenu、ToolTip、Dialog、Window、DebugWindow |

所有控件都能在 XML 里按元素名使用，例如 ImageView 写成 Source、Stretch 两个属性即可；属性表由 src/Core/Reflection.cpp 集中注册，派生控件继承基类属性。

SplitContainer 的两个子元素自动进 Pane1 / Pane2：

~~~xml
<SplitContainer Orientation="Horizontal" SplitOffset="170" SplitterWidth="6"
                MinPane1Length="90" MinPane2Length="140" FlexGrow="1">
    <Panel>左栏</Panel>
    <Panel>右栏</Panel>
</SplitContainer>
~~~

## 主题与资源

- res/Theme/Fluent.xml 既是主题文件，也是 App 顶层资源字典；Color / Double / Float / String / LengthValue / DimensionValue / Thickness 等标签与 C++ 变量类型一一对应。
- 任意控件都能声明 Resources 与 ThemeDictionaries，子控件沿父链查找，局部资源遮蔽上层同名项；主题名不限于 Light / Dark。
- {StaticResource} 在解析时求值；{ThemeResource} 登记为「属性 + 资源键」绑定，切主题只重放绑定，不重建界面。
- 支持主题文件热重载：ThemeResources::Instance().EnableHotReload(...)，改颜色不用重启。
- 文件缺失或解析失败时保持编译期默认值（Fluent 浅色），不会白屏。

## 动画

ValueAnimator / ObjectAnimator / AnimatorSet 组合 Interpolator 驱动任意依赖属性：

~~~cpp
// 把 Stepper 的数值从当前值动画到 100
auto anim = gui::ObjectAnimator::OfFloat(stepper, &gui::Stepper::Value, &gui::Stepper::Value, {100.0f});
anim->Duration(500)->SetInterpolator(std::make_shared<gui::DecelerateInterpolator>())->Start();
~~~

- 时间轴由进程级 AnimationClock 每帧推进（DispatcherQueueTimer，约 60 Hz），也可手动 Advance(ms) 逐步驱动，方便测试。
- 目标对象用 weak_ptr 持有，控件销毁后动画自动失效，不会访问悬垂指针。
- AnimatorSet 支持 PlayTogether / PlaySequentially 与 Play(a).With(b).After(c) 式的依赖编排。
- HoverAnimation 以附加属性的形式给控件挂悬停过渡，按钮的悬停与按下反馈就是这套机制。

## 渲染架构

~~~
HWND（单个，WTL 消息循环）
 └─ Windows.UI.Composition 视觉树
     └─ 每个控件 → SpriteVisual + CompositionDrawingSurface（共享图集）
         ├─ Direct2D（DIP 坐标）    ← 文本、图形、位图、SVG
         └─ Direct3D11（仅 D3DView） ← HLSL 像素着色器直出
布局：Yoga（Flexbox）→ 脏标记 → 只重绘受影响的表面
~~~

- 控件自绘走 D2D::SurfaceDrawScope，拿到 ID2D1DeviceContext 与内容区尺寸，布局单位是 DIP。
- 表面共享一张图集，绘制时必须在已有变换（DPI 缩放 + 图集平移）上叠加，不能直接 SetTransform。
- 设备在最后一个窗口关闭时销毁，重新创建后控件需检测设备变化并重载资源。

## 示例

| 示例 | 内容 |
| --- | --- |
| [ButtonXmlExample](example/ButtonXmlExample) | 最小 XML 界面：主题切换、事件订阅、分栏、图片 |
| [GalleryExample](example/GalleryExample/Gallery.cpp) | 控件总览 |
| [HadalExample](example/HadalExample/README.md) | 深海观测台：声呐、曲线、虚拟列表、自绘图表 |
| [MusicPlayerExample](example/MusicPlayerExample/README.md) | 音乐播放器：WASAPI 回环采集、FFT、20 种 2D/3D 频谱、均衡器 |
| [MusicPlayerXamlExample](example/MusicPlayerXamlExample) | 同一界面的 XML 版本 |
| [D3DViewExample](example/D3DViewExample/README.md) | HLSL 实时编辑与预览 |

## 测试

~~~powershell
cmake --build out/build/x64-debug
ctest --test-dir out/build/x64-debug --output-on-failure
~~~

| 测试 | 覆盖 |
| --- | --- |
| RenderLayoutDirty | 布局脏标记与重绘范围 |
| KitGlass | 玻璃材质的颜色管线（像素回读校验） |
| Markup | 标记解析、资源查找、属性写入、错误定位 |
| Theme | 颜色解析、明暗覆盖、非法文件、热重载 |
| *ExampleSmoke | 各示例的界面加载与关键交互 |

另有 TestPerf（性能基准）、TestYoga / TestYogaPlayground（布局验证）、TestDependencyProperty（可独立编译的属性系统演示）。

## 目录结构

~~~
include/gui/        公开头文件（Controls / Core / Rendering / Animation / Markup / Theme / Util）
src/                实现，与 include 一一对应；Core/Reflection.cpp 是集中注册表
res/Theme/          Fluent.xml 主题与资源字典
example/            示例程序
test/               断言式测试与基准
docs/               Kit 玻璃材质、主题 XML 的设计说明
~~~

## 已知边界

- 仅 Windows（Composition + Direct2D + Direct3D11），仅 MSVC。
- 标记语言是运行时解析的 XAML 子集，没有 XAML 编译器与类型检查；写错属性名会在加载时报错（带行列号），不会在编译期报错。
- 明确不做 DataTemplate、通用绑定引擎与 VisualState：列表项在代码里构建并绑定，外观由控件默认样式加元素属性决定。
- SVG 走 Direct2D 的 SVG 文档，支持基本形状、路径、渐变；currentColor 着色、交互元素与动画不在支持范围内。
- ImageView 没有圆角自裁剪与九宫格拉伸，需要圆角时由父容器 CornerRadius + ClipToBounds 完成。
