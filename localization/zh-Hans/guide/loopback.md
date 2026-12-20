# 环回和系统音频

环回可以让 macOS 的音频先经过 Curve，再到达你的耳机或扬声器。这样你就能为 Mac 播放的所有声音应用 EQ。

## 使用 Curve 的 Interface Loopback 节点

无需额外的软件或驱动程序。

1. 在 [Audio Settings](audio-settings.md) 中，选择你想用来收听音频的输出接口。
2. 在你的预设中，使用 Interface Loopback (In) 节点而不是 Audio Input 作为输入。
3. 将它经过你的插件连接到 Audio Output 节点。

该节点接收的是原本会直接送往输出接口的逐位精确 (bit-perfect) 音频。如果它不在图中，可以从编辑器右键菜单的 Audio I/O 中添加。

节点连接期间，macOS 和其他 App 播放的声音不再直接送往输出接口，而是通过 Curve 听到，因此请将节点一直连接到 Audio Output。如果 macOS 不允许 Curve 录制系统音频或使用麦克风，或者环回无法启动，节点会带有橙色边框，编辑器的状态栏和菜单栏面板也会提示，并附有一个按钮，用于打开“系统设置”中的相应页面。

## 将所有系统音频发送到 Curve

[Audio Settings](audio-settings.md) 中的 **Force macOS system output to this interface** 默认打开。它让 macOS 的系统输出始终设为 Curve 中选择的接口。如果你想自己选择系统输出，请将其关闭。如果你希望 Curve 跟随你在 macOS 中选择的输出，请改为打开 Use output interface selected in macOS。

## 使用音频接口自带的环回

另外，如果你的接口具有硬件环回功能，这也是一个不错的选择，因为它可以将延迟降到最低。以 RME TotalMix 为例：

1. 使用 TotalMix 的 Loopback 功能，将一对输出通道发送到一对空闲的输入通道。
2. 在 Curve 中选择这些输入通道，并使用 Audio Input 节点。
3. 选择一些软件回放通道作为 Curve 的输出。
4. 在 TotalMix 中，将这些回放通道分配到你的硬件输出。

使用这种设置时，不要使用 Interface Loopback (In) 节点。

## 重要：未使用的环回引脚

如果连接了 Interface Loopback (In) 节点，这些通道的直接音频将不再到达输出设备。如果某个预设中有该节点但你并未使用它，请将其移除或不要连接其引脚，否则可能会出现意外的静音。

## 重定向的工作原理

当该节点的引脚被连接时，所选输出接口的主流 Stream 0 的通道会被重定向到该节点。接口驱动程序分配给其他流的通道不受影响。
