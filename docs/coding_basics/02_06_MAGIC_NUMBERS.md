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

