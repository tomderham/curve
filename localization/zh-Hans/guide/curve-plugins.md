# Curve Plug-ins

Curve 包含以下插件。要将插件添加到预设，请右键点按编辑器背景并选择 Curve Plug-ins。插件在那里按标题分组，工具排在最前面。

将指针移到这些插件窗口中的某个控件上，即可查看它的作用，无论编辑器是否打开。

将 Meter、Tuner、Audio Recorder、Looper、Player、Metronome 或 Music Remote 的窗口缩小（例如为了适应舞台布局）时，它会保留你演奏时用到的控件，并随着窗口变小而省略一些选项。将窗口放大即可恢复它们。


Graphic EQ、Exciter、Gain、Volume、Compressor、Clipper、Pan、Stereo Utility、Widener、Sample Delay、Headphone Crossfeed、Headphone Speaker Emulation、IR Loader、NAM Loader、Noise Gate、A/B Switch 以及效果器（BBD Modulation、Digital Delay、Drive、Envelope Filter、Phaser、Pitch、Reverb、Resonator、Saturation、Tape Echo 和 Tremolo）的窗口可以调整大小，控件会随之放大或缩小。带脚踏开关的窗口足够小时，只显示脚踏开关，例如便于在舞台布局中开关它。窗口的标题栏会显示型号，例如 Rodent；如果锁定窗口的标题栏设为不显示任何内容（Nothing），名称则显示在脚踏开关上方，或 Live Controls、Custom Controls 上方。Compressor、Graphic EQ、NAM Loader、Noise Gate、Volume 和各效果器会先只显示演奏时用到的控件，例如踏板自身的旋钮。A/B Switch、Sample Delay、Gain、Pan 和 Stereo Utility 没有脚踏开关，只能缩小到控件仍可看清的大小。

标题栏中的绿色按钮会将这些窗口中的任何一个调整到能显示其全部控件的大小，再按一次则恢复原来的大小。

若要让窗口在任何大小下都显示相同的内容，请右键点按窗口背景或脚踏开关，或使用其节点菜单中的 Plug-in Window Shows，然后选择 Live Controls（演奏时用到的控件和脚踏开关）、Custom Controls（你选择的控件）或 Footswitch Only。选择 Native UI 后，窗口会重新随大小改变显示内容。Clipper、Exciter、Headphone Crossfeed、Headphone Speaker Emulation、IR Loader 和 Widener 没有 Live Controls。Clipper、Headphone Crossfeed 和 Headphone Speaker Emulation 用电源按钮代替脚踏开关，因此其菜单中为 Power Button Only。Gain、Pan、Stereo Utility、Sample Delay 和 A/B Switch 也有电源按钮，并且在任何大小下都显示全部控件。A/B Switch 缩小后只显示一个按钮，用来依次切换各个选项。绿色按钮仍会显示全部控件，再按一次则让窗口恢复原样。此选择会作为窗口布局的一部分存储。在其他 App 中将 Curve 的效果器用作插件时，此选择在窗口关闭前有效，且没有 Custom Controls。

Custom Controls 会在脚踏开关旁显示你选择的控件，最多八个。开始时显示的是演奏时用到的控件。点按它们后面的 + 可选择其他控件；右键点按某个控件可移动或移除它，与[其他插件](editor.md)相同。当前型号不使用的控件会变暗，并保留其位置。IR Loader 可以加入 Next IR 和 Previous IR，NAM Loader 可以加入 Next Model 和 Previous Model。

大多数效果器窗口都像设备的前面板那样布置：主要控件在面板上，更精细的控件和 Curve 自己的控件在面板下方。面板中的窗口显示效果器在当前设置下的作用，由效果器自己计算，设置改变时重新绘制；它不会随你的演奏而动。BBD Modulation 和 Phaser 显示它们的扫频，Analog Delay 则显示它的重复声；Envelope Filter 显示滤波器如何跟随两个拨弦音；Compressor 显示这两个音的输入和输出；Tremolo 显示电平随时间的变化；Saturation 和 Drive 显示正弦波的输入和输出；Tape Echo 显示磁带和 Mode 选中的磁头；Reverb 和 Digital Delay 显示一小段噪声爆发之后的声音；Exciter 显示位于 Tune 频率的一个音，以及为它添加的谐波；Resonator 显示它在粉红噪声中奏响的和弦；Graphic EQ 显示它的频率响应；Headphone Crossfeed 显示一侧的声音有多少到达每只耳朵；Headphone Speaker Emulation 显示音箱声音之后的房间声；Widener 显示 Double 的音符或 Micro-Pitch 的副本相对干声的位置（提前或延后、偏高或偏低，越响则点越大），Spread 和 Width 则显示中间和两侧的电平；IR Loader 显示 IR 随时间变化的电平，或箱体的频率响应；Pitch 在你所弹的音符旁显示每个声部的音高和电平（Bend 显示踏板从脚跟到脚尖再回来，或按下再松开 Hold 时音高随时间的变化）。Noise Gate 的窗口就是它的实时表头，实时读数（例如 Tremolo 当前的速度）也显示在窗口中。

这些窗口大多在顶部有一个栏。点按其右端的 ? 即可打开本指南中介绍该插件的部分。带有预设的效果器（BBD Modulation、Compressor、Digital Delay、Drive、Envelope Filter、Exciter、Graphic EQ、Noise Gate、Phaser、Pitch、Resonator、Reverb、Saturation、Tape Echo、Tremolo、Volume 和 Widener）还会在那里显示当前预设的名称。点按名称可载入 Factory Presets 中的某个预设或你的 User Presets 中的某个预设，点按 ‹ 或 › 可逐个切换。名称后面的 * 表示载入预设后有设置被更改过。

在同一菜单中，Save As... 会把当前设置存储为你自己的预设，Save、Rename... 和 Delete 则用于更改当前载入的预设。你的预设存储在 ~/Library/Audio/Presets/Curve 中，每个效果器一个文件夹；Show User Presets in Finder 会打开它。载入预设不会改变 Bypass，也不会改变那些用来演奏而非设置的控件，例如 Reverb 中的 Freeze。Curve 预设会存储每个插件的设置，以及这些设置所来自的预设名称。把窗口缩得足够小时，这个栏会消失。

## 查找插件

- [工具与播放](tools-and-playback.md)：Transport、Score Viewer、Music Remote、Audio Recorder、Looper、Player、Loop Player、Metronome
- [EQ 与动态](eq-and-dynamics.md)：Parametric EQ、Graphic EQ、Exciter、Gain、Volume、Noise Gate、Compressor、Clipper、Meter
- [放大器、耳机与立体声](amps-headphones-stereo.md)：IR Loader、NAM Loader、Headphone Crossfeed、Headphone Speaker Emulation、Pan、Stereo Utility、Widener、Mid/Side Encoder、Mid/Side Decoder、Sample Delay、Invert Phase、A/B Switch
- [调音与 Pitch](tuning-and-pitch.md)：Tuner、Chords、Pitch、Resonator
- [Drive 与 Saturation](drive-and-saturation.md)：Drive、Saturation
- [Modulation 与滤波器](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Envelope Filter
- [Delay 与 Reverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Reverb

## 可通过 MIDI 学习的控件

请参阅 [MIDI 控制](midi-control.md)，了解每个插件提供的内容。
