# anAlive の命名規則

ゲーム本体とエンジンの自作 C++ に適用する。既存の `GameScene`、`EnemySpawnSystem`、`SceneManager` で主に使われる形式に合わせる。

| 対象 | 規則 | 例 |
| --- | --- | --- |
| クラス、構造体、型エイリアス | PascalCase | `GameScene`、`WeaponDefinition`、`MeshBlendMode` |
| 関数、メンバ関数 | PascalCase。内部補助関数ではクラス内の慣例に合わせて末尾に `_` を付けてよい | `LoadStageLighting`、`SubmitAudioSample_` |
| 引数、ローカル変数 | lowerCamelCase | `stagePath`、`deltaSeconds` |
| クラスの内部状態 | lowerCamelCase の末尾に `_` | `sceneMgr_`、`modelCommon_` |
| 公開データ構造体のフィールド | lowerCamelCase | `responseHalfLifeSeconds`、`ambientIntensity` |
| 名前付き定数 | `k` + PascalCase。単位や用途を名前に入れる | `kCentisecondsPerSecond`、`kMixedAudioQueueLimit` |
| 列挙 | `enum class`。型名と列挙子は PascalCase | `MeshBlendMode::Multiply`、`WeaponFireMode::Burst` |
| 名前空間 | PascalCase。エンジンの公開型はゲームのヘッダーで完全修飾する | `YanEngine::Vector3`、`YanEngine::AssetLoading` |
| 新規 C++ ファイル | 主となるクラスや責務と名前をそろえる | `ImGuiManager.h`、`MeshPipeline.h` |

## 外部との境界

- Win32 の `WinMain`、XAudio2 の `OnBufferEnd`、DLL のエクスポート、Blender の `bl_info` などは呼び出し側の契約に従う。
- JSON キー、値として保存される列挙名、エンジンと HLSL のバインド、Blender とゲーム間の名前は互換性を優先する。C++ 識別子の修正と同時に変更する場合は、読み書きの互換性を個別に検証する。
- `externals/` は各ライブラリの形式に従う。`archive/` は旧作品の保管領域。`Object3d`、`IScene`、`AABB` のような既存の型名や略語は、対応するファイルと呼び出し側で表記をそろえる。
- `DebugProtocolMessageType` や `DebugActionParameter` はプロトコル上の名前を読めるよう既存の識別子を維持する。

