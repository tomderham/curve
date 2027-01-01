# DAWでCurveのプラグインを使う

Curveのプラグインの多くは、Logic Pro、Ableton Live、CubaseなどのDAWで使えるように、Audio UnitsおよびVST3としても提供されています。無料で、中身は同じプラグインです。音もコントロールもプリセットも変わりません。Curveには最初から組み込まれているので、Curveで使うためにこれらをインストールする必要はなく、Curveのメニューにも表示されません。

## インストールする

macOS 14.2以降と、AppleシリコンまたはIntelプロセッサを搭載したMacが必要です。

1. [Curve_FX_Installer.pkg](https://github.com/tomderham/curve/releases/latest/download/Curve_FX_Installer.pkg)をダウンロードして開きます。すべてのプラグインが両方のフォーマットでインストールされます。一部を除くには、「インストール」をクリックする前に、リストでそのチェックを外します。
2. DAWを開きます。すでに開いている場合は、終了してから開き直します。プラグインの名前はすべてCurveで始まり、メーカー名はCurve FXです。

Curveのリリースごとに、同じバージョン番号のインストーラがあります。アップデートするには、新しいインストーラを実行します。

削除するには、DAWを終了してから、`/Library/Audio/Plug-Ins/Components`と`/Library/Audio/Plug-Ins/VST3`にある、Curveで始まるものを削除します。

## 含まれるプラグイン

- [アンプとキャビネット](amps-and-cabinets.md)：Guitar Amp、Bass Amp、IR Loader
- [DriveとSaturation](drive-and-saturation.md)：Drive、Saturation
- [EQとダイナミクス](eq-and-dynamics.md)：Graphic EQ、Exciter、Noise Gate、Compressor、De-Esser
- [Modulationとフィルター](modulation-and-filters.md)：BBD Modulation、Phaser、Tremolo、Rotary、Envelope Filter
- [DelayとReverb](delay-and-reverb.md)：Digital Delay、Tape Echo、Granular、Reverb
- [チューニングとPitch](tuning-and-pitch.md)：Chords、Harmony Ideas、Pitch、Resonator
- [ステレオ (Stereo)](stereo.md)：Widener
- [ヘッドフォンEQと補正](eq-and-autoeq.md)：Headphone Speaker Emulation
- [ループ](loops.md)：Looper

## DAWでの違い

- **ウインドウ**には、常にすべてのコントロールが表示されます。右下の角をドラッグすると、大きさを変えられます。サイズはプロジェクトと一緒に保存されます。
- **オートメーション**はノブとスイッチで使えますが、モデル、回路、モード、ジャンルの選択と、Reverbのキャラクターには使えません。これらもプロジェクトには保存されます。
- **MIDI Learn**、シーン、フットスイッチはCurve独自の機能です。DAWでは、代わりにDAWのオートメーションとコントローラの割り当てを使います。Looperのボタンはオートメーションに対応しているので、フットコントローラに割り当てられます。
- **プリセット**は、プラグインごとに保存したものがCurveとDAWで共有されます。
- **Chords**は、Curveの場合と同じように音を数秒遅らせ、DAWはそれに合わせてほかのトラックを遅らせます。録音中やライブ演奏中はオフにしてください。
- **Harmony Ideas**は、ループを再生するトラックに挿入します。MIDIキーボードからコードを渡すには、DAWがオーディオエフェクトにMIDIを送れる必要があります。
- **Looper**のループはプロジェクトと一緒には保存されません。残しておくには、**Save as File...**をクリックします。
