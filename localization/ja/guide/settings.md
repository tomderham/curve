# 設定リファレンス

Settingsメニューは、[メニューバーパネル](menu-bar-panel.md)の右上にある歯車と、エディタ左上にあるCurveのメニューのSettingsサブメニューにあります。

| 項目 | 機能 |
|---|---|
| Audio Settings... | オーディオデバイスとMIDIデバイスを選択します。[オーディオ設定とデバイス](audio-settings.md)を参照してください。 |
| Plug-in Manager | プラグインをスキャンして管理します。[Curveを使い始める](getting-started.md)を参照してください。 |
| Preferences... | 後述のPreferencesウインドウを開きます。 |
| Restore Window Layout | パネルのメニューにあります。プリセットのプラグインウインドウを、そのレイアウトのとおりに戻します。[ウインドウレイアウト](editor.md)を参照してください。 |
| Lock Plug-in Windows for This Preset | パネルのメニューにあります。プリセットのプラグインウインドウをその場所に固定します。[プラグインウインドウ](editor.md)を参照してください。 |
| Curve Help | このガイドを開きます。 |
| Curve Forum | ブラウザでCurve Forumを開きます。質問したり、プリセットを共有したり、アイデアを提案したりできます。 |
| About Curve | バージョンとライセンスの情報を表示します。 |
| Quit Curve | Curveを終了し、オーディオ処理を停止します。 |

## 環境設定 (Preferences)

Preferencesウインドウには5つのタブがあります。Curveを使っている間も開いたままにできます。

### 一般 (General)

| 項目 | 機能 | デフォルト |
|---|---|---|
| Open at Login | ログイン時にCurveを起動します。 | |
| Prevent macOS from automatically sleeping | Curveのオーディオが動作している間、Macがアイドル状態でスリープしないようにします。 | オフ |
| Release audio interface when idle | 5秒間無音が続くとインターフェイスを解放し、プリセットで仮想オーディオ入力を使っていてもAirPodsが自動で切り替わるようにします。[オーディオ設定](audio-settings.md)を参照してください。 | オフ |
| Protect against sudden loud output | 音声が途切れた直後に、Curveの出力を途切れる前と同じくらいの音量に抑え、ハウリングのようにずっと大きいままの場合は一時的にミュートします。すべてを瞬時に止められるわけではないため、特にヘッドフォンでは適切な音量にしてください。 | オン |
| Show plug-in windows on all Spaces | プラグインウインドウを、それがある操作スペースだけでなく、すべての操作スペースに表示します。 | オフ |
| Show Dock Icon | Never、While a Window Is Open、またはAlways。While a Window Is Openは、非表示のものを含め、エディタとプラグインウインドウが対象です。Dockアイコンがあると、CurveはCommand-Tabの切り替えにも表示されます。アイコンをクリックするとプラグインウインドウが最前面に移動し(非表示の場合は表示され)、エディタが開いていればエディタも最前面に移動します。ウインドウが1つも開いていない場合は、エディタが開きます。アイコンを右クリックすると、メニューバーパネル下部にあるエディタとプラグインウインドウのボタンが使えます。 | While a Window Is Open |
| Multi-Core Processing | AutomaticまたはOff。プリセットが重いとき、Automaticは別々のブランチにあるプラグイン（独自のエフェクトを持つインストゥルメントなど）を他のコアで同時に処理します。チェーン内で前後に並ぶプラグインは、引き続き1つのコアで順番に処理されます。Offではすべてを1つのコアで処理します。[各ノードの処理負荷を確認する](editor.md)を参照してください。 | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: ロックされた各ウインドウのタイトルバーに、ボタンなしで名前を表示し、ウインドウは配置したとおりに残ります。Nothing: ロックされたプラグインウインドウにプラグインだけを表示します。[プラグインウインドウ](editor.md)を参照してください。 | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | ロックされたプラグインウインドウの背後のデスクトップを覆います。 | オン |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | 読み込まれているプリセットへの未保存の変更を、プラグインの設定も含めて保持し、次にCurveを開いたときに復元します。保存しない限りプリセットファイルは変更されず、別のプリセットを読み込むと変更は破棄されます。Curveが正常に終了しなかった場合、別のプリセットを開くよう求められた場合、または使用中のインターフェイスに別のデフォルトプリセットがある場合は、復元する前に確認します。 | オン |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Curveの動作中にも変更を保存し、クラッシュ後に復元できるようにします。一部のプラグインでは、設定の保存中にオーディオが一瞬途切れることがあります。 | オフ |
| Auto-Check for App Updates | 新しいバージョンを自動で確認します。 | オン |
| Check for Updates... | 今すぐ新しいバージョンを確認します。 | |
| Record audio diagnostics for 24 hours | クリックノイズ、音切れ、レイテンシーの原因を調べるために、オーディオの動作状況をログに記録します。24時間後に自動でオフになります。Show Log in Finderでファイルを表示します。[トラブルシューティング](troubleshooting.md)を参照してください。 | オフ |

### メニューバー (Menu Bar)

| 項目 | 機能 | デフォルト |
|---|---|---|
| Use legacy menu | メニューバーアイコンをクリックすると、パネルの代わりにCurveのメニューが開きます。 | オフ |
| Menu Bar Panel Shows | パネルに表示するセクション。Tools、Plug-ins、Output controls、Output volume、Output level meter、Tempo and transportです。 | ToolsとTempo and transport以外すべて |
| Panel Background | Frosted (same as macOS menus)、Liquid Glass(システム設定 > 外観のLiquid Glassの設定に従います)、またはSolid。 | Frosted |
| Panel Appearance | Follow System、Light、またはDark。 | Follow System |

[メニューバーパネル](menu-bar-panel.md)を参照してください。

### ファイル (Files)

| 項目 | 機能 | デフォルト |
|---|---|---|
| Recordings | Audio Recorderが録音を保存し、Looperがループの保存先として最初に提示する場所。 | デスクトップ |
| Scores | スコアを開くときにScore Viewerが最初に参照する場所。 | 書類 |
| Backing Tracks | トラックを追加するときにPlayerが最初に参照する場所。 | ミュージック |
| Impulse Responses | IRを開くときにIR Loaderが最初に参照する場所。何も開いていないときに切り替えるIRもここから選ばれます。 | 書類 |
| NAM Models | モデルを開くときにNAM Loaderが最初に参照する場所。何も開いていないときに切り替えるモデルもここから選ばれます。 | 書類 |

フォルダを選ぶにはChoose...をクリックします。選んだフォルダがなくなっている場合、Curveはデフォルトを使います。[Curve Plug-ins](curve-plugins.md)を参照してください。

### キーボード (Keyboard)

| 項目 | 機能 | デフォルト |
|---|---|---|
| Volume Keys | 独自の音量コントロールがないインターフェイスで、キーボードの音量キーによってCurveの出力音量、またはInterface Loopback (In)の音量だけを設定できるようにします。[キーボードショートカット](keyboard-shortcuts.md)を参照してください。 | オフ |
| Show Volume Overlay | 音量キーで音量を変えたときに、メニューバーのサウンドアイコンの下にCurveの音量を表示します。 | オン |
| Global Menu Shortcut | どこからでもメニューバーパネルを開くキーの組み合わせを設定します。[キーボードショートカット](keyboard-shortcuts.md)を参照してください。 | オフ |
| Plug-in Windows Shortcut | どこからでもプリセットのプラグインウインドウを表示/非表示にするキーの組み合わせを設定します。 | オフ |
| Window Layout Shortcut | どこからでもプリセットのプラグインウインドウをウインドウレイアウトのとおりに戻すキーの組み合わせを設定します。 | オフ |
| Preset Keys | Keys...をクリックすると、パネルまたはCurveのメニューが開いているときに各プリセットを選択するキーを確認し、プリセットに専用のキーを割り当てられます。[キーボードショートカット](keyboard-shortcuts.md)を参照してください。 | 自動 |

### MIDI

| 項目 | 機能 | デフォルト |
|---|---|---|
| Program Change Selects Preset | コントローラからのプログラムチェンジでプリセットを読み込みます。[MIDIコントロール](midi-control.md)を参照してください。 | オフ |
| Program Numbers... | プリセットに専用のプログラム番号を割り当てます。 | 自動 |
| Next Preset Control、Previous Preset Control | プリセットを順に切り替えるコントローラのボタン。 | |
| Clear Preset Controls | これら両方のボタンの割り当てを削除します。 | |
| Show/Hide Windows、Restore Layout、Mono、Dim、Mute Output | プラグインウインドウを表示/非表示にしたり、ウインドウレイアウトのとおりに戻したり、Curveの出力スイッチを切り替えたりするコントローラのボタン。[アプリ全体のコントロール](midi-control.md)を参照してください。 | |
| Next Master、Previous Master | 次または前の[マスタープリセット](master.md)に切り替えるコントローラのボタン。 | |

読み込まれているプリセット自体のMIDIマッピングは、エディタのメニューのMIDI Mappings...にあります。[MIDIコントロール](midi-control.md)を参照してください。
