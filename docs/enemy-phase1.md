# Normalと共通敵システム：Phase 1

## NormalをBlenderで加工する

`resources/enemy/boss/normal-connected-edit.blend` をBlenderで開き、まず別名保存してください。出荷時の `normal.enemy.json` と既存の `normal-parts.blend` は変えていません。このコピーは出荷時のNormalの部位設定を使い、同じ位置の頂点を共有する編集用メッシュです。元から独立している頭部のシェルは維持しています。

- 面を分離せずに変形し、Enemy Partsアドオンで対象面を部位に割り当てます。
- Blenderで形状を変えたモデルは、別名のversion 1の `.enemy.json` スナップショットとして書き出します。エンジンの元モデルと面IDを共有するversion 2は、形状を変えない場合の形式です。
- Debug／DevelopmentのタイトルでF3 → Showroom → Enemy Editorを開き、対応する別名の敵アセットを読み込んで試します。
- ゲーム側が使用する面の情報はエクスポートされた三角形ごとに保持します。接続／分離はBlender内の編集上の違いで、実行時のFace破片・Fragment、部位の当たり判定、死亡時の残存部位の処理は既存と共通です。

詳細は [Enemy Editor](enemy-editor.md) と [敵部位アセット](enemy-face-parts.md)。

## Normalの初期値と調整

`resources/Data/enemies.json` の `id: "normal"` を変更してステージを再起動すると反映されます。

| 項目 | キー | 初期値 |
|---|---|---:|
| 移動速度 | `moveSpeed` | 3.6（以前は2.5） |
| 基本攻撃力 | `attackDamage` | 5 |
| HP倍率 | `hpMultiplier` | 1 |
| 片脚／両脚破壊後の速度倍率 | `limbEffects.oneLegMove` / `noLegMove` | 0.58 / 0.27 |
| 片腕／両腕破壊後の攻撃力倍率 | `limbEffects.oneArmAttack` / `noArmAttack` | 0.60 / 0.20 |
| 部位破壊リアクション（秒／ラジアン） | `limbEffects.breakReactionTime` / `breakReactionAngle` | 0.24 / 0.16 |
| 聴覚範囲と感度 | `senses.hearingRange` / `hearingSensitivity` | 18 / 1 |

普通の被弾では移動を止めず、部位を失ったときだけ専用の短い反応を表示します。片脚と両脚の姿勢には既存の片脚傾き・匍匐を使います。両腕を失っても別攻撃は行わず、この段階では攻撃力のみを下げます。

## 銃声への反応を確認する

1. Debugのゲーム画面でEscを押し、`FPS Controls` → `Selected Enemy` からNormalを選びます。
2. `Show Enemy Hearing (cyan)` をオンにします。青い線とマーカーで聴覚の範囲と最後に記録した音源が確認できます。範囲・感度・移動速度は同じ欄のスライダーで試せます。
3. 視覚で追跡を開始していないNormalの範囲内で、見られていない位置から試射し、その場を離れます。敵は撃った場所へ移動し、着いたら周囲を捜索します。聴覚だけで移動先のプレイヤーを追尾しません。
4. `Restart Stage` またはShowroomのリセットで状態を戻せます。

Stage03／04など出現時に追跡を明示される敵の挙動は従来どおりです。聴覚だけを試す場合は出現直後から追跡する設定を使わないでください。ShowroomのNormal Testは既定では聴覚無効なので、確認する場合はHearing Rangeを上げてください。Phase 1では距離と感度で判定します。壁の材質による減衰、耳の部位、将来の敵の固有能力はまだ追加していません。耳の欠損を導入する場合は `HearingCapability()` の倍率に集約できます。