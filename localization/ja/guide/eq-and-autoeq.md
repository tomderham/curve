# ヘッドフォンEQとAutoEQ

Curveは、測定されたヘッドフォンプロファイルからParametric EQを設定できます。これにより、Macのすべてのオーディオでヘッドフォンの周波数特性を補正できます。

## AutoEQのヘッドフォンプロファイルを使用する

インターネット接続が必要です。

1. エディタの背景を右クリックし、Curve Plug-ins > Parametric EQ (import from AutoEQ...)を選択します。
2. 検索ボックスに、HD 650やAirPodsなどのヘッドフォンのモデル名を入力します。
3. 結果を選択すると、その周波数特性カーブとフィルタが表示されます。
4. Use this EQをクリックします。Curveはその設定でParametric EQノードを作成します。
5. [ノードを接続](editor.md)してチェーンに組み込みます。
6. Save As Preset...を選択して保存します。

既存のParametric EQノードを更新するには、ノードを右クリックしてImport EQ from AutoEQ...を選択します。

ヘッドフォンのモデルが見つからない場合は、Sync Indexをクリックして、AutoEQデータベースに最近追加されたものを確認します。

## 微調整や他のプロファイルを探す

- ターゲットカーブやサウンドの傾向を調整するには、[autoeq.app](https://autoeq.app)を使ってEQカーブを書き出します。
- お使いのヘッドフォンが掲載されていない場合は、ヘッドフォンやIEMの測定値が有志によって集められている[squig.link](https://squig.link)も試せます。

## EQファイルを読み込む

Curveは、AutoEQ、Squig.link、REWのEQカーブを、`.txt`、`.csv`、`.tsv`、`.eq`ファイルから読み込みます。

- 新しいノードを作成するには、エディタの背景を右クリックしてCurve Plug-ins > Parametric EQ (import from file...)を選択するか、ファイルをエディタウインドウにドラッグします。
- 既存のParametric EQノードを更新するには、ノードを右クリックしてImport EQ from file...を選択します。

## EQを手動で調整する

Parametric EQノードをダブルクリックしてウインドウを開きます。
