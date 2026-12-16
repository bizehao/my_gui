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

音频由 WinRT `AudioGraph` 解码和播放。文件输入节点同时连接设备输出和音频帧输出，调音量不影响频谱。界面用最近 4096 个采样做 FFT，将 64 个频段交给 Direct2D 绘制。未播放时展示静态样式预览，暂停时保留当前帧。

```powershell
ctest --test-dir out/build/x64-release -R MusicPlayerExampleSmoke --output-on-failure
```

此测试无需音频设备，覆盖文件类型筛选、1 kHz 信号的频谱峰值、三种样式、窗口缩放、虚拟列表滚动和空列表。
