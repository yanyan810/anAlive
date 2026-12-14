# anAlive：敵 Phase 2

The three Phase 2 definitions are opt-in. Existing stage placements and the old
tank / hotel_tank / ranged / fast / bomber definitions have not been replaced.
Normal is unchanged from Phase 1 except for the shared contact knockdown rules.

## 試し方・配置

**Debug x64 → タイトルで F3 → Esc → Showroom の「Phase 2 / Special enemies」**。
ボタンで敵を出し、**Freeze Enemies** のチェックを外すと行動が始まります。
Fast に拘束されたら Space を連打します。F5 で追加個体・警報・状態異常を初期化します。
既存ステージの配置はそのままです。通常ステージで使う場合は Enemy Placement Editor で Phase 2 の ID を配置してください。

1. Run Debug or Development x64. From the title, press F3 to open Showroom.
2. Release the mouse with Esc. Open **Showroom > Phase 2 / Special enemies**.
3. Choose Tank, Shooter, or Fast. Each button spawns that enemy in the enemy area.
   Freeze Enemies is ON by default: turn it OFF to test movement and attacks.
4. Test one at a time at first. F5 resets the room and clears added enemies,
   alarm objects, their reinforcements, and the player's status. For Fast, press
   Space repeatedly when the grab prompt appears.
5. For a real stage, place definition IDs phase2_tank, phase2_shooter, or
   phase2_fast using Enemy Placement Editor. phase2_shooter_alarm is an internal
   thrown prop, not an enemy intended for manual placement. Stage JSON and
   spawn wave IDs are unchanged by this update.

## 挙動と設定

Configuration is in resources/Data/enemies.json. Special settings are scoped
to each definition. Reload the stage after editing the file.

| Enemy | Behavior |
|---|---|
| Normal | A sufficiently fast closing contact can knock down an enemy. A sliding enemy can transfer a fall once per slide, max two hops, in the direction it was pushed. A wall, floor separation, and slow overlap prevent transfers. Losing legs lowers fall resistance. |
| Tank | Large, headless model. Two belly eyes control vision and two shoulder ears control hearing. Frontal guard protects the belly just before a charge and does not make exposed ears invulnerable. Tank sweeps nearby enemies into knockdown. When both eyes are broken it runs a limited number of blind charges, using the last heard position if still able to hear, then collapses. |
| Shooter | Raises its head before throwing. The head with its eyes becomes a shootable, undamaging alarm when it lands. It chirps, draws nearby enemies to the sound, and calls only Normal reinforcements while the player is in range. It expires even outside the range or after the Shooter dies. Shooter flees, then stops to regenerate; damage interrupts stationary regeneration. The belly eye remains as auxiliary vision. |
| Fast | Bridge-shaped quadruped with a separate back organ. The windup can be interrupted. The pounce uses a collision sweep, misses into recovery, and grabs only one player once. Press Space repeatedly to repel it. A timeout makes Fast release fluid and die. Destroying the back organ disables its grab and can spill a weaker nearby splash. Fluid temporarily slows nearby enemies and may knock them down; the player gets peripheral obscuring with a clear center. |

Shared parameters:
- knockdown.mass, resistance, contactImpact, recoverTime, chainScale.
- limbEffects and senses use the Phase 1 schema.

Example special settings:
- Tank: tankGuardRange, tankGuardTime, tankGuardDamageMultiplier, tankChargeRange,
  tankChargeTime, tankChargeDamage, tankChargeImpact, tankBlindCharges.
- Shooter: shooterTellTime, shooterFleeTime, shooterRegenerateTime, shooterThrowCooldown,
  alarmLife (15 seconds), alarmRadius (8 m), alarmInterval (3 seconds),
  alarmAliveCap (3 alive per alarm), alarmGlobalCap and reinforcementBudget.
  The internal head has its own part HP; no damage is dealt by the throw itself.
- Fast: fastPounceRange, fastPounceTime, fastGrabTime (4 seconds), escapePresses (6),
  fastFluidDamage (30 on a failed escape), fastFluidSlow, fastFluidVisualTime, fluidRadius.

## モデルと検証

The editable files are resources/enemy/boss/phase2-tank-edit.blend,
phase2-shooter-edit.blend, and phase2-fast-edit.blend in that same directory.
They are separate files derived from Normal; the originals are untouched.
Each has a corresponding snapshot enemy.json. The detachable head has its own
runtime alarm asset. The Blender generator is tools/blender/create_phase2_enemy_variants.py.
Its Blender CLI usage is documented in the script; Blender 5 is supported.

Use tools/test-enemy-specials.ps1 for pure rules, tools/test-enemy-types.ps1
for knockdown rules and config, and tools/test-enemy-pool.ps1 for the real-game
GPU, projectile, alarm, grab, rewind and reset integration. Manual
presentation and gameplay balance are intentionally left for playtesting.
