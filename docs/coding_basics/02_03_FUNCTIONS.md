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

## 追加改修（2026-12-09）

ゲームの通常ゲームオーバー演出と敵のデバッグ描画、エンジンの入力、DebugAIのログ・リプレイ・Viewer の JSON を調査した。入力型や定数の違いも照合し、共通処理に移して呼び出し元ごとの条件を保った。

**修正7組（旧18か所の処理を7関数に集約）。** `DebugJson::EscapeLegacyString` はログとリプレイで従来の5種類のエスケープを共用する。`DebugIssueSeverityLabel` はログとUIの重要度名を共用する。`CaptureCenter` はマウス捕捉開始と更新の矩形中心を共用する。`GameOverSequence::ElapsedSince` は画面効果・モザイク・着地の経過時間集計を共用する。敵の移動・爆発範囲、部位、スポーンの3描画経路が `EnemyDebugProjection` の `ToClip`・`ToScreen`・`ClipLine` を共用する。

```cpp
// 改修前（通常ゲームオーバーの描画側でループを再実装）
double viewTime=phaseTime_;
for (int i=static_cast<int>(State::Death);i<static_cast<int>(state_);++i)
    viewTime+=Duration(static_cast<State>(i));

// 改修後
const double viewTime = ElapsedSince(State::Death);
```

リプレイの既存JSONエスケープでは入力バイトとエスケープ条件を継承した。敵の線の太さ・色・描画条件は呼び出し側が決める。ログのファイル構成、フレーム書式とAIプロトコル、演出メニューの `float` 集計はそれぞれ契約と精度が異なるため、個別の実装を保持する。

**残存は少なくとも5組、総数未確定。** Viewer の `AdapterDiagnostics.cpp` と `TestReportGenerator.cpp` にある `Utf8Path`・`ReadJson`・`WriteJson`・`Timestamp` の4組、および `DebugJson.cpp` の詳細・簡易エンティティJSONの共通フィールド1組。Viewer のレポートI/Oと、詳細・簡易JSON双方の互換性の照合が残る。

**最終判定は一部対応済み。** [ビルド・実行結果](00_SUMMARY.md#残存5課題の追加改修2026-12-09)
