# 在 DAW 中使用 Curve 的插件

Curve 的许多插件也提供 Audio Units 和 VST3 版本，可在 Logic Pro、Ableton Live 或 Cubase 等 DAW 中使用。它们是免费的，而且就是同样的插件：声音、控件和预设都相同。Curve 已经内置了这些插件，因此在 Curve 中使用它们并不需要安装这些版本，Curve 的菜单中也不会列出它们。

## 安装

需要 macOS 14.2 或更高版本，以及搭载 Apple 芯片或 Intel 处理器的 Mac。

1. 下载 [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg) 并打开。它会以两种格式安装全部插件。如果不想安装其中某些插件，请在点按“安装”之前，在列表中取消选择它们。
2. 打开你的 DAW；如果已经打开，请退出后重新打开。这些插件的名称都以 Curve 开头，制造商为 Curve FX。

Curve 的每个版本都有一个版本号相同的安装程序。要更新，请运行新的安装程序。

要移除它们，请退出你的 DAW，然后从 `/Library/Audio/Plug-Ins/Components` 和 `/Library/Audio/Plug-Ins/VST3` 中删除以 Curve 开头的插件。

## 包含哪些插件

- [音箱与箱体](amps-and-cabinets.md)：Guitar Amp、Bass Amp、IR Loader
- [Drive 与 Saturation](drive-and-saturation.md)：Drive、Saturation
- [EQ 与动态](eq-and-dynamics.md)：Graphic EQ、Exciter、Noise Gate、Compressor、De-Esser
- [Modulation 与滤波器](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Rotary、Envelope Filter
- [Delay 与 Reverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Granular、Reverb
- [调音与 Pitch](tuning-and-pitch.md)：Chords、Harmony Ideas、Pitch、Resonator
- [立体声 (Stereo)](stereo.md)：Widener
- [耳机 EQ 与校正](eq-and-autoeq.md)：Headphone Speaker Emulation
- [循环](loops.md)：Looper

## 在 DAW 中有哪些不同

- **窗口**始终显示所有控件。拖移右下角可放大或缩小窗口。窗口大小会随工程一起存储。
- **自动化**适用于旋钮和开关，但不适用于模型、电路、模式或风格的选择，也不适用于 Reverb 的类型。工程仍会存储这些设置。
- **MIDI Learn**、场景和脚踏开关是 Curve 自己的功能。在 DAW 中，请改用它的自动化和控制器分配。Looper 的按钮可以自动化，因此你可以将它们分配给脚踏控制器。
- **预设**：你为某个插件存储的预设由 Curve 和你的 DAW 共用。
- **Chords** 会像在 Curve 中一样将声音延后几秒，你的 DAW 会相应延迟其他轨道。录音或现场演奏时请将它关闭。
- **Harmony Ideas** 应放在播放循环的轨道上。要用 MIDI 键盘向它提供和弦，你的 DAW 必须能够将 MIDI 发送到音频效果器。
- **Looper** 不会将循环随工程一起存储。要保留循环，请点按 **Save as File...**。
