# D3DView · HLSL 实时预览

在 Visual Studio 开发者终端里，从仓库根目录运行以下命令。

```powershell
cmake --build out/build/x64-release --target D3DViewExample
.\out\build\x64-release\bin\D3DViewExample.exe
```

左侧显示 D3D11 画面，右侧编辑 HLSL。拖动分隔线调整预览大小。移动鼠标可以改变图案。三个示例分别保留本次运行中编辑的草稿，「恢复示例」会覆盖当前草稿。

| 操作 | 效果 |
| --- | --- |
| 停止输入 450 毫秒 | 自动编译当前像素着色器，可在工具栏关闭 |
| F5 | 立即编译。出错时继续运行上次成功的着色器，悬停底部诊断可查看完整信息 |
| F6 | 暂停或继续时间推进，鼠标和参数变化仍可重绘 |

## 在项目中使用

在调用 `gui::App::Init()` 后创建控件。下面的片段假定已创建 `gui::Window window`。

```cpp
#include <gui/Controls/D3DView.h>

auto view = std::make_shared<gui::D3DView>();
view->FlexGrow(1);
window.RootPanel()->AddChild(view);

if (!view->Compile(R"(
    float4 main(float2 uv : TEXCOORD0) : SV_Target
    {
        float blue = .5 + .5 * sin(time + parameters.x);
        return float4(uv, blue, 1);
    }
)"))
{
    ::OutputDebugStringA(view->Diagnostics().c_str());
}
view->Parameters({ 0.7f, 0, 0, 0 });
view->Time(1.0f);
```

控件采用按需绘制。动画由宿主定时更新 `Time(seconds)`。时间、参数、鼠标位置和内容尺寸改变只请求重绘。DSL 入口为 `gui::ui::D3DView_().Shader(source).Time(seconds)`。

## 着色器约定

`Compile` 在 UI 线程上调用 Windows SDK 的 `D3DCompile`，入口为 `main`，输入为 UTF-8 的 HLSL 源码。D3D 特性级别 11 使用 `ps_5_0`，10 使用 `ps_4_0`。使用内置全屏三角形顶点着色器，当前开放像素着色器编辑。没有外部文件包含、纹理绑定或自定义网格接口。只加载可信源码，复杂着色器可能增加编译时间和每帧 GPU 开销。

`uv` 的左上角为 (0, 0)，右下角为 (1, 1)。以下变量由控件注入到 `b0`，无需重复声明。

| 变量 | 类型 | 含义 |
| --- | --- | --- |
| resolution | float2 | 扣除边框和内边距后的物理像素尺寸 |
| time | float | 由调用方设置的秒数 |
| dpiScale | float | 当前窗口的 DPI 缩放比例 |
| mouse | float2 | 内容区内归一化鼠标位置，初值为 (0.5, 0.5) |
| surfaceOffset | float2 | 本帧绘制矩形在合成图集中的像素偏移，使用 SV_Position 时需减去它 |
| parameters | float4 | 应用通过 Parameters 设置的四个值 |

需要传入更多数据时，可在 HLSL 中声明 `cbuffer Data : register(b1) { float4 levels[16]; };`，在 C++ 中调用 `view->PixelConstants(std::as_bytes(std::span(levels)))`，其中 `levels` 为 `std::array<float, 64>`。HLSL 常量缓冲区的数组元素按 16 字节对齐，使用 `float4` 打包后可用 `levels[i / 4][i % 4]` 读取第 i 个值。该接口复制输入数据，长度须为 16 字节的整数倍，最大 64 KiB。`view->PixelConstants({})` 解除绑定。可参考 [音乐播放器的 3D 频谱](../MusicPlayerExample/Spectrum3D.h)。

输出为预乘 alpha，半透明颜色请返回 `float4(rgb * alpha, alpha)`。每次绘制都应写满内容区。需要透明像素时返回零，避免使用 `discard` 保留不确定的纹理内容。

## 合成与测试

D3DView 复用库的 D3D11 设备，通过 `ICompositorInterop::CreateGraphicsDevice` 为每个 Compositor 缓存 D3D11 合成设备。控件用 `CompositionSurfaceBrush` 显示 `CompositionDrawingSurface`。每帧在 `BeginDraw` 与 `EndDraw` 之间获取 DXGI 表面并按返回的偏移设置视口。独立的 deferred context 录制命令，提交后恢复共享 immediate context 的状态。生产渲染路径无需 CPU 回读，也不创建子窗口或交换链。

```powershell
ctest --test-dir out/build/x64-release -R D3DViewExampleSmoke --output-on-failure
```

测试通过 `ICompositionDrawingSurfaceInterop2::CopySurface` 回读实际合成表面，验证颜色、UV、参数、b1 常量更新与解绑、鼠标、缩放、重新挂载、状态恢复、编译失败后保留旧程序和三份示例源码。需要支持 D3D11 和 Windows Composition 的桌面环境。
