# MIDI 控制

MIDI 控制器或键盘可以演奏乐器插件、更改插件参数、旁通或静音节点以及切换预设。请在 [Audio Settings](audio-settings.md) 的 MIDI 输入中启用它。

## 选择控制插件的方式

用控制器控制插件有两种方式：

- **将 MIDI 连接到插件。** MIDI Input 节点将 MIDI 直接发送到插件的琥珀色输入引脚，由插件决定如何处理。用这种方式演奏乐器，或使用插件内置的 MIDI 映射。
- **使用 Curve 的 MIDI Learn。** Curve 自己读取控制器，然后替你更改插件的参数、旁通或静音。这不需要 MIDI Input 节点或任何连接。对于没有琥珀色输入引脚的插件，以及旁通和静音，请使用这种方式。

MIDI Learn 只能控制插件向宿主开放的参数。有些插件（尤其是大型乐器）只开放部分控件。如果在 MIDI Learn 期间移动插件窗口中的某个控件没有反应，说明 Curve 无法映射该控件。

如果插件有琥珀色输入引脚，并且有自己的 MIDI 学习功能，那通常是更简单的选择，因为它一般能控制所有控件。将 MIDI Input 节点连接到该插件，然后在插件窗口中设置映射。具体方法请参阅插件的手册。

每个旋钮或按钮只使用一种方式。用 Curve 的 MIDI Learn 映射的控件不会通过 MIDI Input 节点传给插件，因此插件不会对它作出响应。

## 演奏乐器插件

1. 右键点按编辑器背景，添加你的乐器插件。
2. 右键点按编辑器背景，然后选择 MIDI I/O > MIDI Input。
3. 从 MIDI Input 节点上的琥珀色引脚拖到乐器顶部的琥珀色引脚。MIDI 引脚和连接为琥珀色，音频引脚和连接为灰色。
4. 从乐器的灰色输出引脚拖到 Audio Output 节点。
5. 选择 Save As Preset... 以保留这一设置。

响应 MIDI 的效果插件也以同样方式连接。要将 MIDI 从插件发送到外部设备，请在 Audio Settings 中将该设备启用为 MIDI 输出，然后将插件的琥珀色输出引脚连接到 MIDI Output 节点。

## 用 MIDI Learn 映射控件

1. 点按编辑器左上角的菜单图标并选择 MIDI Learn。编辑器会显示高亮边框，状态栏会引导你操作。
2. 选择要控制的对象：
   - 对于插件参数，请打开插件窗口并移动该控件。对于 Curve 自己的插件（例如 Looper），请点按相应按钮。
   - 对于节点的旁通，请点按它的电源按钮。
   - 要将节点静音，请右键点按它并选择 Mute。
   - 对于速度、Tap 或 Start/Stop，请在编辑器顶栏或 Transport 工具的窗口中点按它。
3. 移动控制器上的旋钮、推子或按钮。映射会立即建立，你可以继续映射其他控件。
4. 按 Esc 键或再次选择 MIDI Learn 即可结束。

映射会随预设一起存储，因此请使用 Save As Preset... 来保留它们。

母线的节点也可以用同样的方法映射，这些映射随母线预设一起存储。请参阅[母线](master.md)。

## 移除映射

- 要移除所选参数、旁通或静音的映射，请在 MIDI Learn 期间按 Delete 键。
- 要移除节点的所有映射，请右键点按它并选择 Clear MIDI Mappings。
- 要将某个控件改为控制另一个目标，请先移除它原来的映射，因为再次映射会添加一个目标。

## 已映射控件的行为

- 旋钮和推子 (CC) 覆盖参数的完整范围。你可以在下文介绍的 MIDI Mappings... 中缩小范围。
- 音符和程序变更会切换目标的状态。
- 对于旁通和静音，以及 Record 等开/关参数，Curve 会判断 CC 按钮是瞬时式（每按一次切换一次）还是锁定式（跟随按钮的状态）。
- 一个控件可以控制多个目标：用 MIDI Learn 再次映射即可添加目标。有多个目标的控件不会改动被静音节点的参数，因此在[场景](presets.md)中，一个旋钮可以控制当前场景使用的任何乐器。
- 速度上的旋钮或推子在 40 到 240 BPM 之间调节，你可以在 MIDI Mappings... 中缩小范围。Tap 上的按钮用于敲击速度，Start/Stop 上的按钮用于启动和停止走带。

有映射的节点会显示一个小的 MIDI 插口图标。将指针悬停在节点上，可在状态栏中查看它的映射。

已映射的 MIDI 消息不会通过 MIDI Input 节点传给插件。其他所有 MIDI 都会传递。

## 调整映射

点按编辑器窗口左上角的菜单图标，然后选择 MIDI Mappings...，即可查看已载入预设和母线的映射。在你使用 MIDI Learn 或切换预设时，该窗口可以保持打开。对于每个映射，你可以设置：

- **Mode：** Range，旋钮或推子设置数值；Toggle，每按一次在两个值之间切换；或 Follow，目标跟随按钮，按住或锁定时为开。
- **Input:** 旋钮、推子或踏板从行程一端到另一端发送的值，不更改则为 0–127。如果表情踏板到不了 0 或 127，使参数始终达不到 From 或 To，请点按 Learn，把踏板从一端完全移到另一端，然后点按 Done。也可以输入这两个值，例如 5–120。Input 仅用于 Range 模式。
- **From 和 To：** 旋钮或推子移动的数值范围。范围越窄，步进越精细，例如 Gain 节点上的 -20 dB 到 +6 dB。对于 Toggle 和 Follow，它们分别是关和开的值。可以按参数的单位输入数值，或输入百分比，例如 25%。
- **Invert：** 反转控件方向。

旁通和静音映射没有 From 和 To。点按 × 可移除映射。映射会随预设一起存储，因此请使用 Save As Preset... 来保留你的更改。

## 用控制器切换预设

选择 Settings > Preferences...，然后选择 MIDI 标签页。这些设置适用于所有预设：

- **Program Change Selects Preset：** 默认关闭。程序变更按字母顺序选择预设：程序 1 载入第一个预设，2 载入第二个，依此类推。编号与大多数控制器显示的一致，从 1 开始。MIDI 本身发送的值要小 1，因此显示 0 到 127 的控制器用 0 选择第一个预设。
- **Program Numbers...：** 为预设指定专属编号，这样添加或重命名预设时编号不会改变。其他预设会使用剩下的编号。
- **Next Preset Control** 和 **Previous Preset Control：** 点按其中一项旁边的 MIDI Learn...，然后按下控制器上你想使用的按钮。它们按[菜单栏面板](menu-bar-panel.md)列出的顺序切换预设，每组场景放在一起。
- **Clear Preset Controls：** 移除这两个按钮分配。

如果已载入的预设或母线本身映射了同一个控件，则使用该映射。当 Save As Preset... 或 Audio Settings 等窗口打开时，预设不会因 MIDI 而切换。

## 全局控制

在同一标签页的 Plug-in Windows、Output 和 Master 下，你可以映射在所有预设中都有效的按钮：

- **Show/Hide Windows：** 同时显示或隐藏预设的插件窗口。请参阅[插件窗口](editor.md)。
- **Restore Layout：** 让预设的插件窗口恢复到窗口布局中的样子。
- **Mono**、**Dim** 和 **Mute Output：** [菜单栏面板](menu-bar-panel.md)中的输出开关。
- **Next Master** 和 **Previous Master：** 切换到下一个或上一个[母线预设](master.md)。

点按其中一项旁边的 MIDI Learn...，然后按下控制器上的按钮。每按一次就会打开或关闭；对于 Next Master 和 Previous Master，则会切换母线预设。点按 Clear 可将其移除。

## Curve 自己的插件上的控件

| 插件 | 控件 |
|---|---|
| Gain | 增益和静音 |
| Volume | Mode、Curve、Restart、Position、Min Volume、Rise 和 Sensitivity |
| Pan | 声像 |
| Clipper | Ceiling |
| Tuner | Mute、Reference 和 Tone |
| Chords | Delay、Capo 和 Spelling |
| Harmony Ideas | Genre、Ideas、Section、Level、After My Loop、Mute Input、Chords、Bass 和 Drums |
| Stereo Utility | 模式和宽度 |
| Widener | Model、它的按钮和它的旋钮 |
| Headphone Crossfeed | Model、Amount 和 Angle |
| Headphone Speaker Emulation | Model、Finish、Monitors、Console、Hold Level 和它的旋钮 |
| A/B Switch | Select |
| Audio Recorder | 录音开始和停止，以及 Auto（有声音时开始） |
| Looper | Loop、Stop/Play、Undo/Redo、Clear、Play Once、Loop Volume、Older Layers、Reverse 和 Half Speed |
| Player | Play/Pause、Stop、Next Track、Previous 和 Level |
| Loop Player | Play/Pause、Stop/Play、Play Slot 1–8、Next Slot、Previous Slot、Launch、Pitch、Speed、Sync、Time 和 Level |
| Metronome | Volume、Accent 和 Clicks |
| Music Remote | Play/Pause、Next Track、Previous Track 和 Volume |
| Score Viewer | Next Page 和 Previous Page |
| IR Loader | Next IR 和 Previous IR，以及它的旋钮 |
| NAM Loader | Next Model 和 Previous Model、Output Mode，以及它的旋钮 |
| 其他效果器，例如 Compressor、Drive、Phaser 和 Reverb | Model（如有多种可选）、按钮和旋钮 |

Invert Phase 以及 Mid/Side Encoder 和 Decoder 没有设置，因此请改为映射它们的旁通。Sample Delay 无法映射。
