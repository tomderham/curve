# 故障排除

## 没有声音，或某些通道被静音

- 如果编辑器底部的状态栏显示橙色消息，请点按它。它会打开解决问题的地方，例如“系统设置”中允许 Curve 使用麦克风或录制系统音频的页面。菜单栏面板也会在其顶部下方显示同样的警告。
- 检查节点是否一直连接到 Audio Output。
- 如果预设中有 Interface Loopback (In) 节点但你并未使用它，请将其移除或不要连接其引脚。请参阅[环回](loopback.md)。
- 如果你拔下了所选的接口，Curve 会保持静音，直到接口重新连接，而不会改用其他输出。要使用其他接口，请在 Audio Settings 中选择它。
- 如果使用高负载预设时声音停止，请等待几秒钟：当 macOS 不再向 Curve 请求音频时，Curve 会重新启动接口，并在状态栏中提示。如果再次发生，请旁路一些插件，或在 Audio Settings 中选择更大的缓冲区。
- 检查是否有节点被旁通或静音，以及是否在 [Audio Settings](audio-settings.md) 中启用了正确的通道。

## Curve Help 显示内容不可用

只有当 Curve 位于“应用程序”文件夹中时，Curve Help 才能打开。请将它移到那里，然后再试一次。

## 打开 Curve 后找不到它

Curve 运行在菜单栏中，通常不会打开任何窗口。点按它的菜单栏图标，然后点按面板底部的 Show Editor。默认情况下，只有在编辑器或插件窗口打开时，Curve 才会出现在程序坞中。要让它一直留在程序坞中，请选择 Settings > Preferences...，然后将 Show Dock Icon 设为 Always。

## 点按 Curve 的菜单栏图标会跳到另一个空间

当 Show Dock Icon 设为 Never 时，Curve 没有自己的菜单栏，因此即使它是当前活跃的 App，菜单栏仍属于你之前使用的 App。点按菜单栏会让那个 App 重新变为活跃状态；如果在“系统设置”>“桌面与程序坞”中打开了“切换到某个应用程序时，会切换到包含该应用程序已打开窗口的空间”，macOS 就会跳到那个 App 所在的空间。请在 Settings > Preferences... 中将 Show Dock Icon 设为 While a Window Is Open 或 Always。

## 我对预设的更改不见了

Curve 不会自动将更改存储到预设中。请使用 Save As Preset... 并替换现有预设。Curve 退出时会保留未存储的更改，但载入其他预设会将其丢弃。请参阅[预设](presets.md)。

## 菜单中缺少某个插件

选择 Settings > Plug-in Manager，然后点按 Scan for New Plug-ins。请参阅[入门指南](getting-started.md)。

如果它以红色显示在 Plug-in Manager 列表底部，类别为 Scan failed，说明该插件崩溃了或载入时间超过 30 秒，之后的扫描会跳过它。右键点按它并选择 Retry Scan，或选择 Remove from List 将其清除。要重试所有失败的插件，请点按 More... 并选择 Retry Failed Plug-ins。

## 插件的引脚数量不对

右键点按其节点并选择 Configure Audio I/O。

## 采样率不断变化

可能有其他 App 正在更改硬件的采样率。要让 Curve 强制将其改回，请在 [Audio Settings](audio-settings.md) 中打开 Always enforce sample rate。

## 状态栏显示 Released while idle

Release audio interface when idle 已打开，并且由于没有播放任何内容，Curve 已释放了接口。声音开始时，它会重新占用接口。请参阅[音频设置和设备](audio-settings.md)。

## 插件被旁通后仍在工作

有些插件有自己的旁通功能（其节点上的旁通按钮会使用它），但并不响应。这时按钮会显示插件已被旁通，而插件仍在继续处理。右键点按节点并选择 Use Curve's Bypass：Curve 就会自行旁通该插件。请参阅[节点菜单](editor.md)。

## 重型预设导致音频出现爆音

右键点按编辑器背景并选择 Show Processing Load，查看哪些插件占用最多。确认 Preferences 中的 Multi-Core Processing 设为 Automatic。它会将位于不同分支上的插件分散到多个核心，但链中前后相接的插件仍在一个核心上轮流处理，因此由重型插件组成的长链仍可能负载过高。在 [Audio Settings](audio-settings.md) 中增大缓冲区大小可以给每个插件更多时间，但会增加延迟。请参阅[查看每个节点占用多少处理能力](editor.md)。

## 插件只在 Multi-Core Processing 下出现爆音或崩溃

少数较旧的插件在其两个副本同时运行时无法正常工作。右键点按该插件的节点并选择 Exclude from Multi-Core Processing，这会让它的所有副本都在一个核心上处理。如果仍无帮助，请在 Preferences 中将 Multi-Core Processing 设为 Off。

## 不知道爆音、断音或延迟的原因

在 Preferences 中打开 Record audio diagnostics for 24 hours，然后继续使用 Curve，直到问题出现，并记下时间。点按 Show Log in Finder 查看日志。日志会列出 Curve 未能按时完成的每个音频块及耗时最长的插件、macOS 每次延迟调用 Curve 的情况、[环回](loopback.md)每次数据不足的情况、音频接口和每个插件的延迟，以及处理工作在各核心间的分配方式。如果该时间没有任何记录，说明 Curve 处理及时，请检查插件本身、音频接口及其线缆，以及其他 App。

除非你将日志发送给他人，否则它只保留在你的 Mac 上。日志包含音频设备、预设和插件的名称，但不包含任何音频。报告问题时，请附上日志并说明问题发生的时间。

## 插件不会随 Bypass Effects 关闭

Bypass Effects 只旁通效果。音频源（例如乐器、Player 和 Looper）以及 Meter 会继续运行，因为旁通它们只会让它们变得无声。要关闭其中某个，请使用它自己的开关。

## AirPods 无法自动切换

检查预设中是否有内容连接到 Audio Input 节点。当 Curve 打开了音频输入时，macOS 不会切换 AirPods，因此如果不需要，请断开连接。要听到 Mac 播放的声音，请改用 Interface Loopback (In) 节点。如果你需要将 Audio Input 与 BlackHole 等虚拟设备配合使用，请选择 Settings > Preferences...，然后打开 Release audio interface when idle。请参阅[音频设置和设备](audio-settings.md)。

## 音量键无法更改 Curve 的音量

- 检查 Settings > Preferences... 的 Keyboard 标签页中的 Volume Keys 是否没有设为 Off。
- 如果 Keyboard 标签页显示 Allow Accessibility Access...，请点按它，然后在“辅助功能”中打开 Curve。如果 Curve 已经打开，请将其关闭再重新打开。
- 选择 When macOS Can't Control the Interface's Volume 时，如果 macOS 可以设置 Curve 所用通道的音量，或者 macOS 的输出不是 Curve 的输出接口，macOS 会保留这些按键。请在 Audio Settings 中打开 Force macOS system output to this interface，或选择 Always。请参阅[键盘快捷键](keyboard-shortcuts.md)。
- 选择 Control Interface Loopback Volume 时，只有当预设中有已连接的 Interface Loopback (In) 节点时，Curve 才会接管这些按键。请参阅[环回](loopback.md)。

## Curve 对我的 MIDI 控制器没有反应

检查是否已在 Audio Settings 的 MIDI 输入中启用该控制器，以及映射是否已随预设一起存储。请参阅[MIDI 控制](midi-control.md)。

## 以上方法都没有用

请在 [Curve Forum](https://tomderham.github.io/curve/forum/) 上提问。也可以从 Settings 菜单中的 Curve Forum 打开。请说明发生了什么、Curve 和 macOS 的版本，以及使用的音频接口和插件。任何人都可以阅读论坛。发帖需要一个免费账户。
