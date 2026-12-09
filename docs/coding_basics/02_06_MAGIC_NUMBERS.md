# 02_06 マジックナンバー撲滅

## 学校の要求と改修前の判定

用途や変更理由が分かりにくい数値を、名前付き定数か外部の調整データにする。**改修前は一部対応済み。** 武器と敵の調整値は外部化済みだった。カメラの押し戻し距離、ステージの表示時間計算、モデルキャッシュの識別値、動画音声のキュー上限に説明を要する直値があった。

## 改修とコード例

```cpp
// 改修前
const float travel = std::max(0.0f, nearest.distance - .002f);

// 改修後
const float travel = std::max(0.0f, nearest.distance - kSurfaceClearance);
```

- [FirstPersonCamera.h](../../Game/FirstPersonCamera.h#L7) 7〜12 行のカメラ衝突の反復上限、判定しきい値、すき間。すき間は押し戻しとスライドで共有し、意味が異なる数値は別名にした。
- [StageProgress.h](../../Game/StageProgress.h#L57) 57〜71 行の `FormatTime`。百分の一秒、分、表示上限、桁数を名前で表す。
- [ModelCache.h](../../Engine/3D/ModelCache.h#L12) 12〜14 行。キャッシュのシグネチャ、バージョン、容量上限を名前で表す。既存のキャッシュのバイナリ形式を維持した。
- [VideoPlayerMF.h](../../Engine/3D/VideoPlayerMF.h#L69) 69〜72 行に音声キューの上限を集約。[crosshair.json](../../resources/Data/crosshair.json) に照準の調整値を外部化した。

## 根拠、検証、例外

コードのリテラルと既存 JSON の初期値を比較した。カメラ・ステージ・照準の検証結果は [00_SUMMARY.md](00_SUMMARY.md) を参照。ベクトルのゼロ初期化、正規化の単位値、配列の先頭、明示的な数学式の係数は文脈から意味が定まる例外。演出やデバッグ画面の全リテラルに対するレビューは未完了。

## 最終判定と提出時の説明

**一部対応済み。** 「衝突のすき間、時間表示の単位、キャッシュ形式、音声キューの値に用途を示す名前を付けて、照準の調整値は JSON へ移しました。」

[学校資料 02_06](https://docs.google.com/presentation/d/1JMVMJc-jU68ywYTRZsnuwWMwIAk3DLKKiYShBrBcVaE/edit)

## 追加改修（2026-12-09）

全自作C++から数値リテラルを機械抽出し、ゲームオーバー演出、武器のリロード、敵AIと損傷、敵AIテスト画面とデバッグのワイヤ描画、入力とDebugAI UIを重点確認した。[リテラルの抽出結果](../../generated/logs/verification/sr1-followup-literals.tsv)

**修正44件（意味単位）。** 通常ゲームオーバーで18件を命名し、同じ設定が存在する8件のフォールバックを既定設定への参照にした。入力5件、敵の間隔・損傷5件、武器の角度換算1件、DebugAI画面2件、敵AIテスト画面3件、敵デバッグ投影2件を定数などに置き換えた。名前付き定数の値、数値型、境界比較、描画の線幅は従来どおり。

```cpp
// 改修前
if (rate >= .75f) return EnemyPartDamageState::Critical;

// 改修後
constexpr float kCriticalDamageRate = .75f;
if (rate >= kCriticalDamageRate) return EnemyPartDamageState::Critical;
```

単位区間の端点、中心を求める `/ 2`、補間関数・三角関数の定義に従う係数、設定構造体の名前付き既定値、HLSLと照合するレイアウトの数値は用途が式や契約から分かる。マスクは Win32 と DirectInput で型と用途が異なるため、別の定数とした。

**残存は少なくとも6件、総数未確定。** [GameOverSequence.cpp](../../Game/GameOverSequence.cpp) の回転特異点のしきい値・上体を起こす区間の上下限、[EnemyAI.h](../../Game/enemy/EnemyAI.h) の探索候補の最短距離、[Enemy.cpp](../../Game/enemy/Enemy.cpp) の移動コライダーの円周分割数、[DebugAIViewer.cpp](../../Engine/DebugAI/Tools/DebugAIViewer/DebugAIViewer.cpp) の操作間隔の上限、[EffectManager.cpp](../../Engine/Effect/EffectManager.cpp) の球生成の分割設定に直値が残る。Clang のゲーム・エンジン内の指摘は3,647件。数学式や既定値も含まれるため、残存違反の総数には換算していない。使用箇所と設定契約を照合する確認が残る。[静的解析の指摘一覧](../../generated/logs/verification/sr1-followup-tidy-findings.tsv)

**最終判定は一部対応済み。** [ゲーム実行・自動テスト結果](00_SUMMARY.md#残存5課題の追加改修2026-12-09)
