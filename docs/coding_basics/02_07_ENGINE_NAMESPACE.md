# 02_07 エンジン namespace

## 学校の要求と改修前の判定

エンジンの定義を専用名前空間にまとめ、ゲーム側で明示して参照する。**改修前は未対応。** 一部のユーティリティに個別の名前空間があったが、`GameApp`、`Vector3`、`SceneManager`、描画・レベル・入力の多くはグローバルに定義していた。

## 改修とコード例

```cpp
// 改修前
class GameApp;
void StartAiChat(GameApp& app, std::string prompt);

// 改修後
namespace YanEngine { class GameApp; }
void StartAiChat(YanEngine::GameApp& app, std::string prompt);
```

- [Vector3.h](../../Engine/math/Vector3.h#L3) 3 行、[GameApp.h](../../Engine/Core/GameApp.h#L15) 15 行、[IScene.h](../../Engine/Core/IScene.h#L4) 4 行。型・定数・関数を `YanEngine` 内に置き、従来のロガーなどの小分類は配下に置いた。
- [GameScene.h](../../Game/scene/Main/GameScene.h) の継承、エディターの前方宣言、関数テンプレート、ADL で名前が見つからない初期化リストの呼び出し、テストを追従させた。
- `GameApp` はウィンドウと DirectX の寿命を管理し、ゲーム固有の場面登録も持つ。現行ディレクトリの境界に合わせて `YanEngine` に配置し、ゲーム固有のクラスはゲーム層に置いた。
- ローカル・リモート追跡参照と GitHub 上のブランチ名を `engine` と `エンジン` で検索し、専用のエンジン単体ブランチは見つからなかった。現在のブランチの作業ツリーで移行した。

## 根拠、検証、例外

エンジンヘッダーの `#include` は名前空間の外に置く。`WinMain`、`wWinMain` と ImGui の Win32 エントリは外部 ABI の指定に従う。ゲームのヘッダーに名前空間全体を取り込む宣言を追加していない。C++ のビルドおよび独立テストの結果は [00_SUMMARY.md](00_SUMMARY.md) を参照。スタンドアロンでエンジンだけを配布する構成の検証は対象外。

## 最終判定と提出時の説明

**対応済み。** 「エンジンの型と関数を YanEngine 配下に置き、ゲーム側の継承や数学型の参照に名前空間を明示しました。」

[学校資料 02_07](https://docs.google.com/presentation/d/1yN9o1mY5cpD4NSYnXBxN2z52C1BicPqxbVrG2XZq5vA/edit)

