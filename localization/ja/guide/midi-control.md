# MIDIコントロール

MIDIコントローラやキーボードを使って、インストゥルメントプラグインの演奏、プラグインのパラメータの変更、ノードのバイパスやミュート、プリセットの切り替えができます。[Audio Settings](audio-settings.md)のMIDI入力で有効にしてください。

## プラグインの操作方法を選ぶ

コントローラからプラグインを操作する方法は2つあります。

- **MIDIをプラグインに接続する。** MIDI InputノードがMIDIをプラグインの琥珀色の入力ピンに直接送り、その扱いはプラグインが決めます。インストゥルメントを演奏するときや、プラグインに内蔵されたMIDIマッピングを使うときはこの方法を使います。
- **CurveのMIDI Learnを使う。** Curve自身がコントローラを読み取り、プラグインのパラメータ、バイパス、ミュートを変更します。MIDI Inputノードや接続は必要ありません。琥珀色の入力ピンがないプラグインや、バイパスとミュートにはこの方法を使います。

MIDI Learnで操作できるのは、プラグインがホストに公開しているパラメータだけです。プラグインによっては、特に大規模なインストゥルメントでは、一部のコントロールしか公開していません。MIDI Learn中にプラグインのウインドウでコントロールを動かしても何も起こらない場合、Curveはそのコントロールをマッピングできません。

プラグインに琥珀色の入力ピンと独自のMIDIラーン機能がある場合は、通常すべてのコントロールを操作できるため、そちらを使う方が簡単なことがよくあります。MIDI Inputノードをプラグインに接続し、プラグインのウインドウでマッピングを設定します。方法はプラグインのマニュアルを参照してください。

1つのノブやボタンには、どちらか一方の方法を使います。CurveのMIDI Learnでマッピングしたコントロールは、MIDI Inputノードを通じてプラグインに届かないため、プラグインは反応しません。

## インストゥルメントプラグインを演奏する

1. エディタの背景を右クリックし、インストゥルメントプラグインを追加します。
2. エディタの背景を右クリックし、MIDI I/O > MIDI Inputを選択します。
3. MIDI Inputノードの琥珀色のピンから、インストゥルメント上部の琥珀色のピンへドラッグします。MIDIのピンと接続は琥珀色、オーディオのピンと接続は灰色です。
4. インストゥルメントの灰色の出力ピンから、Audio Outputノードへドラッグします。
5. Save As Preset...を選択して構成を保存します。

MIDIに反応するエフェクトプラグインも同じ方法で接続します。プラグインから外部デバイスにMIDIを送るには、Audio SettingsでそのデバイスをMIDI出力として有効にし、プラグインの琥珀色の出力ピンをMIDI Outputノードに接続します。

## MIDI Learnでコントロールをマッピングする

1. エディタ左上のメニューアイコンをクリックし、MIDI Learnを選択します。エディタの枠が強調表示され、ステータスバーに手順が表示されます。
2. 操作する対象を選びます。
   - プラグインのパラメータの場合は、プラグインのウインドウを開いてコントロールを動かします。LooperなどCurve独自のプラグインでは、ボタンをクリックします。
   - ノードのバイパスの場合は、電源ボタンをクリックします。
   - ノードをミュートするには、ノードを右クリックしてMuteを選択します。
   - テンポ、Tap、Start/Stopの場合は、エディタの上部バー、またはTransportツールのウインドウでそれをクリックします。
3. コントローラのノブ、フェーダー、ボタンを動かします。マッピングはすぐに作成され、続けて他のコントロールをマッピングできます。
4. 終了するには、Escキーを押すか、もう一度MIDI Learnを選択します。

マッピングはプリセットと一緒に保存されるため、Save As Preset...を使って保存してください。

マスターのノードも同じ方法でマッピングでき、そのマッピングはマスタープリセットと一緒に保存されます。[マスター](master.md)を参照してください。

## マッピングを削除する

- 選択したパラメータ、バイパス、ミュートのマッピングを削除するには、MIDI Learn中にDeleteキーを押します。
- ノードのすべてのマッピングを削除するには、ノードを右クリックしてClear MIDI Mappingsを選択します。
- コントロールを別の対象に移すには、古いマッピングを削除します。もう一度マッピングすると対象が追加されるためです。

## マッピングしたコントロールの動作

- ノブとフェーダー(CC)は、パラメータの全範囲をカバーします。範囲は、後述のMIDI Mappings...で狭められます。
- ノートとプログラムチェンジは、対象をオン/オフします。
- バイパスとミュート、およびRecordなどのオン/オフのパラメータでは、CCボタンがモーメンタリ(押すたびに切り替わる)かラッチ(ボタンの状態に従う)かをCurveが判断します。
- 1つのコントロールで複数の対象を操作できます。MIDI Learnでもう一度マッピングすると、対象が追加されます。複数の対象を持つコントロールは、ミュートされたノードのパラメータは変更しないため、[シーン](presets.md)では1つのノブで、そのシーンが使っているインストゥルメントを操作できます。
- テンポに割り当てたノブやフェーダーは40〜240 BPMの範囲を動き、この範囲はMIDI Mappings...で狭められます。Tapに割り当てたボタンはテンポをタップし、Start/Stopに割り当てたボタンはトランスポートを開始・停止します。

マッピングのあるノードには、小さなMIDIソケットのアイコンが表示されます。ノードにポインタを合わせると、ステータスバーにマッピングが表示されます。

マッピングされたMIDIメッセージは、MIDI Inputノードを通じてプラグインに渡されません。それ以外のMIDIはすべて渡されます。

## マッピングを調整する

エディタウインドウ左上のメニューアイコンをクリックし、MIDI Mappings...を選択すると、読み込まれているプリセットとマスターのマッピングが表示されます。このウインドウは、MIDI Learnを使ったりプリセットを切り替えたりしている間も開いたままにできます。各マッピングについて、次の項目を設定できます。

- **Mode:** Range(ノブやフェーダーで値を設定)、Toggle(押すたびに2つの値を切り替え)、Follow(対象がボタンに従い、押している間またはラッチ中はオン)。
- **Input:** ノブ、フェーダー、ペダルが可動範囲の端から端までで送る値。変更しなければ0–127です。エクスプレッションペダルが0や127に届かず、パラメータがFromやToに届ききらない場合は、Learnをクリックし、ペダルを端から端まで動かしてからDoneをクリックします。5–120のように2つの値を入力することもできます。InputはRangeモードでのみ使います。
- **FromとTo:** ノブやフェーダーで動く値の範囲。範囲を狭くすると、より細かく調整できます。たとえばGainノードで-20 dB〜+6 dBにします。ToggleとFollowでは、オフとオンの値になります。パラメータの単位で値を入力するか、25%のようにパーセントで入力します。
- **Invert:** コントロールを反転します。

バイパスとミュートのマッピングにはFromとToはありません。マッピングを削除するには×をクリックします。マッピングはプリセットと一緒に保存されるため、Save As Preset...を使って変更を保存してください。

## コントローラからプリセットを切り替える

Settings > Preferences...を選択し、MIDIタブを開きます。これらの設定はすべてのプリセットに適用されます。

- **Program Change Selects Preset:** デフォルトではオフです。プログラムチェンジで、アルファベット順にプリセットを選択します。プログラム1で最初のプリセット、2で2番目のプリセットというように読み込みます。番号は、ほとんどのコントローラの表示と同じく1から始まります。MIDI自体は1つ小さい値を送るため、0〜127と表示するコントローラでは、0で最初のプリセットが選択されます。
- **Program Numbers...:** プリセットに専用の番号を割り当て、プリセットを追加したり名前を変更したりしても変わらないようにします。他のプリセットには残りの番号が割り当てられます。
- **Next Preset Control**と**Previous Preset Control:** どちらかの横にあるMIDI Learn...をクリックし、使いたいコントローラのボタンを押します。プリセットは[メニューバーパネル](menu-bar-panel.md)の表示順に、シーンのグループごとにまとめて切り替わります。
- **Clear Preset Controls:** これら両方のボタンの割り当てを削除します。

読み込まれているプリセットまたはマスター自体が同じコントロールをマッピングしている場合は、そのマッピングが優先されます。Save As Preset...やAudio Settingsなどのウインドウが開いている間は、MIDIでプリセットは切り替わりません。

## アプリ全体のコントロール

同じタブのPlug-in Windows、Output、Masterの下で、すべてのプリセットで機能するボタンをマッピングできます。

- **Show/Hide Windows:** プリセットのプラグインウインドウをまとめて表示または非表示にします。[プラグインウインドウ](editor.md)を参照してください。
- **Restore Layout:** プリセットのプラグインウインドウをウインドウレイアウトのとおりに戻します。
- **Mono**、**Dim**、**Mute Output:** [メニューバーパネル](menu-bar-panel.md)の出力スイッチです。
- **Next Master**と**Previous Master:** 次または前の[マスタープリセット](master.md)に切り替えます。

どれかの横にあるMIDI Learn...をクリックし、コントローラのボタンを押します。押すたびにオン/オフが切り替わります。Next MasterとPrevious Masterでは、マスタープリセットが切り替わります。削除するにはClearをクリックします。

## Curve独自のプラグインのコントロール

| プラグイン | コントロール |
|---|---|
| Gain | ゲインとミュート |
| Volume | Mode、Curve、Restart、Position、Min Volume、Rise、Sensitivity |
| Pan | パン |
| Clipper | Ceiling |
| Tuner | Mute、Reference、Tone |
| Chords | Delay、Capo、Spelling |
| Harmony Ideas | Genre、Ideas、Section、Level、After My Loop、Mute Input、Chords、Bass、Drums |
| Stereo Utility | モードと幅 |
| Widener | Model、各ボタン、各ノブ |
| Headphone Crossfeed | Model、Amount、Angle |
| Headphone Speaker Emulation | Model、Finish、Monitors、Console、Hold Level、各ノブ |
| A/B Switch | Select |
| Audio Recorder | 録音の開始と停止、Auto(音を検知して開始) |
| Looper | Loop、Stop/Play、Undo/Redo、Clear、Play Once、Loop Volume、Older Layers、Reverse、Half Speed |
| Player | Play/Pause、Stop、Next Track、Previous、Level |
| Loop Player | Play/Pause、Stop/Play、Play Slot 1–8、Next Slot、Previous Slot、Launch、Pitch、Speed、Sync、Time、Level |
| Metronome | Volume、Accent、Clicks |
| Music Remote | Play/Pause、Next Track、Previous Track、Volume |
| Score Viewer | Next Page、Previous Page |
| IR Loader | Next IR、Previous IR、各ノブ |
| NAM Loader | Next Model、Previous Model、Output Mode、各ノブ |
| Compressor、Drive、Phaser、Reverbなど、その他のエフェクト | Model（選べる場合）、各ボタン、各ノブ |

Invert Phase、Mid/Side EncoderとDecoderには設定がないため、代わりにバイパスをマッピングします。Sample Delayはマッピングできません。
