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

