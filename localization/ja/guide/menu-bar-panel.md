# メニューバーパネル

メニューバーのCurveのアイコンをクリックすると、パネルが開きます。エディタを開かずに、プリセットの切り替え、プラグインのオン/オフ、Curveの出力の設定ができます。閉じるには、パネルの外側をクリックするか、Escキーを押します。

![プリセット、マスタープリセット、プラグイン、出力が並ぶメニューバーパネル](images/menu-bar-panel@2x.png)

以前のバージョンのCurveでアイコンから開いていたシンプルなメニューのほうがよければ、Settings > Preferences...を選択し、Menu BarタブでUse legacy menuをオンにします。

## ヘッダ

ヘッダには、出力インターフェイスとそのサンプルレートが表示されます。ポインタを合わせると、バッファサイズとプラグインのレイテンシーが表示されます。何も再生していない間にCurveがインターフェイスを解放している場合は、Released while idleと表示されます。[AirPodsと自動切り替え](audio-settings.md)を参照してください。macOSがマイクを許可していないなど、Curveが入力やループバックを聞けない原因があるときは、ヘッダの下に警告が表示され、解決するための画面を開くボタンが付きます。

歯車をクリックするとSettingsメニューが開き、Audio Settings...、Plug-in Manager、Preferences...、Restore Window Layout、Lock Plug-in Windows for This Preset、Curve Help、Curve Forum、About Curve、Quit Curveがあります。

## プリセット (Presets)

プリセットはアルファベット順に表示されます。[シーン](presets.md)のグループはそれぞれ1枚のカードにまとめられ、端にそのグループの色が付きます。現在のプリセットにはチェックマークが付きます。プリセットをクリックすると、そのプリセットに切り替わります。

各プリセットの横にあるキーを押すと、パネルが開いている間にそのプリセットを選択できます。プリセットを右クリックしてKeyを選択すると、専用のキーを割り当てられます。[キーボードでプリセットを切り替える](keyboard-shortcuts.md)を参照してください。

現在のプリセットに未保存の変更があると、見出しにPresets • modifiedと表示されます。保存するにはSave...をクリックします。[プリセット](presets.md)を参照してください。

## マスター (Master)

現在のプリセットにMasterノードがある間は、プリセットの横のMaster列にマスタープリセットが一覧表示されます。現在のものにはチェックマークが付きます。クリックするとマスターをそのプリセットに切り替えます。見出しの横のオレンジ色の点は、マスタープリセットに保存されていない変更があることを示します。[マスター](master.md)を参照してください。

## ツール (Tools)

デフォルトではオフです。PreferencesのMenu Barタブでオンにします。プリセットにTransportやScore Viewerなどのツールがある場合は、それぞれにボタンが表示されます。ツールのウインドウが開いている間はボタンが点灯します。クリックするとウインドウを開閉します。表示から外すには、エディタでそのチップを右クリックし、Show in Menu Bar Panelをオフにします。[Curve Plug-ins](curve-plugins.md)を参照してください。

## プラグイン (Plug-ins)

現在のプリセットのプラグインが一覧表示され、それぞれにオン/オフを切り替えるスイッチと、ウインドウを開閉するボタンがあります。バイパスまたはミュートされたプラグインは薄く表示され、ミュートされたものにはその旨が表示されます。Meterプラグインはレベルを表示します。横の矢印をクリックすると、ウインドウと同じ測定値が表示されます。Tunerは聴こえた音名と、ずれを示す点を表示します。横の矢印をクリックすると針と弦が表示され、スイッチでチューニング中に出力をミュートできます。

プリセットにMasterノードがある間は、[マスター](master.md)内のプラグインも、プリセットのプラグインの後にMasterという見出しの下に表示できます。指定しない限り表示されません。マスターのエディタでプラグインのノードを右クリックし、Show in Menu Bar Panelを選びます。Bypass Effectsはこれらをバイパスしません。

プラグインを右クリックすると、ほかのオプションが表示されます。ウインドウを開く/閉じる、Keep Window on Top（[プラグインウインドウ](editor.md)を参照）、Bypass、Mute、Hide from Menu Bar Panelです。非表示にしたプラグインを再び表示するには、エディタでそのノードを右クリックし、Show in Menu Bar Panelを選択します。

Bypass Effectsをクリックすると、プリセット内のすべてのエフェクトを一度にバイパスして、エフェクトの有無を聴き比べられます。インストゥルメント、Player、Looperなどのオーディオソースと、Meter、Tuner、Chordsは動作し続けます。元に戻すにはTurn Effects Onをクリックします。これによってプリセットは変更されません。

## テンポ (Tempo)

デフォルトではオフです。PreferencesのMenu Barタブでオンにします。プリセットのテンポ(クリックして入力できます)、拍子、Tap、トランスポートのPlay/Stopが表示されます。[テンポとトランスポート](editor.md)を参照してください。

## 出力 (Output)

これらは、すべてのプリセットで、Curveが再生するすべての音に適用されます。

- **Mono:** 出力のペアをそれぞれモノラルにミックスします。
- **Dim:** Curveの出力を20 dB下げます。
- **Mute:** Curveの出力をミュートします。

これらはオフにするまでオンのままで、オンになっている間はエディタのステータスバーに表示されます。MIDIコントローラに割り当てることもできます。[MIDIコントロール](midi-control.md)を参照してください。

スライダは、macOSの音量メニューと同じように、出力インターフェイス自体の音量を設定します。macOSで設定できる音量がインターフェイスにない場合、スライダーは代わりにCurve自体の音量を設定します。キーボードの音量キーでもCurveの音量を設定するには、Settings > Preferences...のKeyboardタブにあるVolume Keysでオンにします。[音量キーでCurveの音量を設定する](keyboard-shortcuts.md)を参照してください。設定できる音量がない場合、スライダは表示されません。右側のメーターはCurveの出力レベルを示します。

## フッタ

- **Show Editor:** エディタを開きます。エディタが開いているときは、エディタを隠すか、他のウインドウの後ろや別の操作スペースにある場合は最前面に移動します。
- **Hide Plug-in Windows:** プリセットの開いているプラグインウインドウをまとめて隠します。Show Plug-in Windowsで再び表示します。[プラグインウインドウ](editor.md)を参照してください。

CurveがDockにあるときは、Dockのアイコンを右クリックしても同じ2つのコマンドを使えます。

## パネルをカスタマイズする

Settings > Preferences...を選択し、Menu Barタブを開きます。

| 項目 | 機能 | デフォルト |
|---|---|---|
| Use legacy menu | メニューバーアイコンをクリックすると、パネルの代わりにCurveのメニューが開きます。 | オフ |
| Menu Bar Panel Shows | 表示するセクションを選びます。Tools、Plug-ins、Output controls、Output volume、Output level meter、Tempo and transportです。 | ToolsとTempo and transport以外すべて |
| Panel Background | Frosted (same as macOS menus)、Liquid Glass(システム設定 > 外観のLiquid Glassの設定に従います)、またはSolid。 | Frosted |
| Panel Appearance | Follow System、Light、またはDark。 | Follow System |
