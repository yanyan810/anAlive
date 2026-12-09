# SR1 02 コーディング基礎の調査・改修

## 残存5課題の追加改修（2026-12-09）

今回の起点は `1a70e7c`。開始時に Git の作業ツリーに未コミット差分はなかった。前回の記録は下段に掲載する。自作C++は `Engine/`、`Game/`、`main.cpp` の296ファイルを横断した。データと描画の互換性は既存のJSON、HLSL、Blender出力、DLL ABI、DebugAIプロトコルに沿って確認した。ゲームの調整値は従来どおり。

| 課題 | 今回の修正件数 | 確認できた残存 | 最終判定 |
| --- | ---: | --- | --- |
| [02_01 データドリブン](02_01_DATA_DRIVEN.md) | 13表 | 少なくとも5箇所。Viewer の状態名・ヘルプ、ストレージのグループ名・パス | 一部対応済み |
| [02_03 関数化](02_03_FUNCTIONS.md) | 7組 | 少なくとも5組。Viewer の JSON 入出力・時刻・パス、詳細・簡易エンティティ出力 | 一部対応済み |
| [02_04 引数のconst参照](02_04_CONST_REFERENCE.md) | 11引数 | 総数未確定。テンプレートと構成別実装の全型照合が残る | 一部対応済み |
| [02_06 マジックナンバー撲滅](02_06_MAGIC_NUMBERS.md) | 44件 | 少なくとも6件。死亡・探索・ワイヤ描画・粒子／エフェクト・Viewer のしきい値や設定 | 一部対応済み |
| [02_08 命名規則](02_08_NAMING_RULES.md) | 39宣言 | 少なくとも6件。DirectXCommon、WinApp、Storage の旧識別子など | 一部対応済み |

前回対応済みの02_02、02_05、02_07、02_09は今回の課題修正範囲外。既存の外部データ読込、RAII、`YanEngine` 名前空間、警告設定を使った。各課題資料に改修前後のコード、集計単位、例外、残存箇所を記録した。

### 自作C++の追加調査

- 数値トークン17,823件、単純な `case … return …` 76件、型付きの値渡し候補2,024件・型表記114種類を機械抽出した。候補数には正当な値、宣言と定義、型が共通の別の引数を含む。[数値](../../generated/logs/verification/sr1-followup-literals.tsv) · [戻り値分岐](../../generated/logs/verification/sr1-followup-return-cases.txt) · [引数](../../generated/logs/verification/sr1-followup-by-value.tsv)
- MSVC x64で29型を実測した。Clang解析はMSBuildのDebug x64構成から本体、DebugAIViewer、診断DLLの115翻訳単位を取得し、115件すべて解析を完了した。自作のゲーム・エンジン内で命名の候補208件、マジックナンバーの候補3,647件を抽出した。読み取り専用値渡しのClang指摘2件はいずれも既存のテスト補助で検出した。結果には静的解析規則と課題判定の違いがある。例えば数式の係数と外部契約の値も数値候補に含まれる。[値のサイズ](../../generated/logs/verification/sr1-followup-x64-sizes.txt) · [翻訳単位の解析結果](../../generated/logs/verification/sr1-followup-tidy-Debug-complete.tsv) · [指摘一覧](../../generated/logs/verification/sr1-followup-tidy-findings.tsv)

### 今回のビルドと検証

初回のDebugリビルドでは前回と同じ DirectXTex の C1902 が発生した。VS2022、v143、x64で、前回と同じローカル MSBuild インポートを使い、DirectXTex と DebugAIViewer のデバッグ情報形式を `/Z7` にした。コンパイラおよびリンカの警告設定は各プロジェクトの既存値を適用した。最終Debugは先行する実行検証と出力を競合させないため `generated/outputs/SR1-Followup-Debug` にビルドした。[初回ログ](../../generated/logs/build/sr1-followup-Debug.log) · [ローカルインポート](../../generated/tmp/sr1-followup/pdb.targets)

| 構成 | 結果 | コンパイラ警告 | リンカ警告 | MSBuild警告 | ログ |
| --- | --- | ---: | ---: | ---: | --- |
| Debug x64 | ソリューション Rebuild 成功 | 0 | 0 | 0 | [Debug](../../generated/logs/build/sr1-followup-verified-Debug.log) |
| Release x64 | ソリューション Rebuild 成功 | 0 | 0 | 0 | [Release](../../generated/logs/build/sr1-followup-verified-Release.log) |
| Development x64 | ソリューション Rebuild 成功 | 0 | 0 | 0 | [Development](../../generated/logs/build/sr1-followup-final-Development.log) |
| EnemyAIDiagnostics Debug x64 | DLL個別 Rebuild 成功 | 0 | 0 | 0 | [診断DLL](../../generated/logs/build/sr1-followup-final-Diagnostics.log) |

- 独立C++テスト24本が通過した。Blender 5.2.2の9ラッパー（Python検証11件）も通過した。Blenderカメラ検証の初回は並行した独立テストとの中間オブジェクト出力の競合で失敗し、単独再実行でBlender側とC++比較の両方を確認した。[独立C++](../../generated/logs/verification/sr1-followup-Cpp-Debug.tsv) · [Blender最終結果](../../generated/logs/verification/sr1-followup-Blender-final.tsv) · [Blender初回](../../generated/logs/verification/sr1-followup-Blender-Debug.tsv) · [カメラ再試行](../../generated/logs/verification/sr1-followup-Blender-Debug-test-blender-camera-retry.txt)
- Debug実行テストのラッパー17本は15本成功、既知の失敗2本。アセットロード、カメラ、布、敵AI、F7エディター、プール、通常ゲームオーバーとRestart、現行ホテルの戦闘・階段、ローカル模擬HTTPとDebugAIViewerの名前付きパイプ、画面遷移、タイトル、Stage04脱出、リロードを確認した。[Debug実行一覧](../../generated/logs/verification/sr1-followup-Runtime-Debug.tsv)
- 最終Debugで敵AIテストシーンと通常ゲームオーバーのD3D12テストを再実行し、引数なしの起動が10秒間稼働することを確認した。最終ReleaseとDevelopmentでも画面遷移のD3D12テストが通過した。Developmentの追加確認では投擲物、銃口照明、画面遷移確認ツール、ストレージ管理が成功した。[最終Debug](../../generated/logs/verification/sr1-followup-debug-final-smoke.tsv) · [通常ゲームオーバー詳細](../../generated/logs/verification/sr1-followup-debug-final-test-gameover-runtime.txt) · [Release](../../generated/logs/verification/sr1-followup-Runtime-Release.tsv) · [Development](../../generated/logs/verification/sr1-followup-Runtime-Development.tsv) · [追加実行](../../generated/logs/verification/sr1-followup-runtime-extra.txt)
- 再実行した範囲で前回の記録と比較し、新たなゲーム実行テストの失敗はなかった。通常起動は非表示スモーク。カメラの実キー操作やF7の物理キーボード・マウス操作と、全ステージの手動通しプレイは未確認。

### 既知の4件

| 検証 | 今回の扱い |
| --- | --- |
| 旧ホテルの通しテスト | 敵0体・旧スポーン数の前提で前回失敗。ユーザーの通常プレイ確認では問題なし。今回も `Hotel placeholder enemies` で失敗。現行ホテルの戦闘・階段とStage04は成功。 |
| Stage03 の旧敵AI | 同一スポーンIDの敵3体を要求する戸口検査で前回失敗。ユーザーの通常プレイ確認では問題なし。今回も Stage01・Stage02 は通過し、Stage03 は同じ戸口条件で失敗。 |
| ステージ照明 | Lambert の指定ピクセルが完全な黒にならず前回失敗。描画・照明設定を今回も使用した。今回も同じLambert判定で失敗。 |
| タイトルのゲームオーバーデモ | 3秒以内の死亡条件で前回失敗。利用予定がないとの指定に従い、今回の追加検証は対象外。既存テストは保持。通常ゲームオーバーは別途検証。 |

Stage03の配布JSONとBlenderの既存スポーン構成の不一致は前回資料に記録した別件として扱った。

## 前回の記録（起点 dfd787d）

対象は anAlive の `RSの課題`、起点は `dfd787d`。開始時の作業ツリーはクリーンだった。現行のゲームと自作エンジン、連携する編集中のデータ・ツール、組み込みテストを確認した。学校資料 9 件と GE3 の unique_ptr 資料は本文を確認した。CG2 の警告に関する参照教材は本文を確認できなかった。

## 課題別の判定

| 課題 | 改修前 | 改修後 | 根拠 |
| --- | --- | --- | --- |
| [02_01 データドリブン](02_01_DATA_DRIVEN.md) | 一部対応済み | 一部対応済み | ゲームデータ・照明・ブレンドの値分岐を表へ。デバッグ表示を含む全分岐の整理は未完了 |
| [02_02 外部ファイル化](02_02_EXTERNAL_DATA.md) | 一部対応済み | 対応済み | Blender JSON と外部出現条件に加え、照準を外部化。再出力時は既存の投擲物設定を引き継ぐ |
| [02_03 関数化](02_03_FUNCTIONS.md) | 一部対応済み | 一部対応済み | 描画パイプラインと動画音声を共通化。すべての重複のレビューは未完了 |
| [02_04 const 参照](02_04_CONST_REFERENCE.md) | 一部対応済み | 一部対応済み | 主要な数学型、文字列・ビュー、任意値を見直した。全型のサイズ照合は未完了 |
| [02_05 new/delete 禁止](02_05_MEMORY_MANAGEMENT.md) | 一部対応済み | 対応済み | 自作 C++ の直接確保・解放を静的な値、RAII、既存の所有権型に置き換えた |
| [02_06 マジックナンバー](02_06_MAGIC_NUMBERS.md) | 一部対応済み | 一部対応済み | カメラ・時間表示・音声・キャッシュ・照準を改修。全演出とデバッグ UI の数値の確認は未完了 |
| [02_07 エンジン namespace](02_07_ENGINE_NAMESPACE.md) | 未対応 | 対応済み | `YanEngine` を導入し、ゲーム・テスト・Windows エントリの境界を修正 |
| [02_08 命名規則](02_08_NAMING_RULES.md) | 一部対応済み | 一部対応済み | [命名規則](../CODING_STYLE.md) と不統一の修正。すべての旧識別子の改名は未実施 |
| [02_09 警告ゼロ](02_09_ZERO_WARNINGS.md) | 一部対応済み | 対応済み | 3 構成のソリューション再ビルドでコンパイラ・リンカ警告 0 件 |

## 確認範囲と主な変更

- `Engine/` の数学、コア、入力、レンダー、レベル、アセット、DebugAI とその Viewer を `YanEngine` に移した。`Game/`、`main.cpp`、`tests/` の型参照、前方宣言、継承、テストの friend 宣言を追従させた。
- `Engine/3D/MeshPipeline.h` でメッシュのルートシグネチャとブレンド係数を集約した。`Object3dCommon`、`PrimitiveCommon` と `SkinningCommon` に適用し、描画の種類ごとに必要なシェーダーと深度の方針を維持した。
- `TextureManager`、`ModelManager`、`VideoPlayerMF`、WinHTTP の所有権を見直し、動画の音声バッファと通信データの寿命を管理した。
- 武器と敵の種類、敵の部位、照明プリセットを表にした。`resources/Data/crosshair.json` に照準の既定値を置いた。
- F7 で選んだカメラ列の Blender 定義を元の位置へ復元する。Blender 再出力では、既に保存されている `throwables` ブロックを引き継ぐ。`playerVisual` の引き継ぎも継続する。既存のレベル素材と定義データはユーザー作成分を含め保持した。
- 本体・Viewer・診断 DLL のプロジェクト設定と、命名規則・各課題の記録を追加または更新した。

## ビルド

改修前の Debug リビルドの初回試行では DirectXTex のコンパイラ PDB 生成で C1902 が発生した。以降、この PC の Visual Studio 18 と v143 の組み合わせでは、DirectXTex と DebugAIViewer を `/Z7` でコンパイルするローカル MSBuild インポートを使用した。Development の本体も同じ C1902 が出たため、プロジェクトのデバッグ情報形式を Debug と同じ /Z7 に設定した。警告レベルと警告のエラー化は各プロジェクトの設定を使用した。

| 対象 | MSBuild | コンパイラ警告 | リンカ警告 | エラー | ログ |
| --- | --- | ---: | ---: | ---: | --- |
| Debug x64 | Rebuild 成功 | 0 | 0 | 0 | [Debug](../../generated/logs/build/sr1-isolated-Debug.log) |
| Release x64 | Rebuild 成功 | 0 | 0 | 0 | [Release](../../generated/logs/build/sr1-final-f7-Release.log) |
| Development x64 | Rebuild 成功 | 0 | 0 | 0 | [Development](../../generated/logs/build/sr1-final-f7-Development.log) |
| EnemyAIDiagnostics Debug x64 | 個別 Rebuild 成功 | 0 | 0 | 0 | [診断 DLL](../../generated/logs/build/sr1-diagnostics-Debug.log) |

ソリューションでは EnemyAIDiagnostics の自動ビルドが選択されていないため、同 DLL は個別に確認した。旧指定の /ignore:4049 を外し、三構成とも LNK4049 を含むリンカ警告が出ないことを確認した。

作業途中のログには初回環境エラー、名前空間移行時の C++ エラー、構成別のプリプロセッサ境界を修正する前の試行も含まれる。Debug の途中のリビルドでは実行テストがファイルを使用中で、MSBuild のクリーン処理に警告が 1 件出た。テストの終了後に単独でやり直し、上表には最後の完全リビルドを集計した。改修前コミットの Debug は、別の場所で同じ PDB 回避設定を使うと完全リビルドに成功した。[改修前の対照ビルド](../../generated/logs/build/sr1-head-control-Debug.log)

## 自動テストとゲーム実行

### C++ 独立テストと Blender

- C++ 独立テスト 24 本が成功。FPS 操作、射撃・弾・武器編集、ステージとクリア進行、カメラ、レイ、複合コライダー、敵のタイプ・部位・出現・視覚・記憶・探索・アニメーション、プレイヤー外見、Showroom、布、デバッグツール、ホテル経路を確認した。[一覧](../../generated/logs/verification/sr1-cpp-checked.txt)
- Blender の検証 11 件が成功。基本出力、アドオンの登録、既存と独立の出現条件、出現構成、カメラ、複合コライダー、プレイヤー外見、敵の部位、Showroom、タイトルを確認した。[基本検証](../../generated/logs/verification/sr1-blender-checked.txt) · [追加検証と再試行](../../generated/logs/verification/sr1-blender-extended.txt)
- アドオン登録、旧スポーンのテスト、Player Visual の書式、Stage01 の武器取得の既存テストを、現在の入力データと実装に合わせた。Player Visual のバイト保存テストは書き換え対象外を引き続き完全一致で検証する。
- ソース検査では自作 C++ の直接の new/delete が 0 件、照準 JSON の 7 値が改修前と一致することを確認した。[検査結果](../../generated/logs/verification/sr1-source-audit.txt)

### 実行ファイルと D3D12 テスト

- Debug では引数なしの起動から 10 秒間プロセスが稼働した。非表示起動のため、通常起動時のウィンドウ表示はこの検査では判定していない。
- タイトルからの開始、Stage01 のカメラと入力、射撃・リロード・武器の交換、敵プール・部位破壊と敵編集、ゲームオーバーと Restart、投擲物、アセットロードが成功した。画面遷移ではステージクリアから結果画面とタイトル復帰も確認した。[Debug 実行一覧](../../generated/logs/verification/sr1-runtime-Debug.txt) · [画面遷移結果](../../generated/logs/verification/sr1-runtime-screen-transition.txt) · [タイトルの GPU 出力](../../generated/title-tests/title.png)

- Release と Development でも、同じ D3D12 画面遷移テストを実行して成功した。[Release](../../generated/logs/verification/sr1-runtime-Release.txt) · [Development](../../generated/logs/verification/sr1-runtime-Development.txt)
- 現行ホテルの統合テストでは、敵の追跡、シャッター連動の出現、実際の武器の取得・交換と弾数、Restart、GPU 描画が成功した。Stage04 の転送、ゴール、脱出演出、結果と Restart の D3D12 テストも成功した。[ホテルと Stage04](../../generated/logs/verification/sr1-after-f7-runtime.txt)

### 改修前との比較

実行テストの初回の失敗 5 件は、改修前コミット `dfd787d` を別の場所でリビルドし、同一の作業ディレクトリ・レベル素材を使った実行で同じメッセージを再現した。[改修前の実行結果](../../generated/logs/verification/sr1-baseline-runtime.txt)

| 検証 | 改修前と初回改修後の結果 |
| --- | --- |
| 旧ホテルの通しテスト | 敵 0 体・スポーン 6 点の前提で失敗。現在のレベル JSON には 16 点の設定がある |
| Stage03 の敵 AI の旧シナリオ | 同一スポーン ID の敵 3 体を要求する戸口の検査で失敗。現行のホテル統合テストは成功 |
| ステージ照明 | Lambert の検証で指定ピクセルが完全な黒にならず失敗 |
| タイトルのゲームオーバーデモ | 3 秒以内の死亡を要求する段階で失敗。通常ゲームのゲームオーバーと Restart は成功 |
| F7 エディター | 上書きファイルの撤回でカメラ列の順序が変わり失敗。選択した定義を元の位置で戻すよう修正し、保存・再読込・撤回の検証が通過した |

修正後の F7 実行テストは全項目に成功した。ゲーム開始が参照する `start` 列を対応する保存データと照合し、Player Visual、未保存配置のテストプレイ、カメラと配置の保存・読み込みも確認した。[F7 の最終テスト](../../generated/logs/verification/sr1-submitted-f7.txt)

## 残存課題と未確認事項

- 02_01、02_03、02_04、02_06、02_08 はコード全体の残存箇所まで対応済みとは判定していない。各課題の残存項目を参照。
- 既存 Stage03 の配布 JSON では独立した StageStart と Manual の波を使う。既存の .blend を出力した結果とスポーン ID・モードが一致しないため、二つを自動同期していない。[スポーン比較](../../generated/logs/verification/sr1-spawn-diff.txt)
- 手動の全ステージ通し操作、全動画の長時間再生・全音声切り替えは実施していない。Blender 5.0.1 では、一部の .blend が新しいバイナリ形式で保存された旨の読み込み警告が出た。元の .blend を上書きせず、生成先を分けて出力を検証した。

- 旧ホテル、Stage03 の旧敵 AI シナリオ、Lambert の対照、タイトルのデモの失敗は改修前から再現する。配布のレベル JSON、照明、デモの制限時間やゲームバランスを変更せず、上表に記録した。

## 変更ファイル

<details>
<summary>変更ファイル一覧</summary>

A は追加、M は変更、D は旧ファイル名の終了を示す。ImGuiManager の移行は D と A の組で表示している。

```text
M  CG2_Setup.vcxproj
M  CG2_Setup.vcxproj.filters
A  docs/coding_basics/00_SUMMARY.md
A  docs/coding_basics/02_01_DATA_DRIVEN.md
A  docs/coding_basics/02_02_EXTERNAL_DATA.md
A  docs/coding_basics/02_03_FUNCTIONS.md
A  docs/coding_basics/02_04_CONST_REFERENCE.md
A  docs/coding_basics/02_05_MEMORY_MANAGEMENT.md
A  docs/coding_basics/02_06_MAGIC_NUMBERS.md
A  docs/coding_basics/02_07_ENGINE_NAMESPACE.md
A  docs/coding_basics/02_08_NAMING_RULES.md
A  docs/coding_basics/02_09_ZERO_WARNINGS.md
A  docs/CODING_STYLE.md
M  Engine/2D/Sprite.cpp
M  Engine/2D/Sprite.h
M  Engine/2D/SpriteCommon.cpp
M  Engine/2D/SpriteCommon.h
M  Engine/2D/TextureManager.cpp
M  Engine/2D/TextureManager.h
M  Engine/3D/Animation.h
M  Engine/3D/AnimationEvaluate.h
M  Engine/3D/Animator.cpp
M  Engine/3D/Animator.h
M  Engine/3D/GeometryGenerator.cpp
M  Engine/3D/GeometryGenerator.h
M  Engine/3D/LightingParam.h
M  Engine/3D/LocalLight.h
A  Engine/3D/MeshPipeline.h
M  Engine/3D/Model.cpp
M  Engine/3D/Model.h
M  Engine/3D/ModelCache.h
M  Engine/3D/ModelCommon.cpp
M  Engine/3D/ModelCommon.h
M  Engine/3D/ModelManager.cpp
M  Engine/3D/ModelManager.h
M  Engine/3D/Object3d.cpp
M  Engine/3D/Object3d.h
M  Engine/3D/Object3dCommon.cpp
M  Engine/3D/Object3dCommon.h
M  Engine/3D/Object3dLight.cpp
M  Engine/3D/Object3dLight.h
M  Engine/3D/PrimitiveCommon.cpp
M  Engine/3D/PrimitiveCommon.h
M  Engine/3D/RingMesh.cpp
M  Engine/3D/RingMesh.h
M  Engine/3D/Skeleton.cpp
M  Engine/3D/Skeleton.h
M  Engine/3D/SkinnedModel.cpp
M  Engine/3D/SkinnedModel.h
M  Engine/3D/SkinningCommon.cpp
M  Engine/3D/SkinningCommon.h
M  Engine/3D/SkinningTypes.h
M  Engine/3D/Skybox.cpp
M  Engine/3D/Skybox.h
M  Engine/3D/SkyboxCommon.cpp
M  Engine/3D/SkyboxCommon.h
M  Engine/3D/VideoPlayerMF.cpp
M  Engine/3D/VideoPlayerMF.h
M  Engine/Audio/AudioSystem.cpp
M  Engine/Audio/AudioSystem.h
M  Engine/Camera/Camera.cpp
M  Engine/Camera/Camera.h
M  Engine/Camera/DebugCamera.cpp
M  Engine/Camera/DebugCamera.h
M  Engine/Core/CrashHandler.cpp
M  Engine/Core/CrashHandler.h
M  Engine/Core/D3DResourceLeakChecker.cpp
M  Engine/Core/D3DResourceLeakChecker.h
M  Engine/Core/DirectXCommon.cpp
M  Engine/Core/DirectXCommon.h
M  Engine/Core/FadeManager.cpp
M  Engine/Core/FadeManager.h
M  Engine/Core/GameApp.cpp
M  Engine/Core/GameApp.h
D  Engine/Core/ImGuiManagaer.cpp
D  Engine/Core/ImGuiManagaer.h
A  Engine/Core/ImGuiManager.cpp
A  Engine/Core/ImGuiManager.h
M  Engine/Core/IScene.h
M  Engine/Core/SceneManager.cpp
M  Engine/Core/SceneManager.h
M  Engine/Core/SrvManager.cpp
M  Engine/Core/SrvManager.h
M  Engine/Core/WinApp.cpp
M  Engine/Core/WinApp.h
M  Engine/DebugAI/ApiDebugBot.cpp
M  Engine/DebugAI/ApiDebugBot.h
M  Engine/DebugAI/BasicCombatDebugBot.cpp
M  Engine/DebugAI/BasicCombatDebugBot.h
M  Engine/DebugAI/DebugAI.h
M  Engine/DebugAI/DebugAIConfig.h
M  Engine/DebugAI/DebugAIManager.cpp
M  Engine/DebugAI/DebugAIManager.h
M  Engine/DebugAI/DebugAnomalyDetector.cpp
M  Engine/DebugAI/DebugAnomalyDetector.h
M  Engine/DebugAI/DebugGenericActionReplay.cpp
M  Engine/DebugAI/DebugGenericActionReplay.h
M  Engine/DebugAI/DebugInputReplay.cpp
M  Engine/DebugAI/DebugInputReplay.h
M  Engine/DebugAI/DebugJson.cpp
M  Engine/DebugAI/DebugJson.h
M  Engine/DebugAI/DebugLogger.cpp
M  Engine/DebugAI/DebugLogger.h
M  Engine/DebugAI/DebugObservationEventRecorder.cpp
M  Engine/DebugAI/DebugObservationEventRecorder.h
M  Engine/DebugAI/DebugReplayPlayer.cpp
M  Engine/DebugAI/DebugReplayPlayer.h
M  Engine/DebugAI/DebugReplayRecorder.cpp
M  Engine/DebugAI/DebugReplayRecorder.h
M  Engine/DebugAI/DebugTypes.h
M  Engine/DebugAI/GeminiDebugActionProvider.cpp
M  Engine/DebugAI/GeminiDebugActionProvider.h
M  Engine/DebugAI/IDebugBot.h
M  Engine/DebugAI/IGameDebugAdapter.h
M  Engine/DebugAI/ImGui/DebugAIImGuiPanel.cpp
M  Engine/DebugAI/ImGui/DebugAIImGuiPanel.h
M  Engine/DebugAI/OpenAIDebugActionProvider.cpp
M  Engine/DebugAI/OpenAIDebugActionProvider.h
M  Engine/DebugAI/ProjectScanPaths.h
M  Engine/DebugAI/Protocol/DebugGenericTypes.h
M  Engine/DebugAI/Protocol/DebugProtocol.cpp
M  Engine/DebugAI/Protocol/DebugProtocol.h
M  Engine/DebugAI/Protocol/IGenericDebugActionProvider.h
M  Engine/DebugAI/Protocol/IGenericGameDebugAdapter.h
M  Engine/DebugAI/RandomDebugBot.cpp
M  Engine/DebugAI/RandomDebugBot.h
M  Engine/DebugAI/Tools/DebugAIViewer/AdapterDiagnostics.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/AdapterDiagnostics.h
M  Engine/DebugAI/Tools/DebugAIViewer/CoverageTracker.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/CoverageTracker.h
M  Engine/DebugAI/Tools/DebugAIViewer/DebugAIViewer.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/DebugAIViewer.vcxproj
M  Engine/DebugAI/Tools/DebugAIViewer/ExternalGenericAIProvider.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/ExternalGenericAIProvider.h
M  Engine/DebugAI/Tools/DebugAIViewer/GameWindowCapture.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/GameWindowCapture.h
M  Engine/DebugAI/Tools/DebugAIViewer/ScenarioRunner.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/ScenarioRunner.h
M  Engine/DebugAI/Tools/DebugAIViewer/TestReportGenerator.cpp
M  Engine/DebugAI/Tools/DebugAIViewer/TestReportGenerator.h
M  Engine/DebugAI/Transport/IDebugAITransport.h
M  Engine/DebugAI/Transport/NamedPipeDebugAITransport.cpp
M  Engine/DebugAI/Transport/NamedPipeDebugAITransport.h
M  Engine/Effect/EffectManager.cpp
M  Engine/Effect/EffectManager.h
M  Engine/Input/Input.cpp
M  Engine/Input/Input.h
M  Engine/Level/LevelLoader.cpp
M  Engine/Level/LevelLoader.h
M  Engine/math/AABB.h
M  Engine/math/MathStruct.h
M  Engine/math/Matrix4x4.cpp
M  Engine/math/Matrix4x4.h
M  Engine/math/Mesh.h
M  Engine/math/Quaternion.h
M  Engine/math/Raycast.h
M  Engine/math/Vector.h
M  Engine/math/Vector3.cpp
M  Engine/math/Vector3.h
M  Engine/Particle/Particle.cpp
M  Engine/Particle/Particle.h
M  Engine/Particle/ParticleCommon.cpp
M  Engine/Particle/ParticleCommon.h
M  Engine/Particle/ParticleManager.cpp
M  Engine/Particle/ParticleManager.h
M  Engine/Physics/ClothComponent.cpp
M  Engine/Physics/ClothComponent.h
M  Engine/Physics/ClothSolver.cpp
M  Engine/Physics/ClothSolver.h
M  Engine/Render/DeathPostEffect.h
M  Engine/Render/DirectionalShadowMap.h
M  Engine/Render/OffscreenPass.cpp
M  Engine/Render/OffscreenPass.h
M  Engine/Render/RenderManager.cpp
M  Engine/Render/RenderManager.h
M  Engine/Render/ViewPostEffects.h
M  Engine/Utility/AssetCache.cpp
M  Engine/Utility/AssetCache.h
M  Engine/Utility/AssetLoadProfile.h
M  Engine/Utility/AssetPreparation.h
M  Engine/Utility/Logger.cpp
M  Engine/Utility/Logger.h
M  Engine/Utility/StorageLease.h
M  Engine/Utility/StorageManager.cpp
M  Engine/Utility/StorageManager.h
M  Engine/Utility/StoragePanel.cpp
M  Engine/Utility/StoragePanel.h
M  Engine/Utility/StringUtility.cpp
M  Engine/Utility/StringUtility.h
M  Game/Bullet.cpp
M  Game/Bullet.h
M  Game/BulletManager.cpp
M  Game/BulletManager.h
M  Game/CameraSequence.h
M  Game/enemy/DetachedEnemyPart.h
M  Game/enemy/Enemy.cpp
M  Game/enemy/Enemy.h
M  Game/enemy/EnemyAI.h
M  Game/enemy/EnemyAIStates.inl
M  Game/enemy/EnemyAsset.h
M  Game/enemy/EnemyDefinition.h
M  Game/enemy/EnemyEditor.cpp
M  Game/enemy/EnemyEditor.h
M  Game/enemy/EnemyExplosion.h
M  Game/enemy/EnemyModelSource.cpp
M  Game/enemy/EnemyModelSource.h
M  Game/enemy/EnemyModelSurface.h
M  Game/enemy/EnemyNavigation.h
M  Game/enemy/EnemyObservationMemory.h
M  Game/enemy/EnemyParts.h
M  Game/enemy/EnemyPlacements.h
M  Game/enemy/EnemyPool.h
M  Game/enemy/EnemyProceduralAnimation.h
M  Game/enemy/EnemyProjectile.h
M  Game/enemy/EnemySpawnDebug.h
M  Game/enemy/EnemySpawnSystem.cpp
M  Game/enemy/EnemySpawnSystem.h
M  Game/FirstPersonArmModel.cpp
M  Game/FirstPersonArmModel.h
M  Game/FirstPersonCamera.h
M  Game/GameHUD.cpp
M  Game/GameHUD.h
M  Game/GameOverMenuInput.h
M  Game/GameOverOverlay.h
M  Game/GameOverSequence.cpp
M  Game/GameOverSequence.h
M  Game/GameOverVisionOverlay.h
M  Game/HotelEscape.h
M  Game/LiveDevelopment/EnemyAIDiagnostics.vcxproj
M  Game/LiveDevelopment/LiveAiClient.cpp
M  Game/LiveDevelopment/LiveAiClient.h
M  Game/LiveDevelopment/LiveEnemyDiagnostics.cpp
M  Game/LiveDevelopment/LiveLua.cpp
M  Game/LiveDevelopment/LiveLua.h
M  Game/LiveDevelopment/ProjectResearch.cpp
M  Game/LiveDevelopment/ProjectResearch.h
M  Game/LiveDevelopment/ProjectResearchEvidence.cpp
M  Game/LiveDevelopment/ProjectSourceReader.cpp
M  Game/PickupAim.h
M  Game/player/FPSMotion.h
M  Game/player/Player.cpp
M  Game/player/Player.h
M  Game/scene/Debug/DebugAITestScene.cpp
M  Game/scene/Debug/DebugAITestScene.h
M  Game/scene/Debug/DebugScene.cpp
M  Game/scene/Debug/DebugScene.h
M  Game/scene/Debug/EnemyAITestAiChat.cpp
M  Game/scene/Debug/EnemyAITestLiveDevelopment.cpp
M  Game/scene/Debug/EnemyAITestScene.cpp
M  Game/scene/Debug/EnemyAITestScene.h
M  Game/scene/Debug/EnemyPlacementEditorScene.Camera.cpp
M  Game/scene/Debug/EnemyPlacementEditorScene.cpp
M  Game/scene/Debug/EnemyPlacementEditorScene.h
M  Game/scene/Debug/EnemyPlacementEditorScene.Path.cpp
M  Game/scene/Debug/EnemyPlacementEditorScene.Placement.cpp
M  Game/scene/Debug/EnemyPlacementMetadata.h
M  Game/scene/Flow/GameOverScene.cpp
M  Game/scene/Flow/GameOverScene.h
M  Game/scene/Flow/TitleScene.cpp
M  Game/scene/Flow/TitleScene.Demo.cpp
M  Game/scene/Flow/TitleScene.h
M  Game/scene/Main/ClothShowroomScene.cpp
M  Game/scene/Main/ClothShowroomScene.h
M  Game/scene/Main/GameScene.cpp
M  Game/scene/Main/GameScene.h
M  Game/scene/Main/GameScene.HotelEscape.cpp
M  Game/scene/Main/GameScene.Lighting.cpp
M  Game/scene/Main/GameScene.Muzzle.cpp
M  Game/scene/Main/GameScene.WeaponEffects.cpp
M  Game/scene/Test/CGTestScene.cpp
M  Game/scene/Test/CGTestScene.h
M  Game/StageClearOverlay.h
M  Game/StageDoor.h
M  Game/StageLighting.h
M  Game/StageLoader.h
M  Game/StageProgress.cpp
M  Game/StageProgress.h
M  Game/StageProjectile.h
M  Game/StageShutter.h
M  Game/StageWorld.h
M  Game/StartPlayerVisual.h
M  Game/TemporarySceneTransitionCheck.h
M  Game/ThrowableSystem.cpp
M  Game/ThrowableSystem.h
M  Game/TitleLighting.h
M  Game/UIFont.cpp
M  Game/UIFont.h
M  Game/WeaponEditor.h
M  Game/WeaponEditorUI.h
M  Game/WeaponHUD.h
M  Game/WeaponReloadPose.h
M  Game/WeaponSystem.cpp
M  Game/WeaponSystem.h
M  Game/WeaponViewRig.cpp
M  Game/WeaponViewRig.h
M  main.cpp
A  resources/Data/crosshair.json
M  tests/AssetLoadingTests.h
M  tests/BulletTests.cpp
M  tests/CameraPathEditorTests.h
M  tests/CameraPathTests.cpp
M  tests/CameraSequenceRuntimeTests.h
M  tests/CameraSequenceTests.cpp
M  tests/ClothRuntimeTests.h
M  tests/ClothSolverTests.cpp
M  tests/CompoundColliderTests.cpp
M  tests/DebugToolsTests.cpp
M  tests/EncapsulationChecks.h
M  tests/EnemyAiChatTests.h
M  tests/EnemyAiResearchTests.h
M  tests/EnemyAIStageSmokeTests.h
M  tests/EnemyAITestSceneTests.h
M  tests/EnemyAssetTests.cpp
M  tests/EnemyMemoryTests.cpp
M  tests/EnemyPartsTests.cpp
M  tests/EnemyPlacementEditorTests.h
M  tests/EnemyPlacementTests.h
M  tests/EnemyPoolTests.h
M  tests/EnemyProceduralAnimationTests.cpp
M  tests/EnemySearchTests.cpp
M  tests/EnemySensesTests.cpp
M  tests/EnemySpawnTests.cpp
M  tests/EnemyTypesTests.cpp
M  tests/FPSMotionTests.cpp
M  tests/GameOverPostEffectRuntimeTests.h
M  tests/GameOverSequenceRuntimeTests.h
M  tests/HotelCombatPlacementTests.h
M  tests/HotelEnemyStairTests.h
M  tests/HotelStageChecks.h
M  tests/HotelStageRuntimeTests.h
M  tests/MuzzleDirectionStudy.h
M  tests/MuzzleLightRuntimeTests.h
M  tests/PickupTestAim.h
M  tests/PlayerHitReactionTests.cpp
M  tests/PlayerVisualSettingsTests.cpp
M  tests/RaycastTests.cpp
M  tests/ScenePolymorphismTests.h
M  tests/ScreenTransitionTests.h
M  tests/ShowroomTests.cpp
M  tests/ShutterChecks.h
M  tests/StageLightingRuntimeTests.h
M  tests/StageLoaderTests.cpp
M  tests/StageProgressTests.cpp
M  tests/StorageManagerTests.h
M  tests/TemporarySceneTransitionCheckTests.h
M  tests/ThrowableRuntimeTests.h
M  tests/TitleGameOverDemoTests.h
M  tests/TitleSceneTests.h
M  tests/UpperHotelRouteChecks.h
M  tests/UpperHotelRuntimeTests.h
M  tests/WeaponReloadRuntimeTests.h
M  tests/WeaponTests.cpp
M  tools/blender/test_level_addon_registration.py
M  tools/blender/test_showroom.py
M  tools/blender/test_spawn_activation.py
M  tools/blender/yanengine_level_exporter.py
```

</details>

