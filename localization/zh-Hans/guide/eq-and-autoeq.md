# 耳机 EQ 和 AutoEQ

Curve 可以根据测量得到的耳机配置文件设置 Parametric EQ，因此你可以为 Mac 的所有音频校正耳机的频率响应。

## 使用 AutoEQ 耳机配置文件

此功能需要互联网连接。

1. 右键点按编辑器背景，然后选择 Curve Plug-ins > Parametric EQ (import from AutoEQ...)。
2. 在搜索框中输入你的耳机型号，例如 HD 650 或 AirPods。
3. 选择一个结果，查看其响应曲线和滤波器。
4. 点按 Use this EQ。Curve 会使用这些设置创建一个 Parametric EQ 节点。
5. 将该节点[连接](editor.md)到你的链中。
6. 选择 Save As Preset... 以保留它。

如果要更新现有的 Parametric EQ 节点，请右键点按该节点并选择 Import EQ from AutoEQ...

如果找不到某个耳机型号，请点按 Sync Index，检查 AutoEQ 数据库最近新增的内容。

## 微调或查找其他配置文件

- 要调整目标曲线和声音特征，请使用 [autoeq.app](https://autoeq.app) 并导出 EQ 曲线。
- 如果你的耳机不在列表中，也可以试试 [squig.link](https://squig.link)，它提供众包的耳机和入耳式耳机 (IEM) 测量数据。

## 导入 EQ 文件

Curve 可以导入来自 AutoEQ、Squig.link 和 REW 的 EQ 曲线，支持 `.txt`、`.csv`、`.tsv` 或 `.eq` 文件。

- 要创建新节点，请右键点按编辑器背景并选择 Curve Plug-ins > Parametric EQ (import from file...)，或将文件拖到编辑器窗口上。
- 要更新现有的 Parametric EQ 节点，请右键点按该节点并选择 Import EQ from file...也可以将文件拖到它的窗口上。

## 手动调整 EQ

连按 Parametric EQ 节点即可打开其窗口。窗口以图表显示 EQ。若要改为使用 Apple 自己的窗口，请右键点按节点，然后选择 Plug-in Window Shows，再选择 Native UI。

- 图表显示 Apple 的 EQ 计算出的 EQ 响应，每个已打开的频段都有一个带编号的圆点。
- 拖移圆点可更改其频段的频率和增益。按住 Shift 键可进行更精细的调整。
- 在圆点上向上滚动或轻扫可让其频段变窄，向下则变宽。也可以使用捏合手势。
- 连按空白处可在该处打开一个频段。连按圆点可关闭其频段。
- 右键点按圆点可更改其频段的滤波器类型。
- 响应曲线后方实时显示进入 EQ 的声音的频谱，其 dBFS 刻度在右侧。若要显示 EQ 输出的声音、同时显示两者或都不显示，请右键点按图表并选择 Spectrum，然后选择 Output、Input and Output 或 Off。该选择会随预设一起存储。
- 图表下方的列表显示每个频段，其宽度同时以 Q 值和倍频程显示。上下拖移数值可更改它，或连按数值输入新值。

若要再次查看 Apple 的窗口，请点按窗口标题栏中的绿色按钮，或右键点按图表并选择 Show Native UI。再次点按绿色按钮即可回到图表。
