# 键盘快捷键

## 从任何位置打开菜单栏面板

全局快捷键可以打开[菜单栏面板](menu-bar-panel.md)（如果你使用旧版菜单，则打开 Curve 的菜单），即使其他 App 位于前台也可以。在你设置之前，它处于关闭状态。

1. 选择 Settings > Preferences...，然后选择 Keyboard 标签页，并点按 Global Menu Shortcut 旁边的 Change...。
2. 点按 Record Shortcut，然后按下包含 Command、Option 或 Control 的组合键。按 Esc 键可取消。
3. 点按 Save。

点按 Reset to Default 可使用 ⌥⇧C，点按 Disable 可关闭该快捷键。

## 从任何位置显示或隐藏插件窗口

Plug-in Windows Shortcut 可以同时显示或隐藏当前预设的所有插件窗口，即使其他 App 位于前台也可以。在你设置之前，它处于关闭状态：在 Keyboard 标签页中点按 Plug-in Windows Shortcut 旁边的 Change...，然后按上述方法录制快捷键。它没有默认值。请参阅[插件窗口](editor.md)。

## 从任何位置恢复窗口布局

Window Layout Shortcut 可以让当前预设的插件窗口恢复到窗口布局中的样子，即使其他 App 位于前台也可以。在你设置之前，它处于关闭状态：在 Keyboard 标签页中点按 Window Layout Shortcut 旁边的 Change...，然后按上述方法录制快捷键。它没有默认值。请参阅[插件窗口](editor.md)。

## 用音量键设置 Curve 的音量

有些音频接口没有 macOS 可以使用的音量控制，因此键盘的音量键不起作用。Curve 可以改用这些按键来设置它自己的输出音量。

1. 选择 Settings > Preferences...，然后选择 Keyboard 标签页。将 Volume Keys 设为 When macOS Can't Control the Interface's Volume。
2. 当 macOS 询问时，在“系统设置”>“隐私与安全性”>“辅助功能”中为 Curve 授予辅助功能访问权限。Curve 需要此权限才能捕获这些按键。

之后，Curve 会像 macOS 一样，在菜单栏的声音图标下方显示它自己的音量浮层。

- 与 macOS 中一样，音量键分 16 级调节。按住 Shift 和 Option 键再按音量键，可以进行更精细的调节。
- 静音键可以关闭和打开 Curve 的输出。

只有当 macOS 的输出是 Curve 的输出接口，并且 macOS 无法设置 Curve 所用通道的音量时，Curve 才会接管这些按键。这包括完全没有音量控制的接口，以及 macOS 的音量控制只覆盖部分通道、而不覆盖 Curve 所用通道的接口。否则，这些按键在 macOS 中照常工作。要让这些按键始终设置 Curve 的音量，请改为选择 Always。

默认情况下，Curve 的音量作用于 Curve 输出的所有内容，位于你的插件之后。如果只想设置来自 macOS 和其他 App 的音频的音量，请在 Volume Keys 下方的菜单中选择 Control Interface Loopback Volume。这时按键只会调低 [Interface Loopback (In)](loopback.md) 节点的音量，因此来自 Audio Input 和 Curve 中乐器插件的音频会保持原有电平。如果预设中没有已连接的 Interface Loopback (In) 节点，按键在 macOS 中照常工作。选择 Control Curve's Output Volume 可恢复原设置。

Curve 的音量在用按键设置它时生效；如果接口没有 macOS 可以设置的音量，它也会生效，因为此时[菜单栏面板](menu-bar-panel.md)中的滑块设置的就是它。除此之外，Curve 以满电平播放。退出时 Curve 会记住它。音量为最大时，音频不会受到任何改动。

要隐藏浮层，请在 Keyboard 标签页中关闭 Show Volume Overlay。

## 用键盘切换预设

当菜单栏面板或 Curve 的菜单打开时，按下某个按键即可选择预设。每个预设旁边都会显示对应的按键。

| 预设 | 按键 |
|---|---|
| 1 到 10 | 1 到 0 |
| 11 到 20 | Option 加 1 到 0 |
| 21 到 30 | Shift 加 1 到 0 |

例如，按下全局快捷键再按 2，即可在任何 App 中切换到你的第二个预设。

默认情况下，按键按面板显示预设的顺序依次分配，因此添加或重命名预设时，某个预设的按键会发生变化。要为某个预设指定专属按键，请在菜单栏面板或 Save Preset 窗口中右键点按它，选择 Key，然后选取一个按键。其他预设会使用剩下的按键。选择 Automatic, from Its Place in the List 可恢复原设置。要在一个列表中查看并设置所有预设的按键，请选择 Settings > Preferences...，然后选择 Keyboard 标签页，并点按 Preset Keys 旁边的 Keys...。

## 在编辑器中

| 按键 | 操作 |
|---|---|
| ⌘N | 新建预设；编辑母线时则新建母线预设 |
| ⌘S | 以预设或母线预设自己的名称存储 |
| ⇧⌘S | Save As Preset...，或 Save Master Preset As... |
| Esc | 从母线返回预设 |

## 在编辑器中进行 MIDI Learn 或裁剪时

| 按键 | 操作 |
|---|---|
| Esc | 结束 MIDI Learn，或结束裁剪插件窗口 |
| Delete | 在 MIDI Learn 期间，移除所选控件的映射 |

在插件窗口本身中按 Esc 或 Return 键也可以结束裁剪，除非插件占用了该按键。请参阅[插件窗口](editor.md)。
