# 菜单栏面板

点按菜单栏中的 Curve 图标即可打开面板。你可以在这里切换预设、打开或关闭插件，以及设置 Curve 的输出，而无需打开编辑器。点按面板外的任意位置或按 Esc 键即可关闭面板。

![菜单栏面板，显示预设、母线预设、插件和输出](images/menu-bar-panel@2x.png)

如果你更喜欢早期版本的 Curve 从图标打开的简单菜单，请选择 Settings > Preferences...，再选择 Menu Bar 标签页，然后打开 Use legacy menu。

## 顶部

顶部显示输出接口及其采样率。将指针移到上面可查看缓冲区大小和插件延迟。如果 Curve 在没有播放任何内容时释放了接口，这里会显示 Released while idle。请参阅 [AirPods 和自动切换](audio-settings.md)。如果有什么让 Curve 听不到其输入或环回，例如 macOS 不允许它使用麦克风，顶部下方会显示一条警告，并附有一个按钮，用于打开解决问题的地方。

点按齿轮图标可打开 Settings 菜单：Audio Settings...、Plug-in Manager、Preferences...、Restore Window Layout、Lock Plug-in Windows for This Preset、Curve Help、Curve Forum、About Curve 和 Quit Curve。

## 预设 (Presets)

你的预设按字母顺序列出，每组[场景](presets.md)会一起放在一张卡片上，并在边缘用其颜色标出。当前预设带有勾号。点按某个预设即可切换到它。

面板打开时，每个预设旁边的按键可以选择该预设。右键点按某个预设并选择 Key，可以为它指定专属按键。请参阅[用键盘切换预设](keyboard-shortcuts.md)。

当前预设有未存储的更改时，标题会显示 Presets • modified。点按 Save... 即可存储。请参阅[预设](presets.md)。

## 母线 (Master)

当前预设包含 Master 节点时，预设旁边的 Master 列会列出你的母线预设。当前的那个带有勾号。点按一个即可将母线切换到它。标题旁的橙色圆点表示母线预设有未存储的更改。请参阅[母线 (Master)](master.md)。

## 工具 (Tools)

默认关闭。在 Preferences 的 Menu Bar 标签页中打开。如果预设包含工具（例如 Transport 或 Score Viewer），每个工具都会有一个按钮。工具窗口打开时，按钮会亮起。点按按钮可打开或关闭窗口。要隐藏某个工具，请在编辑器中右键点按它的标签，然后关闭 Show in Menu Bar Panel。请参阅 [Curve Plug-ins](curve-plugins.md)。

## 插件 (Plug-ins)

当前预设的插件会列在这里，每个插件都有一个用于打开或关闭它的开关，以及一个用于打开或关闭其窗口的按钮。被旁通和被静音的插件显示为暗色，被静音的插件还会注明。Meter 插件会显示其电平。点按旁边的箭头可显示其读数，与其窗口中显示的一致。Tuner 会显示听到的音名和一个表示偏差的圆点。点按旁边的箭头可显示指针和各弦，用它的开关可在调音时将输出静音。

当预设有 Master 节点时，也可以列出[母线](master.md)中的插件，它们位于预设的插件之后的 Master 标题下。除非你要求，否则它们不会列出：在母线的编辑器中右键点按插件的节点，然后选择 Show in Menu Bar Panel。Bypass Effects 不会旁通它们。

右键点按插件可查看更多选项：打开或关闭其窗口、Keep Window on Top（请参阅[插件窗口](editor.md)）、Bypass、Mute 或 Hide from Menu Bar Panel。要再次显示隐藏的插件，请在编辑器中右键点按其节点，然后选择 Show in Menu Bar Panel。

点按 Bypass Effects 可一次旁通预设中的所有效果，以便比较有无效果时的声音。音频源（例如乐器、Player 和 Looper）以及 Meter、Tuner 和 Chords 会继续运行。点按 Turn Effects On 可重新打开效果。这不会更改预设。

## 速度 (Tempo)

默认关闭。在 Preferences 的 Menu Bar 标签页中打开。它显示预设的速度（可点按后输入）、拍号、Tap，以及用于走带的 Play/Stop。请参阅[速度和走带](editor.md)。

## 输出 (Output)

这些设置作用于 Curve 在所有预设中播放的所有内容：

- **Mono：** 将每对输出混合为单声道。
- **Dim：** 将 Curve 的输出降低 20 dB。
- **Mute：** 将 Curve 的输出静音。

它们会一直保持打开，直到你将其关闭，并且任一项打开时，编辑器的状态栏都会提示。你也可以将它们映射到 MIDI 控制器。请参阅[MIDI 控制](midi-control.md)。

滑块用于设置输出接口自身的音量，就像 macOS 的音量菜单一样。如果接口没有 macOS 可以设置的音量，滑块会改为设置 Curve 自身的音量。要让键盘的音量键也设置 Curve 的音量，请在 Settings > Preferences... 的 Keyboard 标签页中，在 Volume Keys 下打开它们。请参阅[用音量键设置 Curve 的音量](keyboard-shortcuts.md)。如果没有可以设置的音量，滑块不会显示。右侧的电平表显示 Curve 的输出电平。

## 底部

- **Show Editor：** 打开编辑器。编辑器打开时，此按钮会隐藏它；如果编辑器位于其他窗口后面或在另一个空间中，则会将它移到最前面。
- **Hide Plug-in Windows：** 同时隐藏预设中已打开的插件窗口，Show Plug-in Windows 则可将它们重新显示。请参阅[插件窗口](editor.md)。

当 Curve 位于程序坞中时，你也可以右键点按其图标，使用同样的两个命令。

## 自定面板

选择 Settings > Preferences...，然后选择 Menu Bar 标签页：

| 项目 | 作用 | 默认值 |
|---|---|---|
| Use legacy menu | 点按菜单栏图标时打开 Curve 的菜单，而不是面板。 | 关 |
| Menu Bar Panel Shows | 选择要显示的部分：Tools、Plug-ins、Output controls、Output volume、Output level meter，以及 Tempo and transport。 | 除 Tools 以及 Tempo and transport 外全部显示 |
| Panel Background | Frosted (same as macOS menus)、Liquid Glass（跟随“系统设置”>“外观”中的 Liquid Glass 设置）或 Solid。 | Frosted |
| Panel Appearance | Follow System、Light 或 Dark。 | Follow System |
