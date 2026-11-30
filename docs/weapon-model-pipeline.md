# 武器の表示用モデル

## ゲーム内で確認

- Debug／Developmentの本編で **Weapon System → Weapon Editor** を開き、**Revolver** を選ぶと設定欄に確認画像が表示されます。
- タイトルで **F3** を押し、ShowroomのWeapon Editorで **Revolver** を選ぶと中央に3Dモデルが表示されます。**Test Weapon** でFPS視点に切り替わり、**Esc** で編集画面に戻ります。

## Blenderで再生成

プロジェクトルートからBlender 5.0をバックグラウンドで実行します。

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.0/blender.exe' -b --factory-startup --python-exit-code 1 -P tools/blender/create_revolver.py -- --reference 'C:/path/to/reference.png'
```

`resources/weapons/Revolver/` に `Revolver.gltf`、`Revolver.bin`、`grip_stipple.png`、編集画面用の `preview.png` が生成されます。glTFの読み込み時はモデル本体とBIN、テクスチャを同じフォルダーに置きます。

`generated/weapon-models/Revolver/` には編集用の `Revolver.blend` と真横・斜め・FPSのPNGが生成されます。`--reference` を指定すると `comparison.png` に参考画像（上）と真横レンダー（下）が並びます。`--review-only --review-dir <出力先>` で確認画像だけを書き出せます。生成時にはオブジェクトとカメラを別コレクションに置き、glTFにはメッシュのみを出力します。

## 別モデルに再利用

Assault Rifle（`rifle`）とBurst Rifle（`burst_rifle`）は `create_rifles.py` を使います。既存の武器IDで自動的に割り当てられ、Weapon EditorとShowroomではそれぞれの表示名で選択できます。全長は既存のPickup表示箱の長辺に揃え、どちらも約1.50ゲーム単位です。

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.0/blender.exe' -b --factory-startup --python-exit-code 1 -P tools/blender/create_rifles.py -- rifle --reference 'C:/path/to/ar-reference.png'
& 'C:/Program Files/Blender Foundation/Blender 5.0/blender.exe' -b --factory-startup --python-exit-code 1 -P tools/blender/create_rifles.py -- burst_rifle --reference 'C:/path/to/burst-reference.png'
```

出力先は各武器IDの `resources/weapons/` と `generated/weapon-models/` のサブフォルダーです。

Auto Shotgun（`auto_shotgun`）は `create_auto_shotgun.py` を使います。本編のWeapon Editorは確認画像、Showroomは3Dモデルを既存IDから読み込みます。銃口からストックまでの表示上の全長は約1.40ゲーム単位です。

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.0/blender.exe' -b --factory-startup --python-exit-code 1 -P tools/blender/create_auto_shotgun.py -- --reference 'C:/path/to/auto-shotgun-reference.png'
```

Auto Shotgunの比較画像は斜め方向を使います。`standard_shader_check.png` は最終glTFを再読み込みし、Showroomの照明設定とStandard Shaderの拡散光、環境光、鏡面反射をBlenderで近似した確認画像です。

修正前の `.blend` を `--baseline-blend` に指定すると、その版の照明とカメラの向きを引き継ぎます。モデル全体が収まるように前後の構図を揃えます。`before_after_side.png`、`before_after_oblique.png`、`before_after_fps.png` は上段が修正前、下段が修正後です。

参考画像から外形・曲面の断面・パーツ配置を読み取り、`create_revolver.py` のように武器ごとの生成関数に記述します。画像ファイルの指定は比較用です。厚みや背面など、単一の参考画像から決められない形状は表示用に設定します。共通の `weapon_asset_pipeline.py` が材質単位のglTFバッチ化、ファイルの整合チェック、レンダリング、比較画像を担当します。

Blenderでは **−Y前方／+Z上**、書き出したglTFとゲームでは **+Z前方／+Y上** です。Revolverの全長は約0.595ゲーム単位です。従来のPickup表示箱の長辺（0.60）を目安にしています。ゲームは `resources/weapons/<武器ID>/<武器ID>.gltf` を3Dプレビュー、同じフォルダーの `preview.png` を確認画像として参照します。武器の性能定義から表示アセットを分離しています。

BlenderとglTFには金属度・粗さを保存しています。ゲーム内は既存の色・テクスチャ・照明シェーダーで表示します。
