# 耳机 EQ 与校正

耳机的声音很少均衡，而且会让声音听起来像在脑袋里。这两点 Curve 都能校正：

- **Parametric EQ** 根据测得的配置，将耳机的频率响应修平。
- **Headphone Crossfeed** 让每只耳朵也听到一点另一侧的声音，就像使用音箱时那样。
- **Headphone Speaker Emulation** 更进一步，在你周围的房间里放上两只音箱。

要在多个预设中使用它们，请将它们放在[母线](master.md)中。要同时校正 Mac 自身的声音，请参阅[环回和系统音频](loopback.md)。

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

## Headphone Crossfeed

使用耳机时，每只耳朵只能听到自己那一侧的声道。交叉馈送让每只耳朵也听到另一声道，声音更小、稍晚一点，就像听到另一只音箱那样，使立体声更自然。立体声。

- **Classic** 是低频混合较强的交叉馈送。
- **Natural** 就像音箱以某个角度（**Angle**，15 到 60 度）摆在你两侧，并带有真实头部双耳之间的延迟，因此声音会更靠两侧。位于中央的声音输出时与输入完全相同。
- **Amount** 设置交叉馈送的强度。

使用其窗口中的电源按钮，可对比打开和关闭时的效果。

## Headphone Speaker Emulation

在耳机中听到房间里的两只音箱。用顶部的按钮选择模型。两种模型中，**Ambience** 都设置房间声音相对音箱的音量（调到最低即 Off 时，只剩音箱的直达声）。立体声。

![Headphone Speaker Emulation，使用 Natural 模型](images/speaker-emulation@2x.png)

### Classic

控制室的声音：Headphone Crossfeed，加上少量早期反射声和房间的声音。

- **Size** 让房间的反射声来得更晚、声音持续更久，或者相反。
- **Damping** 缩短高频的余响时间，让房间更干、更暗。

### Natural

由你设置的房间。它会计算每面墙、地板和天花板的反射声、房间的低频共振以及余响的长短，全部通过在消声室中测得的头部来聆听。它一开始是一间处理良好的控制室：你可以由此更改房间的大小，调低 Treatment 让房间余响更长，或调高 Reflections 更清楚地听到墙面。

房间：

- **Width**、**Length** 和 **Height** 设置房间的大小。
- **Treatment** 设置墙面的吸声程度，从裸墙到重度处理。
- **Finish** 设置声学处理和地板的材料。**Panels** 是多孔板和地毯，对高频的吸收至少与中频相当，因此声音在消逝时会变暗。**Wood** 是木条板和木地板，对中频的吸收多于高频，让房间更明亮。
- **Reflections** 设置有多少声音以清晰反射声的形式返回，而不是散射到房间的声音中。
- **Console** 在你面前添加一张调音台，其台面会将音箱的一部分声音向上反射到你的耳朵，并挡住一部分来自地板的声音。
- **Room EQ** 像控制室的均衡器那样校正房间的低频。

音箱：

- **Monitors** 设置音箱的种类：**Mains** 嵌在前墙中，**Midfield**、**Coaxial** 或 **Nearfield** 则立于耳朵的高度。Mains 的声音扩散比其他音箱窄，低频下潜更深。
- **Distance** 和 **Angle** 设置它们的位置。每种音箱一开始都位于通常的聆听距离，直到你自己设置 Distance。如果房间太小，容不下所设的值，Distance 和 Angle 会显示实际能放下的值；换成更大的房间，你的设置就会恢复。
- **Hold Level** 让音箱在任何 Distance 下都同样响，因此移远音箱主要会突出房间的声音。关闭后，音箱会像真实的音箱那样，移远时变轻。
- 使用 Mains 时，你坐在 Distance 决定的位置。使用其他音箱时，你坐在距前墙为房间长度 38% 的位置，如果音箱需要空间则更靠后。

你的头部：

- **Head** 和 **Pinna** 让这个头部贴合你的头：头越大，音箱听起来分得越开；耳朵越大，高频的峰谷越往低处移。
- 载入它的[预设](curve-plugins.md#单个插件的预设)时，**Head** 和 **Pinna** 保持不变，因为它们配合的是你的头部，而不是房间。

更改之后，Natural 在计算新房间时会显示 **Updating…**；对于又大又空的房间，这可能需要几秒钟。在此之前，你听到的是先前的设置。
