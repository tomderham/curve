# トラブルシューティング

## 音が出ない、または一部のチャンネルがミュートされる

- エディタ下部のステータスバーにオレンジ色のメッセージが表示されている場合は、クリックします。解決するための画面が開きます。たとえば、Curveにマイクの使用やシステムオーディオの録音を許可するシステム設定のページです。メニューバーパネルにも、ヘッダの下に同じ警告が表示されます。
- ノードがAudio Outputまでつながっているか確認します。
- プリセットにInterface Loopback (In)ノードがあるのに使用していない場合は、削除するかピンを未接続のままにします。[ループバック](loopback.md)を参照してください。
- 選択したインターフェイスを取り外した場合、Curveは別の出力を使わず、インターフェイスが戻るまで無音のままになります。別のインターフェイスを使うには、Audio Settingsで選択します。
- 負荷の高いプリセットで音が止まった場合は、数秒待ってください。macOSがCurveにオーディオを要求しなくなると、Curveはインターフェイスを再起動し、ステータスバーでそれを知らせます。再び起こる場合は、いくつかのプラグインをバイパスするか、Audio Settingsでより大きいバッファを選択します。
- バイパスまたはミュートされているノードがないこと、[Audio Settings](audio-settings.md)で正しいチャンネルが有効になっていることを確認します。

## Curve Helpでコンテンツが利用できないと表示される

Curve Helpは、Curveがアプリケーションフォルダにある場合にのみ開きます。Curveをそこに移動してから、もう一度試してください。

## Curveを開いた後に見つからない

Curveはメニューバーで動作し、通常はウインドウを開きません。メニューバーのアイコンをクリックし、パネル下部のShow Editorをクリックします。デフォルトでは、CurveがDockに表示されるのはエディタまたはプラグインウインドウが開いている間だけです。常にDockに表示するには、Settings > Preferences...を選択し、Show Dock IconをAlwaysに設定します。

## Curveのメニューバーアイコンをクリックすると別の操作スペースに移動する

Show Dock IconがNeverに設定されていると、Curveには独自のメニューバーがないため、Curveがアクティブなアプリの間も、メニューバーは直前に使っていたアプリのものになります。メニューバーをクリックするとそのアプリが再びアクティブになり、システム設定 > デスクトップとDockで「アプリケーションの切り替えで、アプリケーションのウインドウが開いている操作スペースに移動」がオンの場合、macOSはそのアプリの操作スペースに移動します。Settings > Preferences...で、Show Dock IconをWhile a Window Is OpenまたはAlwaysに設定してください。

## プリセットへの変更が消えた

Curveは変更をプリセットに自動では保存しません。Save As Preset...を使って既存のプリセットを置き換えてください。Curveは終了時に未保存の変更を保持しますが、別のプリセットを読み込むと破棄されます。[プリセット](presets.md)を参照してください。

## プラグインがメニューにない

Settings > Plug-in Managerを選択し、Scan for New Plug-insをクリックします。[Curveを使い始める](getting-started.md)を参照してください。

Plug-in Managerのリストの下部に赤字で表示され、カテゴリがScan failedになっている場合、そのプラグインはクラッシュしたか、読み込みに30秒以上かかったため、以降のスキャンでは省略されます。右クリックしてRetry Scanを選択するか、Remove from Listを選択してリストから消去します。失敗したすべてのプラグインを再試行するには、More...をクリックしてRetry Failed Plug-insを選択します。

## プラグインのピン数が正しくない

ノードを右クリックし、Configure Audio I/Oを選択します。

## サンプルレートが変わり続ける

他のアプリがハードウェアのサンプルレートを変更している可能性があります。Curveに強制的に元に戻させるには、[Audio Settings](audio-settings.md)でAlways enforce sample rateをオンにします。

## ステータスバーにReleased while idleと表示される

Release audio interface when idleがオンになっていて、何も再生されていなかったため、Curveがインターフェイスを解放しています。音が鳴り始めると、Curveはインターフェイスを再び使います。[オーディオ設定とデバイス](audio-settings.md)を参照してください。

## バイパスしてもプラグインがオンのままになる

プラグインによっては独自のバイパス機能を持ち、ノードのバイパスボタンはそれを使いますが、プラグインがそれに従わないことがあります。その場合、ボタンはプラグインをバイパス中と表示しますが、プラグインは処理を続けます。ノードを右クリックしてUse Curve's Bypassを選択すると、Curve自身がプラグインをバイパスします。[ノードメニュー](editor.md)を参照してください。

## 重いプリセットで音が途切れる

エディタの背景を右クリックしてShow Processing Loadを選択し、どのプラグインの負荷が最も大きいかを確認します。PreferencesでMulti-Core ProcessingがAutomaticになっていることを確認してください。別々のブランチにあるプラグインは複数のコアに分散されますが、チェーン内で前後に並ぶプラグインは引き続き1つのコアで順番に処理されるため、重いプラグインが長く連なるチェーンでは処理が追いつかないことがあります。[Audio Settings](audio-settings.md)でバッファサイズを大きくすると、各プラグインの処理時間に余裕ができますが、レイテンシーが増えます。[各ノードの処理負荷を確認する](editor.md)を参照してください。

## Multi-Core Processingのときだけプラグインの音が途切れる、またはクラッシュする

古いプラグインの中には、2つのコピーが同時に動作すると正しく動かないものがあります。プラグインのノードを右クリックしてExclude from Multi-Core Processingを選択すると、そのプラグインのすべてのコピーが1つのコアで処理されます。それでも解決しない場合は、PreferencesでMulti-Core ProcessingをOffにしてください。

## クリックノイズ、音切れ、レイテンシーの原因がわからない

PreferencesでRecord audio diagnostics for 24 hoursをオンにし、問題が起きるまでCurveを使い、その時刻を控えておきます。Show Log in Finderをクリックするとログを確認できます。ログには、Curveが時間内に処理を終えられなかったブロックと最も時間のかかったプラグイン、macOSによるCurveの呼び出しが遅れたとき、[ループバック](loopback.md)のデータが足りなくなったとき、インターフェイスと各プラグインのレイテンシー、処理がコアにどう分散されたかが記録されます。その時刻に何も記録されていなければ、Curveの処理は間に合っていたので、プラグイン自体、インターフェイスとそのケーブル、ほかのアプリを確認してください。

ログは、自分で誰かに送らない限りMacの中にとどまります。オーディオデバイス、プリセット、プラグインの名前は含まれますが、音声は含まれません。問題を報告するときは、ログを添付し、問題が起きた時刻を知らせてください。

## Bypass Effectsでプラグインがオフにならない

Bypass Effectsはエフェクトだけをバイパスします。インストゥルメント、Player、Looperなどのオーディオソースと、Meterは動作し続けます。これらをバイパスしても無音になるだけだからです。オフにするには、それぞれのスイッチを使います。

## AirPodsが自動で切り替わらない

プリセットのAudio Inputノードに何かが接続されていないか確認します。Curveがオーディオ入力を開いている間、macOSはAirPodsを切り替えないため、不要であれば接続を外します。Macで再生している音を聴くには、代わりにInterface Loopback (In)ノードを使います。BlackHoleなどの仮想デバイスでAudio Inputが必要な場合は、Settings > Preferences...を選択し、Release audio interface when idleをオンにします。[オーディオ設定とデバイス](audio-settings.md)を参照してください。

## 音量キーでCurveの音量が変わらない

- Settings > Preferences...のKeyboardタブで、Volume KeysがOffに設定されていないか確認します。
- KeyboardタブにAllow Accessibility Access...が表示されている場合は、それをクリックし、アクセシビリティでCurveをオンにします。すでにオンになっている場合は、一度オフにしてから再びオンにします。
- When macOS Can't Control the Interface's Volumeの場合、Curveが再生に使うチャンネルの音量をmacOSが設定できるとき、またはmacOSの出力がCurveの出力インターフェイスでないときは、macOSがキーを使います。Audio SettingsでForce macOS system output to this interfaceをオンにするか、Alwaysを選択してください。[キーボードショートカット](keyboard-shortcuts.md)を参照してください。
- Control Interface Loopback Volumeの場合、Curveがキーを受け取るのは、プリセットに接続されたInterface Loopback (In)ノードがある間だけです。[ループバック](loopback.md)を参照してください。

## CurveがMIDIコントローラに反応しない

Audio SettingsのMIDI入力でコントローラが有効になっていること、マッピングがプリセットと一緒に保存されていることを確認します。[MIDIコントロール](midi-control.md)を参照してください。

## ここの方法で解決しない

[Curve Forum](https://tomderham.github.io/curve/forum/)で質問してください。SettingsメニューのCurve Forumからも開けます。何が起きたか、CurveとmacOSのバージョン、使っているオーディオインターフェイスとプラグインを書いてください。フォーラムは誰でも読めます。投稿には無料のアカウントが必要です。
