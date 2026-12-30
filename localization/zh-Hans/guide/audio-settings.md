# 音频设置和设备

选择 Settings > Audio Settings... 来选择你的音频和 MIDI 设备。

## 选择接口和通道

选择一个输出接口；如果你的预设使用输入接口，也请选择一个输入接口。然后启用所需的通道。它们会以灰色引脚的形式出现在 Audio Input 和 Audio Output 节点上。

如果你使用 Curve 的 [Interface Loopback (In) 节点](loopback.md)，则不需要输入接口。

只有当预设中有内容连接到 Audio Input 节点时，Curve 才会打开输入接口。输入打开时，声音可能会短暂中断；断开连接几秒后输入关闭时，也可能再次中断。录音期间，输入不会打开或关闭。

Curve 会为每个输出接口记住采样率、缓冲区大小和已启用的输出通道，并在你切换回该接口时恢复它们。

如果预设连接到接口没有的通道或你已关闭的通道，这些连接会被保留，并在这些通道重新可用之前保持静音。例如，关闭所有输入会使 Audio Input 节点所馈送的内容静音，重新打开即可恢复。

## 跟随 macOS 的输出

打开 **Use output interface selected in macOS**，即可让 macOS 选择 Curve 的输出。当你在“系统设置”、“控制中心”或菜单栏中选择输出时，Curve 会在大约一秒内将处理转移到该输出。如果预设使用环回，在转移完成之前，其他 App 会被静音。如果该接口断开连接，Curve 会转到 macOS 接下来使用的输出。打开此选项时，Curve 的 Output 菜单会变灰。

预设中连接到新接口所没有的输出的连接会被保留，但在你切换回具有这些输出的接口之前保持静音。为某个接口所做的校正（例如针对特定耳机的 EQ）会应用到 macOS 切换到的任何接口上。

打开此选项时，选择 **Default Presets for each output interface...** 可为每个接口选择一个预设。当 macOS 切换到某个接口时，Curve 会载入它的默认预设。设为 None 的接口会保留当前载入的预设。打开 **Also load at launch**，Curve 启动时会载入 macOS 正在使用的接口的默认预设，而不是上次使用的预设。如果找不到默认预设，Curve 会保留当前预设，并在编辑器的状态栏中提示。

## 让 macOS 使用 Curve 的接口

**Force macOS system output to this interface** 默认打开。它让 macOS 的系统输出始终设为 Curve 的输出接口，这样 [Interface Loopback (In) 节点](loopback.md)就能接收所有系统音频。如果你想自己选择系统输出，请将其关闭。打开 Use output interface selected in macOS 时，此选项会变灰，因为此时 macOS 的输出始终就是 Curve 的输出。

选择 **Apps Excluded from Loopback...** 来选取直接在输出接口上播放、而不经过环回的应用。请参阅[环回和系统音频](loopback.md)。

## 采样率和缓冲区大小

在这里选择采样率和缓冲区大小。缓冲区越小，延迟越低，但会增加 Mac 的负荷，并可能导致音频中断。

**Always enforce sample rate** 默认关闭。关闭时，如果音频接口或其他 App 更改了硬件的采样率，Curve 会随之适应。打开时，Curve 会强制将采样率改回你选择的值。

## MIDI 设备

启用你要使用的 MIDI 输入和输出。使用 MIDI Input 或 MIDI Output 节点将它们连接到插件。用于 [MIDI 控制](midi-control.md)的控制器需要在这里启用。

## 设备变化时

Curve 会为你处理常见的设备变化：

- 除非打开了 Use output interface selected in macOS，否则它会一直使用你选择的接口。如果该接口断开连接，Curve 会保持静音，而不是退回到其他输出（例如 Mac 的扬声器）。
- 接口重新连接时，它会重新连接并恢复音频。
- Mac 从睡眠中唤醒后，它会重新启动音频。

## AirPods 和自动切换

只要预设中没有任何内容连接到 Audio Input 节点，AirPods 就可以在 Curve 播放时在 Mac 和你的其他设备之间自动切换。当一个 App 同时打开了音频输入和输出时，macOS 不会切换 AirPods。Interface Loopback (In) 节点不会妨碍切换。

如果预设将 Audio Input 与 BlackHole 等虚拟设备配合使用，则只有在 Curve 释放接口期间，AirPods 才能切换。要允许这样做，请选择 Settings > Preferences...，然后打开 Release audio interface when idle。

之后，Curve 会在静音 5 秒后释放接口，并在其他 App 开始使用它时重新打开。释放期间，菜单栏面板和编辑器的状态栏会显示 Released while idle。只有在 Curve 能够可靠地再次唤醒时才会这样做，因此在以下情况下不会释放接口：

- 预设中通过 Audio Input 节点连接了物理麦克风或线路输入。BlackHole 等虚拟设备没有问题。
- 其他 App 正在使用该设备。
- Curve 正忙，例如正在录音。
