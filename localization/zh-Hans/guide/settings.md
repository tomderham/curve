# 设置参考

Settings 菜单是[菜单栏面板](menu-bar-panel.md)右上角的齿轮，也是编辑器左上角 Curve 菜单中的 Settings 子菜单。

| 项目 | 作用 |
|---|---|
| Audio Settings... | 选择音频和 MIDI 设备。请参阅[音频设置和设备](audio-settings.md)。 |
| Plug-in Manager | 扫描和管理插件。请参阅[入门指南](getting-started.md)。 |
| Preferences... | 打开 Preferences 窗口，见下文。 |
| Restore Window Layout | 位于面板的菜单中。让预设的插件窗口恢复到其布局中的样子。请参阅[窗口布局](editor.md)。 |
| Lock Plug-in Windows for This Preset | 位于面板的菜单中。将预设的插件窗口锁定在原位。请参阅[插件窗口](editor.md)。 |
| Curve Help | 打开本指南。 |
| Curve Forum | 在浏览器中打开 Curve Forum，可以寻求帮助、分享预设和提出想法。 |
| About Curve | 显示版本和许可证信息。 |
| Quit Curve | 退出 Curve 并停止其音频处理。 |

## 偏好设置 (Preferences)

Preferences 窗口有五个标签页。使用 Curve 时它可以保持打开。

### 通用 (General)

| 项目 | 作用 | 默认值 |
|---|---|---|
| Open at Login | 在你登录时启动 Curve。 | |
| Prevent macOS from automatically sleeping | 在 Curve 的音频运行时，阻止 Mac 因闲置而睡眠。 | 关 |
| Release audio interface when idle | 静音 5 秒后释放接口，这样即使预设使用虚拟音频输入，AirPods 也能自动切换。请参阅[音频设置](audio-settings.md)。 | 关 |
| Protect against sudden loud output | 音频中断后，立即将 Curve 的输出限制在与中断前相近的音量；如果声音仍然明显更大（例如啸叫），则短暂静音。它无法在瞬间拦住所有声音，因此请保持合理的音量，使用耳机时尤其如此。 | 开 |
| Show plug-in windows on all Spaces | 在每个空间中显示插件窗口，而不是只在窗口所在的空间中显示。 | 关 |
| Show Dock Icon | Never、While a Window Is Open 或 Always。While a Window Is Open 涵盖编辑器和插件窗口，包括已隐藏的窗口。有程序坞图标时，Curve 也会出现在 Command-Tab 切换器中，点按该图标会将它的插件窗口移到最前面（如果已隐藏则会显示），如果编辑器已打开，也会将编辑器移到最前面。如果没有打开任何窗口，则会打开编辑器。右键点按图标可使用菜单栏面板底部的编辑器和插件窗口按钮。 | While a Window Is Open |
| Multi-Core Processing | Automatic 或 Off。当预设负载较重时，Automatic 会在其他核心上同时处理位于不同分支上的插件，例如带有各自效果器的乐器。链中前后相接的插件仍在一个核心上轮流处理。Off 会在一个核心上处理所有内容。请参阅[查看每个节点占用多少处理能力](editor.md)。 | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name：每个锁定窗口的标题栏显示其名称，不显示按钮，窗口保持排列时的样子。Nothing：锁定的插件窗口只显示插件本身。请参阅[插件窗口](editor.md)。 | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | 在锁定的插件窗口后面覆盖桌面。 | 开 |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | 保留对已载入预设所做但尚未存储的更改（包括插件设置），并在下次打开 Curve 时恢复。除非你存储，否则预设文件不会更改；如果载入了其他预设，这些更改会被丢弃。如果 Curve 上次未正常关闭、被要求打开其他预设，或当前使用的接口有不同的默认预设，Curve 会在恢复前询问。 | 开 |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | 在 Curve 运行期间也会存储这些更改，以便在崩溃后恢复。少数插件在存储其设置时会短暂中断音频。 | 关 |
| Auto-Check for App Updates | 自动检查新版本。 | 开 |
| Check for Updates... | 立即检查新版本。 | |
| Record audio diagnostics for 24 hours | 记录音频的运行情况，帮助找出爆音、断音或延迟的原因。24 小时后自动关闭。Show Log in Finder 会显示该文件。请参阅[故障排除](troubleshooting.md)。 | 关 |

### 菜单栏 (Menu Bar)

| 项目 | 作用 | 默认值 |
|---|---|---|
| Use legacy menu | 点按菜单栏图标时打开 Curve 的菜单，而不是面板。 | 关 |
| Menu Bar Panel Shows | 面板显示的部分：Tools、Plug-ins、Output controls、Output volume、Output level meter，以及 Tempo and transport。 | 除 Tools 以及 Tempo and transport 外全部显示 |
| Panel Background | Frosted (same as macOS menus)、Liquid Glass（跟随“系统设置”>“外观”中的 Liquid Glass 设置）或 Solid。 | Frosted |
| Panel Appearance | Follow System、Light 或 Dark。 | Follow System |

请参阅[菜单栏面板](menu-bar-panel.md)。

### 文件 (Files)

| 项目 | 作用 | 默认值 |
|---|---|---|
| Recordings | Audio Recorder 存储录音的位置，也是 Looper 首先建议存储循环的位置。 | 桌面 |
| Scores | Score Viewer 打开乐谱时首先查找的位置。 | 文稿 |
| Backing Tracks | Player 添加音轨时首先查找的位置。 | 音乐 |
| Impulse Responses | IR Loader 打开 IR 时首先查找的位置，也是尚未打开 IR 时它依次切换的 IR 所在的位置。 | 文稿 |
| NAM Models | NAM Loader 打开模型时首先查找的位置，也是尚未打开模型时它依次切换的模型所在的位置。 | 文稿 |

点按 Choose... 来选取文件夹。如果所选文件夹已不存在，Curve 会使用默认位置。请参阅 [Curve Plug-ins](curve-plugins.md)。

### 键盘 (Keyboard)

| 项目 | 作用 | 默认值 |
|---|---|---|
| Volume Keys | 对于本身没有音量控制的接口，让键盘的音量键设置 Curve 的输出音量，或只设置 Interface Loopback (In) 的音量。请参阅[键盘快捷键](keyboard-shortcuts.md)。 | 关 |
| Show Volume Overlay | 音量键更改 Curve 的音量时，在菜单栏的声音图标下方显示音量。 | 开 |
| Global Menu Shortcut | 设置一个可以从任何位置打开菜单栏面板的组合键。请参阅[键盘快捷键](keyboard-shortcuts.md)。 | 关 |
| Plug-in Windows Shortcut | 设置一个可以从任何位置显示或隐藏预设插件窗口的组合键。 | 关 |
| Window Layout Shortcut | 设置一个可以从任何位置让预设插件窗口恢复到窗口布局中样子的组合键。 | 关 |
| Preset Keys | 点按 Keys... 可查看在面板或 Curve 菜单打开时选择各个预设的按键，并为预设指定自己的按键。请参阅[键盘快捷键](keyboard-shortcuts.md)。 | 自动 |

### MIDI

| 项目 | 作用 | 默认值 |
|---|---|---|
| Program Change Selects Preset | 来自控制器的程序变更会载入预设。请参阅 [MIDI 控制](midi-control.md)。 | 关 |
| Program Numbers... | 为预设指定专属的程序编号。 | 自动 |
| Next Preset Control, Previous Preset Control | 控制器上用于逐个切换预设的按钮。 | |
| Clear Preset Controls | 移除这两个按钮分配。 | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | 控制器上用于显示或隐藏插件窗口、让它们恢复到窗口布局中的样子，或切换 Curve 输出开关的按钮。请参阅[全局控制](midi-control.md)。 | |
| Next Master, Previous Master | 控制器上用于切换到下一个或上一个[母线预设](master.md)的按钮。 | |

已载入预设自己的 MIDI 映射位于编辑器菜单的 MIDI Mappings... 中。请参阅[MIDI 控制](midi-control.md)。
