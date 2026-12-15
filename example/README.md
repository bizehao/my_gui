# Hadal · 深海观测台

用 `my_gui` 搭建的原生 Windows 动态界面。声呐、回波与水听器曲线由 Direct2D 绘制，界面使用库里的 Yoga 布局、Composition 视觉和虚拟列表。界面数据来自本地模拟。

## 构建和运行

从仓库根目录使用已配置的 Release 构建目录。

```powershell
cmake --build out/build/x64-release --target HadalExample
.\out\build\x64-release\bin\HadalExample.exe
```

## 操作

| 操作 | 效果 |
| --- | --- |
| Space 或 Pause | 暂停或继续扫描、曲线和模拟时钟 |
| P 或 Send ping | 发送一次模拟声脉冲 |
| 1、2、4 或量程按钮 | 切换声呐量程 |
| 点击回波或右侧记录 | 查看方位、距离和强度 |
| 悬停水听器曲线 | 查看采样位置 |
| F2 或 Inset plot | 在图表外框尺寸保持不变时调整内容区内边距 |

## 回归验证

```powershell
ctest --test-dir out/build/x64-release -R 'HadalExampleSmoke|RenderLayoutDirty' --output-on-failure
```

`HadalExampleSmoke` 验证持续扫描只更新动态表面、暂停时停止绘制、内边距变化能重绘内容区，以及缩放窗口和滚动虚拟记录时的布局行为。
