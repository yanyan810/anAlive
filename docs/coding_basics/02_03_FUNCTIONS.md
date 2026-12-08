# 02_03 関数化

## 学校の要求と改修前の判定

自作コードに複数回実装された処理を関数などで共有し、同じ知識を一つの箇所に置く。**改修前は一部対応済み。** シーン切り替えには既に `IScene` と `SceneManager` があった。メッシュ描画のルートシグネチャ、ブレンド設定、映像の音声バッファ送信には具体的な重複があった。

## 改修とコード例

```cpp
// 改修前は両クラスで D3D12_ROOT_SIGNATURE_DESC の全フィールドを構築
// 改修後はサンプラーの違いを引数にする
rootSignature_ = CreateMeshRootSignature(*dx_->GetDevice(), D3D12_TEXTURE_ADDRESS_MODE_WRAP);
rootSignature_ = CreateMeshRootSignature(*dx_->GetDevice(), D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
```

- [MeshPipeline.h](../../Engine/3D/MeshPipeline.h#L40) 40 行の `CreateMeshRootSignature` を `Object3dCommon` と `PrimitiveCommon` が共有する。同ファイル 10 行の `MeshBlendDescription` は両者と `SkinningCommon` の通常・環境マップ用パイプラインで共有する。
- [VideoPlayerMF.cpp](../../Engine/3D/VideoPlayerMF.cpp#L402) 402 行の `SubmitAudioSample_` で Media Foundation のサンプルをロックし、コピーして XAudio2 に渡す。旧二経路のキューの上限と読み込み回数は名前付きの個別設定で維持する。
- [DirectXCommon.h](../../Engine/Core/DirectXCommon.h#L71) 71 行の `CompileShader` に呼び出しを集約した。旧 `CompilesSharder` は同じ実装を呼ぶだけだった。

## 根拠、検証、例外

重複した構築処理は一つの関数本体を共有する。メッシュごとのシェーダー、深度書き込み、入力レイアウトと、異なる描画経路の設定は呼び出し側で管理する。`IScene` の仮想関数による切り替えを利用する既存設計は資料が認める方式。座標・読み込み・描画の実行結果は [00_SUMMARY.md](00_SUMMARY.md) を参照。VideoPlayerMF の全音声トラックの実機比較と、全 JSON 検証処理の重複レビューは未完了。

## 最終判定と提出時の説明

**一部対応済み。** 「メッシュパイプラインの共通設定と動画の音声送信を共通関数にまとめ、サンプラーやキューの上限の違いを入力で表しました。」

[学校資料 02_03](https://docs.google.com/presentation/d/18EdM2g0OvjaK9XjDjKVrAhfevSfLovcR33yu5HPHcnI/edit)

