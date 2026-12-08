# 02_01 データドリブン

## 学校の要求と改修前の判定

値だけが異なる同一処理を、分岐の追加が不要なデータ表に移す。**改修前は一部対応済み。** 武器と敵の性能は定義 JSON、配置と出現条件はレベル JSON を処理する既存のローダーが適用していた。一方、武器の射撃モードは JSON 読み込み時の分岐と表示の分岐に同じ名称を持ち、敵の部位の名前・役割・初期 HP も別々の分岐に分かれていた。描画では同一のメッシュ用ブレンド表を三つの経路が各二回展開していた。

## 改修とコード例

```cpp
// 改修前の読み込み
if (fireMode == "SemiAuto") {
    definition.fireMode = WeaponFireMode::SemiAuto;
}
// FullAuto と Burst にも同形の分岐

// 改修後の表検索
const auto mode = std::ranges::find_if(kWeaponFireModes,
    [&](const auto& row) { return fireMode == row.name; });
```

| 対象と行 | 実施内容と影響 |
| --- | --- |
| [WeaponSystem.h](../../Game/WeaponSystem.h#L27) 27 行、[WeaponSystem.cpp](../../Game/WeaponSystem.cpp#L678) 678 行 | `kWeaponFireModes` を `WeaponFireModeName` とローダーが参照する。未知の入力は従来どおり読み込みエラーにする。 |
| [EnemyDefinition.h](../../Game/enemy/EnemyDefinition.h#L20) 20・80 行、[EnemyParts.h](../../Game/enemy/EnemyParts.h#L23) 23・33・59 行 | 敵タイプと旧形式の部位属性を表に集約した。Arm と Leg の代表部位は従来と同じ左側。定義や編集 UI の保存文字列を維持した。 |
| [GameScene.Lighting.cpp](../../Game/scene/Main/GameScene.Lighting.cpp#L61) 61 行、[MeshPipeline.h](../../Engine/3D/MeshPipeline.h#L10) 10 行 | 照明プリセットと RGB ブレンド係数をテーブル化した。照明 JSON の個別フィールドはプリセットを上書きする。 |
| [EnemySpawnSystem.cpp](../../Game/enemy/EnemySpawnSystem.cpp#L7) 7 行、[StageLoader.h](../../Game/StageLoader.h#L43) 43 行 | 出現条件やステージ配置をデータとして読む既存構造を確認した。 |

## 根拠、検証、例外

武器表示とパーサーが同じ表を参照し、照明とブレンドも既定値の表から同じ経路が初期化される。単発・連射・バーストの撃ち方、敵の状態遷移、トリガー発火のように処理が異なる条件はコードで表す。ゲーム・描画の検証結果は [00_SUMMARY.md](00_SUMMARY.md) を参照。残存するデバッグ表示用の名称分岐は追加整理の対象。

## 最終判定と提出時の説明

**一部対応済み。** ゲームの定義・配置と改修した描画設定の値分岐をデータ化した。 「武器と敵の種類、部位の初期値、照明とブレンドの設定をデータで管理し、種類が増えても同じ読み込み処理を再利用できます。」

[学校資料 02_01](https://docs.google.com/presentation/d/1W7BiutO4fMCIyR3EJLNeNd5PTKtPtQXHJf0LbDnntQY/edit)

