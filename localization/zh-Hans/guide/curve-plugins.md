# Curve Plug-ins

Curve 自带插件。要将其中一个添加到预设，请右键点按编辑器背景，然后选择 Curve Plug-ins。

其中许多也提供 Audio Units 和 VST3 版本，可[在 DAW 中](plug-ins-in-a-daw.md)使用。

将指针移到任意控件上可查看它的作用；在大多数窗口中，点按顶部的 ? 可打开本指南中介绍该插件的部分。

## 查找插件

- [EQ 与动态](eq-and-dynamics.md)：Parametric EQ、Graphic EQ、Exciter、Noise Gate、Compressor、De-Esser、Clipper、Volume
- [耳机 EQ 与校正](eq-and-autoeq.md)：AutoEQ 耳机配置、EQ 文件、Headphone Crossfeed、Headphone Speaker Emulation
- [音箱与箱体](amps-and-cabinets.md)：Guitar Amp、Bass Amp、NAM Loader、IR Loader
- [Drive 与 Saturation](drive-and-saturation.md)：Drive、Saturation
- [Modulation 与滤波器](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Rotary、Envelope Filter
- [Delay 与 Reverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Granular、Reverb
- [调音与 Pitch](tuning-and-pitch.md)：Tuner、Chords、Harmony Ideas、Pitch、Resonator
- [立体声](stereo.md)：Widener、Stereo Utility、Pan
- [循环](loops.md)：Looper、Loop Player
- [工具与播放](tools-and-playback.md)：Transport、Score Viewer、Music Remote、Audio Recorder、Player、Metronome
- [实用插件](utilities.md)：Gain、Meter、A/B Switch、Matrix Convolver、IR Capture、NAM Capture、Sample Delay、Invert Phase、Mid/Side Encoder、Mid/Side Decoder

## 窗口

大多数插件窗口都可以调整大小，窗口越小，显示的内容越少，例如便于放进舞台布局。许多窗口会从显示所有控件，变为只显示演奏时使用的控件，再变为只有一个开关效果的脚踏开关。点按标题栏中的绿色按钮，窗口会变为能显示全部内容的大小；再次点按可恢复。

![Drive 的窗口：显示所有控件、只显示演奏时使用的控件，以及只显示脚踏开关](images/window-sizes@2x.png)

带旋钮的窗口在拖移时会保持其形状。Transport、Chords、Harmony Ideas 和 Matrix Convolver 还可以通过拖移一边只改变宽度或高度，以便与周围的窗口对齐。

脚踏开关（某些插件上是电源按钮）与插件节点上的旁通按钮作用相同。效果打开时，它的指示灯会亮起。

要让窗口在任何大小下都显示同样的内容，请右键点按窗口背景，然后选择以下选项之一。有些插件并非每项都有。

- **Live Controls：** 演奏时使用的控件和脚踏开关。
- **Custom Controls：** 最多八个由你选择的控件，位于脚踏开关旁边。点按它们后面的 + 可选择其他控件，右键点按某个控件可移动或移除它。
- **Footswitch Only：** 只有脚踏开关。
- **Native UI：** 恢复为随窗口大小变化。

该选择会作为预设[窗口布局](editor.md#窗口布局)的一部分存储。

## 单个插件的预设

许多效果有自己的预设，与 Curve 的预设相互独立。窗口顶部的栏显示当前预设；如果之后更改过设置，名称后面会有一个 *。

- 点按名称可选择 Factory Presets 或你的 User Presets 之一，点按 ‹ 或 › 可逐个切换。
- 在同一菜单中，Save As... 会将当前设置存储为你自己的预设。Save、Rename... 和 Delete 会更改当前载入的预设。
- Show User Presets in Finder 会打开存放它们的文件夹。

载入预设不会打开或关闭效果。Curve 自身的预设会存储每个插件的设置，因此无需为保留设置而另存效果预设。

## 可通过 MIDI 学习的控件

请参阅 [MIDI 控制](midi-control.md)，了解每个插件提供的内容。

## 产品名称

本指南中的产品和公司名称是其各自所有者的商标，仅用于说明 Curve 的插件以哪些设备的电路或声音为原型或参照。Curve 与这些公司没有关联，也未获得其赞助或认可；这些公司均未提供、测试或批准这些插件。这些模型是 Curve 自己的作品，可能与原设备有所不同。
