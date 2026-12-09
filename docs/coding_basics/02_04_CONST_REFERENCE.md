# 02_04 引数の const 参照

## 学校の要求と改修前の判定

x64 で 8 バイトを超える読み取り専用引数を `const T&` にする。**改修前は一部対応済み。** 入力系で参照を使う関数が多い一方、描画色、コピーして編集する行列、可変長ビュー、衝突・射撃で使う構造体に値渡しが残っていた。

## 改修とコード例

```cpp
// 改修前
void DrawText(std::string_view text, float x, float y, float size, Vector4 color);

// 改修後
void DrawText(const std::string_view& text, float x, float y, float size, const YanEngine::Vector4& color);
```

| 対象と行 | 実施内容と影響 |
| --- | --- |
| [UIFont.h](../../Game/UIFont.h#L12) 12 行、[Sprite.h](../../Engine/2D/Sprite.h#L28) 28 行 | 描画色、文字列ビュー、テクスチャパスの読み取り専用引数のコピーを除いた。 |
| [Bullet.h](../../Game/Bullet.h#L75) 75〜77 行、[WeaponSystem.h](../../Game/WeaponSystem.h#L507) 507〜508 行 | 射撃の任意の銃口位置、武器乱数設定の任意の上書き、動的長の `span` を参照にした。出力用 `span` では参照先の配列要素を書き込める。 |
| [FirstPersonCamera.h](../../Game/FirstPersonCamera.h#L19) 19 行、[WeaponViewRig.cpp](../../Game/WeaponViewRig.cpp#L10) 10 行 | 計算中だけ変更する値を入力参照から局所変数へコピーする。値戻りを維持した。 |

## 根拠、検証、例外

x64 の実測値は Vector2 が 8 B、Vector3 が 12 B、Vector4 が 16 B、Transform が 36 B、Matrix4x4 が 64 B、string_view と動的長 span が 16 B。[サイズの実測ログ](../../generated/logs/verification/sr1-type-sizes.txt)

読み取り専用の入力と変更用の局所データを宣言と実装の両方で明示した。行列、ベクトル、文字列、JSON、コンテナ、コールバック、利用側を検索し、全構成のコンパイルと自動テストを照合した。[00_SUMMARY.md](00_SUMMARY.md)

- `SceneManager::Register` の `Factory` や `GameScene` のステージ ID は受け取った値を `std::move` で所有側へ渡す。
- 8 バイト以下の整数、ハンドル、ポインタ、`Vector2` と、更新結果を書き戻す非 const 参照を維持する。可変な汎用コールバックはコピーを避けるため転送参照を使う。
- モデル読み込みの `std::optional<ModelData>` は準備済みデータの所有権を受け取る。外部 API の ABI は外部側の署名に従う。

## 最終判定と提出時の説明

**一部対応済み。** 主要な型と関連する引数は確認した。テンプレートの全インスタンス、デバッグ補助の全構造体のサイズ照合までは実施していない。「大きな読み取り専用の引数を const 参照にそろえ、所有権の受け渡しや局所加工を呼び出しから区別できるようにしました。」

[学校資料 02_04](https://docs.google.com/presentation/d/1sdTM7Fv5yYuT_W0ASUEfzP46U97gC7E39W0IPo416E8/edit)

## 追加改修（2026-12-09）

`Engine/`、`Game/`、`main.cpp` の自作C++を横断し、括弧と型表記から値渡し候補を機械抽出した。候補から8バイトを超える型の利用方法を確認し、MSVC x64の `sizeof` と clang-tidy の `performance-unnecessary-value-param` を照合した。機械抽出には候補の重複宣言や正当な値渡しも含まれる。[引数の候補一覧](../../generated/logs/verification/sr1-followup-by-value.tsv) · [型の分類](../../generated/logs/verification/sr1-followup-by-value-types.tsv) · [x64サイズ実測](../../generated/logs/verification/sr1-followup-x64-sizes.txt)

テスト側のC++ 59ファイルも別途機械抽出し、値渡しの候補189件・型表記27種類を得た。[テスト側の候補](../../generated/logs/verification/sr1-followup-test-by-value.tsv)

**修正11件（定義ごとの引数単位）。** `SampleWeaponReload` 1、`WeaponViewRig::Draw` 2、`SetArmProfiles`・`FittingFor`・`ValidArmProfileId` 各1、`Enemy::PrepareAssetModels`・`BuildAssetModels` 各1、敵デバッグ投影の旧ラムダ3。敵の共有アセットは `BuildAssetModels` の返却オブジェクトが必要な所有権をコピーする。

```cpp
// 改修前
inline WeaponReloadPose SampleWeaponReload(const WeaponReloadMotion& motion, WeaponReloadPlayback playback);

// 改修後
inline WeaponReloadPose SampleWeaponReload(const WeaponReloadMotion& motion, const WeaponReloadPlayback& playback);
```

| 実測型 | バイト | 判断 |
| --- | ---: | --- |
| `WeaponReloadPlayback` | 12 | 読み取り専用は const 参照 |
| `Vector4`、`string_view`、動的長 `span`、`shared_ptr` | 各16 | 読み取り専用は const 参照 |
| `optional<float>`、関数ポインタ、GPUディスクリプタハンドル、WRL `ComPtr` | 各8 | x64の値渡しを保持 |
| `string`、`filesystem::path`、`vector<WeaponArmProfile>`、`function<bool()>` | 32、32、24、64 | 読み取りは参照、受け取り後に保持・移動する箇所は値渡し |
| `optional<Model::ModelData>` | 456 | モデル初期化で準備データの所有権を移す |

`LiveAiClient::StartResearch` は別スレッドへ引き渡す設定と入力を値で所有する。`SceneManager::Register` はファクトリを登録先へ移す。`Storage::Plan` と `CameraSequenceOverrides::Merge` は値の作業コピーを並び替え・合成する。デバッグ描画のクリッピングは端点を書き戻すため非const参照を使う。診断DLLのABIと外部APIのコールバック署名は呼び出し規約に従う。

**残存件数は未確定。最終判定は一部対応済み。** 構成ごとの条件付き実装とテンプレートの全実体化のサイズは照合できていない。確認が残る例は Game/enemy/EnemyNavigation.h の Grid::Each の F visit。コールバック実体型のサイズは呼び出しによって異なる。テスト側の残存候補は少なくとも3件。 `tests/WeaponReloadRuntimeTests.h` の `std::string_view profile` 1件と、Clang が指摘した `tests/EnemyAiResearchTests.h` の読み取り専用ラムダ引数2件（例外メッセージ用の `std::string`、未使用の JSON）。今回のゲーム・エンジンの実装改修とは分けて記録する。[解析範囲・実行結果](00_SUMMARY.md#残存5課題の追加改修2026-12-09)
