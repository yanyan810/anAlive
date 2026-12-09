# 02_08 命名規則

## 学校の要求と改修前の判定

プロジェクト全体で統一した命名規則を守る。**改修前は一部対応済み。** 型・関数の PascalCase と一部クラスの `member_` が定着していた。描画 API の綴り、Singleton のメンバ、ローカル変数とメンバの重複などにばらつきがあった。

## 改修とコード例

```cpp
// 改修前
class ImGuiManagaer;
dx_->CompilesSharder(shaderPath, L"vs_6_0");

// 改修後
class ImGuiManager;
dx_->CompileShader(shaderPath, L"vs_6_0");
```

- [CODING_STYLE.md](../CODING_STYLE.md) に型・関数・メンバ・定数・名前空間・列挙の規則を記載した。
- [ImGuiManager.h](../../Engine/Core/ImGuiManager.h#L20) 20 行、[DirectXCommon.h](../../Engine/Core/DirectXCommon.h#L71) 71 行。型名、ファイル名、利用側、Visual Studio のプロジェクトとフィルターをそろえた。
- [MeshPipeline.h](../../Engine/3D/MeshPipeline.h#L8) 8 行の `MeshBlendMode::Multiply` などをスコープ付き列挙の形式にそろえた。[HotelEscape.h](../../Game/HotelEscape.h#L239) 239 行以降ではメンバ `duration` と区別できる `kickDuration` を使い、/W4 テストの C4458 の原因を除いた。

## 根拠、検証、例外

ビルド・独立テストで宣言・定義と利用側を確認した。JSON のキーと値、Blender のプロパティ、HLSL のバインドとエントリ、外部 API の識別子は互換契約を優先した。[00_SUMMARY.md](00_SUMMARY.md)

## 最終判定と提出時の説明

**一部対応済み。** 命名規則を明文化し、改修対象の不統一を修正した。古いメンバ名、定数名、編集 UI の全ローカル名に対する一括改名は未実施。「型・関数、メンバ、定数、列挙にそれぞれルールを決め、描画 API とエンジン境界で表記をそろえました。」

[学校資料 02_08](https://docs.google.com/presentation/d/18SKrBG97mJTJ7P61TAR3iR3bpYSUAturEEJp0GwXDIg/edit)

## 追加改修（2026-12-09）

`CODING_STYLE.md` の規則を採用し、MSBuildのプロジェクト情報から得た翻訳単位を clang-tidy の `readability-identifier-naming` で点検した。ヘッダーとインライン実装、条件付きコンパイル、テストからの参照、GPUへのデータ転送に使う型のフィールドも確認した。

**修正39件（旧宣言単位、同じ識別子の利用箇所と条件違いを二重計上しない）。** 型エイリアス11件と名前空間エイリアス3件、敵AIの距離関数1件、各種の定数7件、敵AIテストエリアの旧定義2件、Sprite・Object3d・Skybox・Particle のフィールド11件、SrvManager の内部状態・引数4件。テスト6ファイルは距離関数の呼び出し名を追従させた。

```cpp
// 改修前
using json = nlohmann::json;
static float distanceTo(const YanEngine::Vector3& a, const YanEngine::Vector3& b);

// 改修後
using Json = nlohmann::json;
static float DistanceXZ(const YanEngine::Vector3& a, const YanEngine::Vector3& b);
```

Win32、Assimp、XAudio2、nlohmann、診断DLL・デバッグプロトコルが指定する名前と文字列は互換契約。HLSL の `WVP` などの名前とレジスタ・並び順は契約に従い、C++ 側の対応するフィールド名だけを改めた。BlenderとJSONの保存名に改名は適用していない。

**残存は少なくとも6件、総数未確定。** [DirectXCommon.h](../../Engine/Core/DirectXCommon.h) の `commandQueue`・`commandList`・`commandAllocator`、[WinApp.h](../../Engine/Core/WinApp.h) の `hwnd`・`wc`、[StorageManager.h](../../Engine/Utility/StorageManager.h) の `GroupCount`。Clang のゲーム・エンジン内の指摘は208件。型・名前空間の略称や外部契約の識別子も含む。大きなクラスの旧名とビューアUIの局所名は、周辺の既存名やマクロと照合して宣言と利用側を改名する確認が残る。[静的解析の指摘一覧](../../generated/logs/verification/sr1-followup-tidy-findings.tsv)

**最終判定は一部対応済み。** [解析範囲・実行結果](00_SUMMARY.md#残存5課題の追加改修2026-12-09)
