# Echo · 本地音乐播放器

在 Visual Studio 开发者终端中，从仓库根目录使用已配置的 Release 构建目录。

```powershell
cmake --build out/build/x64-release --target MusicPlayerExample
.\out\build\x64-release\bin\MusicPlayerExample.exe
```

点击右侧「选择音乐文件夹」或按 O。播放器会扫描该目录及子目录，按路径自然排序，点击歌曲开始播放。列表按扩展名收录 MP3、FLAC、WAV、M4A、AAC 和 WMA，实际能否解码取决于系统。悬停歌曲可查看完整路径。

| 操作 | 效果 |
| --- | --- |
| 空格 | 开始播放、暂停或继续 |
| ← / → | 上一首 / 下一首 |
| 1 / 2 / 3 或顶部按钮 | 切换流光、音柱、星环 |
| 点击或拖动进度条 | 松开后跳到指定位置 |
| 点击扬声器或拖动音量条 | 静音、恢复或调节音量 |
| 点击「列表循环」 | 切换列表循环与单曲循环 |
| 拖动频谱与音乐库之间的分隔线 | 调整两栏宽度 |
| Ctrl+F | 搜索文件名或目录名，支持中文和大小写混合输入 |
| 在搜索框中按 Enter / Esc | 播放第一条结果 / 退出输入 |
| L 或爱心 | 收藏或取消收藏当前歌曲 |
| E 或「均衡器」 | 展开或收起四段调音面板 |

音乐库可以在全部、收藏、最近之间切换，右侧两个图标分别用于定位当前歌曲和反转列表顺序。点击歌曲时，播放器将当前结果按显示顺序作为播放队列。之后搜索或更换筛选条件不会打断播放，点击另一首歌可换用新的队列。收藏保留到程序退出，最近播放保留当前音乐库最近的 100 首。

均衡器使用 WinRT 的 `EqualizerEffectDefinition`，可分别调节 100、500、2000、8000 Hz 四个频段（±8 dB）。低音、人声和明亮预设会同步更新滑块，重置将四段恢复至 0 dB。收起面板仍会保留音效。

音频由 WinRT `AudioGraph` 解码和播放。文件输入节点同时连接设备输出和音频帧输出，调音量不影响频谱。界面用最近 4096 个采样做 FFT，将 64 个频段交给 Direct2D 绘制。未播放时展示静态样式预览，暂停时保留当前帧。

```powershell
cmake --build out/build/x64-release --target MusicPlayerExample TestDirty
ctest --test-dir out/build/x64-release -R 'MusicPlayerExampleSmoke|RenderLayoutDirty' --output-on-failure
```

播放器测试无需音频设备，覆盖 1 kHz 信号的频谱峰值、三种样式、拖动分栏、最小窗口、均衡器、收藏和搜索，以及 2000 条记录的虚拟列表滚动与重复筛选。控件测试覆盖禁用和重新启用、拖动中失去鼠标捕获、文本变更通知及点击输入框外部后的焦点转移。
