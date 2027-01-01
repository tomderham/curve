# Curve Plug-ins

Curveには独自のプラグインが付属しています。プリセットに追加するには、エディタの背景を右クリックし、Curve Plug-insを選択します。

その多くはAudio UnitsおよびVST3としても提供されており、[DAWで](plug-ins-in-a-daw.md)使えます。

コントロールにポインタを合わせると、その働きが表示されます。ほとんどのウインドウでは、上部の ? をクリックすると、このガイドのそのプラグインの説明が開きます。

## プラグインを探す

- [EQとダイナミクス](eq-and-dynamics.md)：Parametric EQ、Graphic EQ、Exciter、Noise Gate、Compressor、De-Esser、Clipper、Volume
- [ヘッドフォンEQと補正](eq-and-autoeq.md)：AutoEQのヘッドフォンプロファイル、EQファイル、Headphone Crossfeed、Headphone Speaker Emulation
- [アンプとキャビネット](amps-and-cabinets.md)：Guitar Amp、Bass Amp、NAM Loader、IR Loader
- [DriveとSaturation](drive-and-saturation.md)：Drive、Saturation
- [Modulationとフィルター](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Rotary、Envelope Filter
- [DelayとReverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Granular、Reverb
- [チューニングとPitch](tuning-and-pitch.md)：Tuner、Chords、Harmony Ideas、Pitch、Resonator
- [ステレオ](stereo.md)：Widener、Stereo Utility、Pan
- [ループ](loops.md)：Looper、Loop Player
- [ツールと再生](tools-and-playback.md)：Transport、Score Viewer、Music Remote、Audio Recorder、Player、Metronome
- [ユーティリティ](utilities.md)：Gain、Meter、A/B Switch、Matrix Convolver、IR Capture、NAM Capture、Sample Delay、Invert Phase、Mid/Side Encoder、Mid/Side Decoder

## ウインドウ

ほとんどのプラグインウインドウはサイズを変更でき、小さくするほど表示が減ります。たとえばステージ用のレイアウトに収めるときに便利です。多くのウインドウは、すべてのコントロール、演奏中に使うコントロールだけ、エフェクトをオン/オフするフットスイッチだけ、と段階的に変わります。タイトルバーの緑のボタンをクリックすると、すべてが表示されるサイズになり、もう一度クリックすると元に戻ります。

![すべてのコントロール、演奏中に使うコントロールだけ、フットスイッチだけを表示したDriveのウインドウ](images/window-sizes@2x.png)

ノブのあるウインドウは、ドラッグしても縦横比が保たれます。Transport、Chords、Harmony Ideas、Matrix Convolverは、一辺をドラッグして幅または高さだけを変えることもでき、周りのウインドウとそろえられます。

フットスイッチ（一部のプラグインでは電源ボタン）は、プラグインのノードにあるバイパスボタンと同じ働きをします。エフェクトがオンのときはライトが点灯します。

どのサイズでもウインドウに同じものを表示するには、背景を右クリックして次のいずれかを選びます。一部のプラグインには、すべての項目があるわけではありません。

- **Live Controls:** 演奏中に使うコントロールとフットスイッチ。
- **Custom Controls:** 自分で選んだ最大8つのコントロールを、フットスイッチの横に表示します。その後ろの + をクリックするとほかのコントロールを選べ、コントロールを右クリックすると移動や削除ができます。
- **Footswitch Only:** フットスイッチだけ。
- **Native UI:** ウインドウのサイズに応じて変わる表示に戻ります。

選んだ内容は、プリセットの[ウインドウレイアウト](editor.md#ウインドウレイアウト)の一部として保存されます。

## 個々のプラグインのプリセット

多くのエフェクトには、Curveのプリセットとは別に独自のプリセットがあります。ウインドウ上部のバーに現在のプリセットが表示され、その後に設定を変えていれば名前の後ろに * が付きます。

- 名前をクリックしてFactory PresetsやUser Presetsから選ぶか、‹ または › をクリックして順に切り替えます。
- 同じメニューのSave As...で、現在の設定を自分のプリセットとして保存できます。Save、Rename...、Deleteは、読み込まれているプリセットを変更します。
- Show User Presets in Finderで、保存先のフォルダが開きます。

プリセットを読み込んでも、エフェクトのオン/オフは変わりません。Curve自体のプリセットにはすべてのプラグインの設定が保存されるので、設定を残すためにエフェクトのプリセットを保存する必要はありません。

## MIDI Learnに対応するコントロール

各プラグインが公開しているコントロールについては、[MIDIコントロール](midi-control.md)を参照してください。

## 製品名について

このガイドに出てくる製品名と会社名は、それぞれの所有者の商標です。Curveのプラグインが回路や音をモデルにした機器、または参考にした機器を示すためだけに使っています。Curveはこれらの会社と提携しておらず、後援や推奨も受けていません。また、これらの会社がプラグインを提供、テスト、承認したこともありません。モデルはCurveが独自に作ったもので、元の機器とは異なる場合があります。
