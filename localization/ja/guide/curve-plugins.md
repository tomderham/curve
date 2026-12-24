# Curve Plug-ins

Curveには次のプラグインが含まれています。プリセットにプラグインを追加するには、エディタの背景を右クリックしてCurve Plug-insを選択します。そこでは見出しごとにまとめられ、ツールが最初に並んでいます。

ウインドウ内のコントロールにポインタを合わせると、エディタが開いているかどうかに関係なく、その機能が表示されます。

Meter、Tuner、Audio Recorder、Looper、Player、Metronome、Music Remoteのウインドウは、たとえばステージ用のレイアウトに合わせて小さくすると、演奏に使うコントロールを残し、小さくなるにつれてオプションを省きます。大きくすると元に戻ります。


Graphic EQ、Exciter、Gain、Volume、Compressor、Clipper、Pan、Stereo Utility、Widener、Sample Delay、Headphone Crossfeed、Headphone Speaker Emulation、IR Loader、NAM Loader、Noise Gate、A/B Switch、およびエフェクト（BBD Modulation、Digital Delay、Drive、Envelope Filter、Phaser、Pitch、Reverb、Resonator、Saturation、Tape Echo、Tremolo）のウインドウはサイズを変更でき、コントロールもそれに合わせて大きくなったり小さくなったりします。フットスイッチのあるものは、十分に小さくするとフットスイッチだけが表示されるので、たとえばステージ用のレイアウトから切り替えられます。ウインドウのタイトルバーにはRodentのようなモデル名が表示されます。ロックされたウインドウのタイトルバーが何も表示しない（Nothing）設定のときは、名前がフットスイッチ、またはLive ControlsやCustom Controlsの上に表示されます。Compressor、Graphic EQ、NAM Loader、Noise Gate、Volumeと各エフェクトは、その前にまず、ペダル本来のつまみなど、演奏に使うコントロールだけを表示します。A/B Switch、Sample Delay、Gain、Pan、Stereo Utilityにはフットスイッチがなく、コントロールが読める大きさまでしか小さくなりません。

タイトルバーの緑色のボタンを押すと、これらのどのウインドウも、すべてのコントロールが表示される大きさになり、もう一度押すと元の大きさに戻ります。

ウインドウの表示内容をサイズに関係なく固定するには、ウインドウの背景かフットスイッチを右クリックするか、ノードのメニューのPlug-in Window Showsを使って、Live Controls（演奏に使うコントロールとフットスイッチ）、Custom Controls（自分で選んだコントロール）、またはFootswitch Onlyを選択します。Native UIを選択すると、再びウインドウのサイズに応じて変わるようになります。Clipper、Exciter、Headphone Crossfeed、Headphone Speaker Emulation、IR Loader、WidenerにはLive Controlsがありません。Clipper、Headphone Crossfeed、Headphone Speaker Emulationにはフットスイッチの代わりに電源ボタンがあり、メニューにはPower Button Onlyが表示されます。Gain、Pan、Stereo Utility、Sample Delay、A/B Switchにも電源ボタンがあり、どのサイズでもすべてのコントロールを表示します。小さくしたA/B Switchは、選択を順に切り替える1つのボタンだけを表示します。緑色のボタンはこの場合もすべてのコントロールを表示し、もう一度押すとウインドウを元の状態に戻します。この選択は、ウインドウレイアウトの一部として保存されます。Curveのエフェクトをプラグインとして使うほかのアプリでは、ウインドウを閉じるまで有効で、Custom Controlsはありません。

Custom Controlsは、自分で選んだコントロールを最大8つまで、フットスイッチの横に表示します。最初は演奏に使うコントロールが並びます。ほかのものを選ぶには、後ろにある+をクリックします。移動や削除をするには、[ほかのプラグイン](editor.md)と同じように、コントロールを右クリックします。現在のモデルで使わないコントロールは薄く表示され、位置はそのままです。IR LoaderではNext IRとPrevious IR、NAM LoaderではNext ModelとPrevious Modelも選べます。

ほとんどのエフェクトのウインドウは、機材の前面のように並んでいます。主なつまみはパネルの上に、細かい設定と Curve で追加したものはその下にあります。パネルの窓には、今の設定でエフェクトが何をするかが表示されます。これはエフェクト自身が計算したもので、設定を変えると描き直されますが、演奏に合わせて動くことはありません。BBD Modulation と Phaser はスイープ（Analog Delay は繰り返し）を、Envelope Filter は 2 つの弾いた音にフィルターがどう追従するかを、Compressor はその 2 つの音の入力と出力を、Tremolo は時間に沿ったレベルを、Saturation と Drive はサイン波の入力と出力を、Tape Echo はテープと Mode で選んだヘッドを、Reverb と Digital Delay は短いノイズのバーストの後に続く音を、Exciter は Tune の周波数の音とそれに加える倍音を、Resonator はピンクノイズの中で鳴らす和音を、Graphic EQ は周波数特性を、Headphone Crossfeed は片側の音がそれぞれの耳にどれだけ届くかを、Headphone Speaker Emulation はスピーカーの音に続く部屋の響きを、Widener は Double の音や Micro-Pitch のコピーがドライ音に対してどこに来るか（早いか遅いか、高いか低いか。音量が大きいほど点も大きくなります）を、Spread と Width では中央と左右のレベルを、IR Loader は IR のレベルの時間変化、またはキャビネットの周波数特性を、Pitch は弾いた音と並べて各ボイスのピッチとレベルを示します（Bend では、ペダルをかかとからつま先へ動かして戻したとき、または Hold を押して離したときのピッチの時間変化）。Noise Gate の窓はライブのメーターで、Tremolo の現在の速さのようなライブの表示も窓の中に出ます。

これらのウインドウの多くには、上部にバーがあります。右端の ? をクリックすると、このガイドのそのプラグインの部分が開きます。プリセットのあるエフェクト（BBD Modulation、Compressor、Digital Delay、Drive、Envelope Filter、Exciter、Graphic EQ、Noise Gate、Phaser、Pitch、Resonator、Reverb、Saturation、Tape Echo、Tremolo、Volume、Widener）では、そこに現在のプリセット名も表示されます。名前をクリックすると Factory Presets や User Presets からプリセットを読み込めます。‹ や › をクリックすると順に切り替わります。名前の後ろの * は、プリセットを読み込んでから設定が変わったことを示します。

同じメニューの Save As... は現在の設定を自分のプリセットとして保存し、Save、Rename...、Delete は読み込んでいるプリセットを変更します。自分のプリセットは ~/Library/Audio/Presets/Curve の、エフェクトごとのフォルダに保存されます。Show User Presets in Finder でそのフォルダが開きます。プリセットを読み込んでも、Bypass や、設定するのではなく演奏中に操作するコントロール（Reverb の Freeze など）はそのままです。Curve のプリセットには、各プラグインの設定が、元になったプリセットの名前と一緒に保存されます。ウインドウを十分に小さくすると、バーは表示されなくなります。

## プラグインを探す

- [ツールと再生](tools-and-playback.md)：Transport、Score Viewer、Music Remote、Audio Recorder、Looper、Player、Loop Player、Metronome
- [EQとダイナミクス](eq-and-dynamics.md)：Parametric EQ、Graphic EQ、Exciter、Gain、Volume、Noise Gate、Compressor、Clipper、Meter
- [アンプ、ヘッドフォン、ステレオ](amps-headphones-stereo.md)：IR Loader、NAM Loader、Headphone Crossfeed、Headphone Speaker Emulation、Pan、Stereo Utility、Widener、Mid/Side Encoder、Mid/Side Decoder、Sample Delay、Invert Phase、A/B Switch
- [チューニングとPitch](tuning-and-pitch.md)：Tuner、Chords、Pitch、Resonator
- [DriveとSaturation](drive-and-saturation.md)：Drive、Saturation
- [Modulationとフィルター](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Envelope Filter
- [DelayとReverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Reverb

## MIDI Learnに対応するコントロール

各プラグインが公開しているコントロールについては、[MIDIコントロール](midi-control.md)を参照してください。
