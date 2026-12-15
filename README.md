# FPS Foundation

面ベースの可変部位・Shared HPの制作手順は [Enemy Face Parts](docs/enemy-face-parts.md) を参照してください。

旧2.5Dバトルゲームを参照解除し、新しいFPS制作のための最小シーンへ整理した状態です。

- 一人称カメラ（WASD移動・マウス視点）
- Transformを持つPlayer（仮Cubeは一人称では非表示）
- ResourcesのBossモデルを使った静止Enemy 1体
- 地面とライト

左クリック1回につき1発のHitscan射撃を実装しています。Bossを6部位のAABBで判定し、命中部位名を表示します。各部位に独立HPを持ち、1発25ダメージを適用します。Debugでは判定枠がダメージ段階別の色になります（モデル表面の部位着色は未対応）。敵AI・切断は未実装です。
描画、Object3d、Model、Animation、Input、Collision、Sound、Particle、Sprite、ImGui、SceneManager等のエンジン機能は保持しています。

## ビルド

Visual Studioで `CG2_Setup.sln` を開き、x64のDebugまたはReleaseをビルドしてください。
v143 C++ツールセットとWindows SDKが必要です。
スタートアッププロジェクトは `CG2_Setup` です。

PowerShellでは `./tools/build.ps1 -Configuration Debug` も利用できます。
実行ファイルは一階層上の `generated/outputs/Debug/CG2_Setup.exe` に出力されます。
試遊用のホテル（Stage 1／内部名 Stage03）を直接起動する場合は、Release x64のビルド後、`CG2_Setup.sln` のあるフォルダーで PowerShell から `..\generated\outputs\Release\CG2_Setup.exe --hotel` を実行してください。
以前の作業で残ったログは、更新後に Storage Manager で確認して整理できます。[旧ログの整理手順](docs/storage-manager.md#別の-pc-に残っている旧ログの整理)

## 整理内容

旧コードは `archive/legacy-2.5d` に退避しており、ビルド・起動経路から外しています。
退避ファイル一覧は `archive/legacy-2.5d/files.txt`、詳細は `docs/FPS_FOUNDATION.md` を参照してください。
Resourcesは削除していません。

## FPS操作と射撃

TAB で共通設定を開閉し、マウス感度を調整できます。設定中はゲームが一時停止し、感度は次回起動時にも引き継がれます。

WASDで移動、マウスで視点操作、ESCで操作を解除します。

- 近くのアイテムに照準を合わせて **E** で拾います。ステージの配置品は一度だけ取得でき、同じ枠の銃を交換したときだけ古い銃が床に落ちます。
- **ホイールまたはキーボードの↑／↓** で MAIN（メイン）・SUB（サブ）・ITEM（投擲物）を切り替えます。空き枠は飛ばし、右下の色付き行が現在の装備です。
- **左クリック** で選択中の銃を撃つか、投擲物を1個投げます。Gでの投擲は廃止しました。投げ切ると所持中の銃に戻ります。**R** は銃のリロードです。

Scene画像（Releaseはゲーム画面）をクリックすると復帰します。この復帰クリックでは発射しません。
Shot Count / Hit CountはウィンドウタイトルとDebugのFPS Controlsに表示します。
現在の部位判定と制約は docs/FPS_ENEMY_PARTS.md、射撃の基礎は docs/FPS_SHOOTING.md を参照してください。

Bossの構造調査と分割Assetの受け入れ条件は [BOSS_PART_VISUALS.md](docs/BOSS_PART_VISUALS.md) を参照してください。
