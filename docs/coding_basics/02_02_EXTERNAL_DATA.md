# 02_02 調整データの外部ファイル化

## 学校の要求と改修前の判定

背景や敵の配置と調整値を外部化し、ツールから編集・保存できるようにする。**改修前は一部対応済み。** 最低要件は Blender JSON とスポーン JSON で満たしていた。武器、敵、投擲物、照明、カメラ、マズルライトの外部データも存在した。照準の寸法と補間の係数は `GameScene.cpp` 内の固定値だった。

## 改修とコード例

```cpp
// 改修前
constexpr float kCrosshairResponseHalfLife = 0.035f;

// 改修後
crosshairSettings_ = CrosshairSettings::Load();
```

| 入力と反映先 | 読み込み、編集、保存 |
| --- | --- |
| レベル、敵の出現 | [Blender の build_level](../../tools/blender/yanengine_level_exporter.py#L227) 227 行 → `resources/levels/<id>/<id>.json` → [StageLoader::Load](../../Game/StageLoader.h#L43) 43 行、[EnemySpawnSystem::Load](../../Game/enemy/EnemySpawnSystem.cpp#L7) 7 行 → [GameScene::OnEnter](../../Game/scene/Main/GameScene.cpp#L334) 334 行。出現位置、待機・発火条件、衝突形状、ゴールを個別のデータとして適用する。 |
| 武器、敵 | [WeaponSystem::Load](../../Game/WeaponSystem.cpp#L619) 619 行、[EnemyDefinitions::Load](../../Game/enemy/EnemyDefinition.h#L60) 60 行。既存の武器と敵の編集画面が、検証した定義を保存・再読込する。 |
| カメラ、照明 | [StageLoader](../../Game/StageLoader.h#L65) 65 行でカメラの上書きファイルを適用。[LoadStageLighting](../../Game/scene/Main/GameScene.Lighting.cpp#L149) 149 行と [SaveStageLighting](../../Game/scene/Main/GameScene.Lighting.cpp#L217) 217 行で照明を読み込み・検証・保存。 |
| 照準 | [crosshair.json](../../resources/Data/crosshair.json) → [CrosshairSettings::Load](../../Game/scene/Main/GameScene.cpp#L303) 303 行 → シーン開始時に線の寸法と隙間の計算へ反映。武器ごとの射撃時の広がりは既存の武器設定を引き続き利用する。 |

## 根拠、検証、例外

照準の出荷データは従来の 7 値と同じ。Blender の [preserve_game_tuning](../../tools/blender/yanengine_level_exporter.py#L550) 550 行では、既存レベル JSON の `playerVisual` と `throwables` をゲーム側の調整データとして引き継ぐ。Showroom の再出力で初期所持品と投擲物の配置が消える原因を修正した。ファイルがない場合やパース・範囲検証に失敗した場合はコード上の初期値一式を使う。F7 の [RevertCameraSequence](../../Game/scene/Debug/EnemyPlacementEditorScene.Camera.cpp#L178) 178 行では、Blender 定義がある行を同じ位置で復元する。複数のカメラ列を使う Stage03 で、選んだ列だけを取り消した際の順序を保持する。F7 の実行テストで保存・再読込・復元と、実際のステージ開始時のカメラ設定への反映を確認した。[F7 の実行結果](../../generated/logs/verification/sr1-submitted-f7.txt)FOV の固定値やシェーダーのバインドは構造上の定数として扱う。照準の調整は JSON 編集とシーン再ロードで行う。Blender とエディターの実行結果および環境制約は [00_SUMMARY.md](00_SUMMARY.md) を参照。

## 最終判定と提出時の説明

**対応済み。** 「Blender のレベルと敵の出現データをゲーム開始時に読み込みます。武器、敵、カメラ、照明は既存の開発ツールで調整でき、照準の表示値も JSON から反映します。」

[学校資料 02_02](https://docs.google.com/presentation/d/1WzCv_TjefrBUVenUKKNAzZok9izgqh3-BY3iGxH3m48/edit)

