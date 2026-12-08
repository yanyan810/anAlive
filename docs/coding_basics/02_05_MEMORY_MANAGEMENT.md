# 02_05 new/delete 禁止

## 学校の要求と改修前の判定

自作コードの直接の `new` と `delete` をなくし、所有権を型で管理する。**改修前は一部対応済み。** シーン、敵プールの所有権は既に `unique_ptr` で管理していた。モデル・テクスチャの Singleton、動画音声の配列、WinHTTP のコールバック用コンテキストに手動解放が残っていた。

## 改修とコード例

```cpp
// 改修前
instance = new TextureManager();
// Finalize で delete instance;

// 改修後
static TextureManager instance;
return &instance;
```

| 対象と行 | 実施内容と寿命 |
| --- | --- |
| [TextureManager.cpp](../../Engine/2D/TextureManager.cpp#L17) 17 行と [ModelManager.cpp](../../Engine/3D/ModelManager.cpp#L14) 14 行 | 関数内の静的な値を使う。GPU 参照と登録済みデータは `Finalize` で解放する。モデル側ではインポートの future、モデル、共有の読み込み文脈の順で片付ける。 |
| [VideoPlayerMF.cpp](../../Engine/3D/VideoPlayerMF.cpp#L374) 374〜440 行 | 固定枠の `unique_ptr<uint8_t[]>` に音声データを置く。枠のアドレスを非所有の XAudio2 コンテキストとして渡し、再生完了・投入失敗で解放する。音声ボイスを破棄してから残る枠を解放する。 |
| [LiveAiClient.cpp](../../Game/LiveDevelopment/LiveAiClient.cpp#L41) 41 行 | ハンドル終了のコールバックで所有権を `unique_ptr` に戻す。HTTP 要求とコールバックがともに使う交換状態は共有所有とする。 |
| [EnemyPool.h](../../Game/enemy/EnemyPool.h#L110) 110 行、[SceneManager.h](../../Engine/Core/SceneManager.h#L18) 18 行 | 敵とシーンの既存の `unique_ptr` を確認した。 |

## 根拠、検証、例外

`Engine/`、`Game/`、`tests/`、`main.cpp` の `new/delete` を検索して直接の確保・解放式を確認した。コピー禁止の `= delete`、観測用ポインタ、`ComPtr` と DirectX 12 の Persistent Mapping は資料・API が認める扱い。外部ライブラリの内部実装は別管理。[ビルドと実行結果](00_SUMMARY.md)

## 最終判定と提出時の説明

**対応済み。** 「リソースキャッシュは静的な値、動画の PCM メモリは unique_ptr に所有させ、解放の責任を型とコールバックで明確にしました。」長時間の動画再生とすべての音声切り替えの実機計測は未実施。

[学校資料 02_05](https://docs.google.com/presentation/d/1MLIBUjbkNGEcBU2qmvJiJdSN3iBp-6KuMX3bPUPr8S0/edit) · [GE3 12_01.unique_ptr](https://docs.google.com/presentation/d/1wU6BrNAELiDBz6GFqVta2h-ATyIEFjPTBwzlpZDeRnY/edit)

