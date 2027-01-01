# Curve 入门指南

Curve 需要 macOS Sonoma 14.2 或更高版本，支持 Apple 芯片或 Intel 处理器。

## 安装 Curve

1. 从[最新发行版本](https://github.com/tomderham/curve/releases/latest/download/Curve_Installer.dmg)下载 Curve。
2. 打开磁盘映像，将 `Curve.app` 拖到旁边的“应用程序”文件夹。
3. 从“应用程序”文件夹打开 Curve。如果从磁盘映像打开，Curve 会提出将自己移到那里：点按 Move to Applications。

Curve 运行在菜单栏中。编辑器窗口会在首次使用时打开。此后 Curve 启动时不会打开任何窗口，并且只有在编辑器或插件窗口打开时才会出现在程序坞中。

点按 Curve 的菜单栏图标可打开[菜单栏面板](menu-bar-panel.md)，你可以在那里切换预设和打开编辑器。Curve 的菜单是编辑器窗口左上角的菜单图标。Audio Settings... 和 Preferences... 等 Settings 项目位于该菜单的 Settings 子菜单中，也位于面板右上角的齿轮菜单中。

## 扫描插件

如果你只想使用 macOS 的内置插件（例如 AUNBandEQ）或 [Curve 自带的插件](curve-plugins.md)，可以跳过此步骤。

首次打开时，Curve 会提出扫描你的 Mac 上已有的插件：点按 Scan Now。要稍后扫描或再次扫描：

1. 选择 Settings > Plug-in Manager。
2. 点按 Scan for New Plug-ins。它会扫描 AU、VST3 和 LV2 插件，并跳过未安装任何插件的格式。这可能需要一些时间，macOS 可能会要求你允许 Curve 访问插件使用的文件夹。
3. 关闭窗口。

旁边的 More... 包含其他选项，例如清除列表。在 Plug-in Formats 下，取消勾选你不使用的格式，例如只使用 AU 插件时取消勾选 VST3：该格式的插件会从列表中移除，扫描时也会跳过它。使用其中某个插件的预设仍会加载它，而 macOS 的内置 AU 始终保留。再次勾选即可扫描该格式。

当插件被安装、更新或移除时（包括 Curve 正在运行时），Curve 会询问是否更新列表，以免列表过时。点按 Update List 只扫描有变化的插件。如果其中有你在 Curve 启动后用过的插件，Curve 随后会提示重新启动，因为在 Curve 退出之前，macOS 会一直运行最先载入的版本。如果不想再被询问，请在 More... 中取消勾选 Ask When Plug-ins Change。

## 选择音频设备

1. 选择 Settings > Audio Settings...
2. 选择输出接口；除非你使用[环回](loopback.md)，否则还要选择输入接口。在没有输出接口期间，编辑器底部的状态栏会显示 No audio interface：点按它即可打开 Audio Settings。
3. 选择所需的通道，以及采样率和缓冲区大小。
4. 如果你使用 MIDI，请选择你的 MIDI 接口。
5. 关闭窗口。

## 创建你的第一个预设

预设是编辑器中一条由已连接节点组成的链。如果编辑器没有打开，请点按菜单栏面板底部的 Show Editor。

1. 你会看到 Audio Input、Interface Loopback (In) 和 Audio Output 节点，已启用的通道显示为灰色引脚。
2. 右键点按编辑器背景并选择一个插件。其节点随即出现，输入在顶部，输出在底部。或者点按编辑器左上角的 + 并搜索一个插件。
3. 从输入节点的灰色引脚拖到插件的输入引脚。
4. 从插件的输出引脚拖到 Audio Output 节点。
5. 连按插件节点，打开其窗口并进行调整。
6. 从 Curve 的菜单中选择 Save As Preset...，然后为预设命名。

一个预设所需的就是这些。如果你希望每个预设之后都有同样的耳机或扬声器校正，或其他插件，以后可以将预设连接到 Master 节点，而不是直接连接到 Audio Output。请参阅[母线 (Master)](master.md)。

如果预设不使用 Interface Loopback (In) 节点，请将其移除，或至少不要连接其引脚。否则它可能会使你的音频静音。

使用特殊路由时请务必小心。Curve 对反馈回路有一定的保护，但错误的配置仍可能损坏设备或你的听力。

## 完成设置

- 首次打开时，Curve 会询问是否在登录时打开。要以后更改，请选择 Settings > Preferences...，然后打开或关闭 Open at Login。
- 自动检查更新默认打开。要关闭它，请选择 Settings > Preferences...，然后关闭 Auto-Check for App Updates。

## 后续步骤

- [菜单栏面板](menu-bar-panel.md)
- [预设](presets.md)
- [母线 (Master)](master.md)
- [耳机 EQ 与校正](eq-and-autoeq.md)
- [环回和系统音频](loopback.md)
