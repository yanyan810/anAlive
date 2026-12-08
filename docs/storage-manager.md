# 生成ファイルの保存設定

Debug／Developmentのタイトル画面にある **Title Lighting**、またはゲーム画面の **FPS Debug Tools** から **Storage Manager** を開けます。カテゴリを選び、保存期間、最大容量、最大件数、自動クリーンアップを変更して **Save settings** を押します。設定はプロジェクトの `generated/storage-settings.json` に保存されます。

| 対象 | 初期保存期間 | 初期容量 | 初期件数 |
| --- | ---: | ---: | ---: |
| 通常ログ（ビルドログ） | 7日 | 100 MB | 制限なし |
| エラーログ | 30日 | 100 MB | 制限なし |
| DebugAIの診断ログ | 7日 | 100 MB | 制限なし |
| 自動検証結果 | 14日 | 200 MB | 制限なし |
| アセットキャッシュ | 制限なし | 2 GiB | 4,096 |

値の `0` はその項目の制限なしを表します。期限切れと、容量・件数を超えたときの古い生成物を整理します。保護対象には制限を適用しません。容量はクリーンアップを実行する時点の目安です。

`tools/build.ps1` のビルドログは `generated/logs/build/` に出力し、前回分を日時付きで保管します。検証コマンドの標準出力・標準エラーを保存する場合は `generated/logs/verification/` を使います。Live AI 検証のモックサーバーのエラーログもこの場所に出力され、検証結果と同じ保存設定が適用されます。ゲームの通常診断は従来どおりデバッガー出力です。エラーの管理対象は `Dumps/` のゲーム生成ダンプ・DREDログと、`generated/debug_ai/` の通信ログです。DebugAIのフレーム・イベント・異常ログは約5 MBごとに切り替わり、プレイヤー録画のManifestやリプレイの本体は保持します。

通常・エラー・DebugAIログと検証結果はゲーム起動時、実行が続く場合は10分ごと、`tools/build.ps1` によるビルド成功後に整理します。キャッシュは従来の初回利用・書き込み量に応じた処理を使い、保存設定を読み直します。画面の集計はウィンドウを開くとき、更新・設定保存・クリーンアップ操作をしたときに行います。

**Preview cleanup** で対象を確認し、**Clean up previewed files** から実行できます。対象はプレビューした生成ファイルです。削除時に保護指定、ファイルの更新、Windowsによる使用中のロックを再確認します。実行中の検証には共通のロックがあり、その間は検証結果を整理しません。

保存しておくファイルには隣に `ファイル名.keep` を置きます。フォルダー全体を保存する場合は中に `.keep` を置きます。Live AI検証と比較ツールでは `-KeepResults` が保存指定です。明示的な保存先にエクスポートした成果物や管理対象外の過去資料も保持できます。

新しい自動検証の単独レポートは `generated/verification/` に `名前.result.txt`、`名前.result.json`、`名前.result.csv`、`名前.result.html` または `名前.result.png` として出力すると管理対象になります。その他は各生成元の既知の出力先と名前を照合します。ソース、リソース、設定、外部ライブラリ、名前から確定できないファイルは対象外です。

## 別の PC に残っている旧ログの整理

Git Pull 後に Debug または Development をビルドし、Storage Manager の **Legacy build / verification logs** を開きます。**Preview cleanup** で対象を確認し、**Clean up previewed files** から削除します。Git for Windows の `git.exe` は `PATH` から実行できる必要があります。

対象は24時間以上更新されていない、既知の名前の旧ログです。プロジェクト直下のログと、`generated/` 直下にある既知の空のビルドログを対象にします。Git で無視されている未追跡ファイルだけを候補にし、削除時に Git の状態を再確認します。`.keep` で保存指定したログ、使用中のログ、プレビュー後に更新されたログは保持します。旧ログの整理は手動操作で実行します。

PowerShell から実行する場合は、`CG2_Setup.sln` のあるディレクトリで次のようにプレビューできます。

```powershell
$game = '..\generated\outputs\Debug\CG2_Setup.exe'
& $game --storage-legacy-logs-preview | Out-Host
```

`& $game --storage-legacy-logs-cleanup | Out-Host` を実行すると、その時点の候補を確認して削除します。画面で確認したプレビューの候補に限定して削除する場合は、Storage Manager の確認画面から実行してください。
