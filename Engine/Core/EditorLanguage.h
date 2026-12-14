#pragma once
#include <cstdio>
#include <string_view>
#include "imgui.h"

namespace EditorLang {
inline bool japanese = [] {
    FILE* file = nullptr;
    if (fopen_s(&file, "editor-language.ini", "rb")) return true;
    const int first = std::fgetc(file);
    std::fclose(file);
    return first != 'e';
}();

inline void Picker() {
    static bool failed = false;
    if (ImGui::Button(japanese ? "言語 / English###editorLanguage" : "Language / 日本語###editorLanguage")) {
        japanese = !japanese;
        FILE* file = nullptr;
        failed = fopen_s(&file, "editor-language.ini", "wb") != 0;
        if (file) {
            failed = std::fputs(japanese ? "ja" : "en", file) < 0;
            failed |= std::fclose(file) != 0;
        }
    }
    if (failed) ImGui::TextWrapped("%s", japanese ? "言語設定を保存できません。" : "Cannot save language.");
}

inline void Hint(const char* ja, const char* en) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", japanese ? ja : en);
}

inline const char* LabelWeaponEditor() { return japanese ? "武器エディター###Weapon Editor" : "Weapon Editor###Weapon Editor"; }
inline const char* LabelSave() { return japanese ? "保存###Save" : "Save###Save"; }
inline const char* LabelSaveEquip() { return japanese ? "保存して装備###Save & Equip" : "Save & Equip###Save & Equip"; }
inline const char* LabelRevert() { return japanese ? "変更を元に戻す###Revert" : "Revert###Revert"; }
inline const char* LabelRevertAllEdits() { return japanese ? "変更をすべて破棄しますか？###Revert all edits?" : "Revert all edits?###Revert all edits?"; }
inline const char* TextDiscardAllDraftsAndReloadWeaponsJsonFromDisk() { return japanese ? "全下書きを破棄して weapons.json を読み直しますか？" : "Discard all drafts and reload weapons.json from disk?"; }
inline const char* LabelRevertFromDisk() { return japanese ? "再読み込み###Revert from disk" : "Revert from disk###Revert from disk"; }
inline const char* LabelCancel() { return japanese ? "キャンセル###Cancel" : "Cancel###Cancel"; }
inline const char* LabelTestWeapon() { return japanese ? "試射###Test Weapon" : "Test Weapon###Test Weapon"; }
inline const char* LabelReturnToGame() { return japanese ? "ゲームに戻る###Return to Game" : "Return to Game###Return to Game"; }
inline const char* TextErrorS() { return japanese ? "エラー：%s" : "Error: %s"; }
inline const char* TextValidationS() { return japanese ? "入力確認：%s" : "Validation: %s"; }
inline const char* TextWeaponList() { return japanese ? "武器一覧" : "Weapon List"; }
inline const char* LabelNewWeapon() { return japanese ? "新規武器###New Weapon" : "New Weapon###New Weapon"; }
inline const char* LabelCreateWeapon() { return japanese ? "武器を作成###Create Weapon" : "Create Weapon###Create Weapon"; }
inline const char* LabelDuplicate() { return japanese ? "複製###Duplicate" : "Duplicate###Duplicate"; }
inline const char* LabelDelete() { return japanese ? "削除###Delete" : "Delete###Delete"; }
inline const char* LabelDeleteWeapon() { return japanese ? "武器を削除しますか？###Delete Weapon?" : "Delete Weapon?###Delete Weapon?"; }
inline const char* LabelCreate() { return japanese ? "作成###Create" : "Create###Create"; }
inline const char* LabelGround() { return japanese ? "地面###Ground" : "Ground###Ground"; }
inline const char* LabelPlayDrop() { return japanese ? "落下再生###Play Drop" : "Play Drop###Play Drop"; }
inline const char* LabelResetDrop() { return japanese ? "落下リセット###Reset Drop" : "Reset Drop###Reset Drop"; }
inline const char* LabelInitialWeapon() { return japanese ? "初期武器###Initial Weapon" : "Initial Weapon###Initial Weapon"; }
inline const char* LabelFirstPersonArms() { return japanese ? "一人称の腕###First-person arms" : "First-person arms###First-person arms"; }
inline const char* LabelArmFitting() { return japanese ? "腕の調整###Arm fitting" : "Arm fitting###Arm fitting"; }
inline const char* LabelArmModelScale() { return japanese ? "腕の倍率###Arm model scale" : "Arm model scale###Arm model scale"; }
inline const char* LabelRightHandCurl() { return japanese ? "右指の曲げ###Right hand curl" : "Right hand curl###Right hand curl"; }
inline const char* LabelLeftSupportCurl() { return japanese ? "左指の曲げ（支持）###Left support curl" : "Left support curl###Left support curl"; }
inline const char* LabelLeftReloadCurl() { return japanese ? "左指の曲げ（装填）###Left reload curl" : "Left reload curl###Left reload curl"; }
inline const char* LabelUseReloadMotionAndArmIk() { return japanese ? "リロード動作と腕のIKを使用###Use reload motion and arm IK" : "Use reload motion and arm IK###Use reload motion and arm IK"; }
inline const char* LabelPreviewRounds() { return japanese ? "再生時の装填数###Preview rounds" : "Preview rounds###Preview rounds"; }
inline const char* LabelPlayReload() { return japanese ? "リロード再生###Play Reload" : "Play Reload###Play Reload"; }
inline const char* LabelPause() { return japanese ? "一時停止###Pause" : "Pause###Pause"; }
inline const char* LabelHeldPose() { return japanese ? "構え姿勢###Held Pose" : "Held Pose###Held Pose"; }
inline const char* LabelTimelineS() { return japanese ? "再生位置（秒）###Timeline (s)" : "Timeline (s)###Timeline (s)"; }
inline const char* TextPhaseS() { return japanese ? "段階：%s" : "Phase: %s"; }
inline void HandTargetHint() {
    Hint("緑の四角は保持位置、円はIK目標、点は手首、赤線は届かない距離です。",
        "Green square: grip. Ring: IK target. Dot: wrist. Red line: reach deficit.");
}
inline const char* LabelHandTargets() { return japanese ? "手の目標位置###Hand targets" : "Hand targets###Hand targets"; }
inline const char* LabelArmBones() { return japanese ? "腕のボーン###Arm bones" : "Arm bones###Arm bones"; }
inline const char* LabelAddKey() { return japanese ? "キー追加###Add key" : "Add key###Add key"; }
inline const char* LabelKey() { return japanese ? "キー###Key" : "Key###Key"; }
inline const char* LabelInterpolationToNext() { return japanese ? "次のキーへの補間###Interpolation to next" : "Interpolation to next###Interpolation to next"; }
inline const char* LabelTimeFraction() { return japanese ? "時間比率###Time (fraction)" : "Time (fraction)###Time (fraction)"; }
inline const char* LabelPerRoundLoopBoundary() { return japanese ? "装填ループ境界###Per-round loop boundary" : "Per-round loop boundary###Per-round loop boundary"; }
inline const char* LabelLeftHandToReloadGrip() { return japanese ? "左手の装填位置への追従###Left hand to reload grip" : "Left hand to reload grip###Left hand to reload grip"; }
inline const char* LabelLeftFingerCurlOffset() { return japanese ? "左指の曲げ補正###Left finger curl offset" : "Left finger curl offset###Left finger curl offset"; }
inline const char* LabelMovingPartVisible() { return japanese ? "可動部を表示###Moving part visible" : "Moving part visible###Moving part visible"; }
inline const char* LabelRemoveKey() { return japanese ? "キー削除###Remove key" : "Remove key###Remove key"; }
inline const char* TextParameter() { return japanese ? "項目" : "Parameter"; }
inline const char* TextValue() { return japanese ? "値" : "Value"; }
inline const char* TextReset() { return japanese ? "初期化" : "Reset"; }
inline const char* LabelReset() { return japanese ? "初期化###Reset" : "Reset###Reset"; }
inline const char* LabelGeneral() { return japanese ? "基本設定###General" : "General###General"; }
inline const char* LabelSlot() { return japanese ? "スロット###Slot" : "Slot###Slot"; }
inline const char* LabelRarityStars() { return japanese ? "レア度（星）###Rarity (stars)" : "Rarity (stars)###Rarity (stars)"; }
inline const char* LabelWeight() { return japanese ? "重み###Weight" : "Weight###Weight"; }
inline const char* LabelPickupScale() { return japanese ? "拾得物の倍率###Pickup Scale" : "Pickup Scale###Pickup Scale"; }
inline const char* LabelPickupColor() { return japanese ? "拾得物の色###Pickup Color" : "Pickup Color###Pickup Color"; }
inline const char* LabelViewModel() { return japanese ? "武器モデル###View Model" : "View Model###View Model"; }
inline const char* LabelFire() { return japanese ? "射撃設定###Fire" : "Fire###Fire"; }
inline const char* LabelFireMode() { return japanese ? "射撃方式###Fire Mode" : "Fire Mode###Fire Mode"; }
inline const char* LabelDamagePellet() { return japanese ? "弾ごとのダメージ###Damage / Pellet" : "Damage / Pellet###Damage / Pellet"; }
inline const char* LabelFireIntervalS() { return japanese ? "射撃間隔（秒）###Fire Interval (s)" : "Fire Interval (s)###Fire Interval (s)"; }
inline const char* LabelRange() { return japanese ? "射程###Range" : "Range###Range"; }
inline const char* LabelAmmoPerShot() { return japanese ? "射撃ごとの消費弾数###Ammo Per Shot" : "Ammo Per Shot###Ammo Per Shot"; }
inline const char* LabelPelletCount() { return japanese ? "同時発射数###Pellet Count" : "Pellet Count###Pellet Count"; }
inline const char* LabelBurstCount() { return japanese ? "連射数###Burst Count" : "Burst Count###Burst Count"; }
inline const char* LabelBurstIntervalS() { return japanese ? "連射間隔（秒）###Burst Interval (s)" : "Burst Interval (s)###Burst Interval (s)"; }
inline const char* LabelBulletSpeed() { return japanese ? "弾速###Bullet Speed" : "Bullet Speed###Bullet Speed"; }
inline const char* LabelBulletLifetimeS() { return japanese ? "弾の寿命（秒）###Bullet Lifetime (s)" : "Bullet Lifetime (s)###Bullet Lifetime (s)"; }
inline const char* LabelTracerTab() { return japanese ? "弾道演出###Tracer" : "Tracer###Tracer"; }
inline const char* LabelAddTracer() { return japanese ? "発光する弾道を追加###Add tracer" : "Add tracer###Add tracer"; }
inline const char* LabelTracerEnabled() { return japanese ? "弾道を表示###Tracer enabled" : "Show tracer###Tracer enabled"; }
inline const char* LabelTracerBrightness() { return japanese ? "発光強度###Tracer brightness" : "Glow intensity###Tracer brightness"; }
inline const char* LabelTracerCoreColor() { return japanese ? "芯の色###Tracer core color" : "Core color###Tracer core color"; }
inline const char* LabelTracerGlowColor() { return japanese ? "発光の色###Tracer glow color" : "Glow color###Tracer glow color"; }
inline const char* LabelTracerWidth() { return japanese ? "芯の太さ（m）###Tracer width" : "Core width (m)###Tracer width"; }
inline const char* LabelTracerGlowWidth() { return japanese ? "発光の太さ（m）###Tracer glow width" : "Glow width (m)###Tracer glow width"; }
inline const char* LabelTracerLength() { return japanese ? "長さ（m）###Tracer length" : "Trail length (m)###Tracer length"; }
inline const char* LabelTracerLifetime() { return japanese ? "最大表示時間（秒）###Tracer lifetime" : "Max display time (s)###Tracer lifetime"; }
inline const char* LabelTracerFade() { return japanese ? "命中後の余韻（秒）###Tracer fade" : "Impact fade (s)###Tracer fade"; }
inline const char* TextTracerPreviewHint() {
    return japanese ? "「試射」で保存前に確認できます。ダメージ・弾速・拡散には影響しません。"
                    : "Test Weapon uses unsaved values. Damage, bullet speed and spread are unchanged.";
}
inline const char* TextTracerLegacy() {
    return japanese ? "現在は従来の簡易弾表示です。" : "This weapon uses the legacy bullet visuals.";
}
inline const char* LabelAmmo() { return japanese ? "弾薬設定###Ammo" : "Ammo###Ammo"; }
inline const char* LabelInfiniteReserveReloadRequired() { return japanese ? "予備弾無限（装填必要）###Infinite Reserve (reload required)" : "Infinite Reserve (reload required)###Infinite Reserve (reload required)"; }
inline const char* LabelMagazineSize() { return japanese ? "装弾数###Magazine Size" : "Magazine Size###Magazine Size"; }
inline const char* LabelReserveAmmo() { return japanese ? "予備弾数###Reserve Ammo" : "Reserve Ammo###Reserve Ammo"; }
inline const char* LabelMaxReserveAmmo() { return japanese ? "最大予備弾数###Max Reserve Ammo" : "Max Reserve Ammo###Max Reserve Ammo"; }
inline const char* LabelReload() { return japanese ? "リロード設定###Reload" : "Reload###Reload"; }
inline const char* LabelReloadMode() { return japanese ? "装填方式###Reload Mode" : "Reload Mode###Reload Mode"; }
inline const char* LabelReloadTimeS() { return japanese ? "装填時間（秒）###Reload Time (s)" : "Reload Time (s)###Reload Time (s)"; }
inline const char* LabelReloadStartTime() { return japanese ? "装填開始時間###Reload Start Time" : "Reload Start Time###Reload Start Time"; }
inline const char* LabelReloadPerRoundTime() { return japanese ? "1発の装填時間###Reload Per Round Time" : "Reload Per Round Time###Reload Per Round Time"; }
inline const char* LabelReloadEndTime() { return japanese ? "装填終了時間###Reload End Time" : "Reload End Time###Reload End Time"; }
inline const char* LabelReloadCanInterrupt() { return japanese ? "装填中断を許可###Reload Can Interrupt" : "Reload Can Interrupt###Reload Can Interrupt"; }
inline const char* LabelAdsAccuracy() { return japanese ? "照準・射撃精度###ADS / Accuracy" : "ADS / Accuracy###ADS / Accuracy"; }
inline const char* LabelHipSpreadDegrees() { return japanese ? "腰撃ちの拡散角（度）###Hip Spread Degrees" : "Hip Spread Degrees###Hip Spread Degrees"; }
inline const char* LabelAdsSpreadDegrees() { return japanese ? "照準時の拡散角（度）###ADS Spread Degrees" : "ADS Spread Degrees###ADS Spread Degrees"; }
inline const char* LabelAdsFov() { return japanese ? "照準時の視野角###ADS FOV" : "ADS FOV###ADS FOV"; }
inline const char* LabelAdsTransitionTime() { return japanese ? "照準移行時間###ADS Transition Time" : "ADS Transition Time###ADS Transition Time"; }
inline const char* LabelAdsSensitivityMultiplier() { return japanese ? "照準感度倍率###ADS Sensitivity Multiplier" : "ADS Sensitivity Multiplier###ADS Sensitivity Multiplier"; }
inline const char* LabelGroundDrop() { return japanese ? "地面配置・落下###Ground / Drop" : "Ground / Drop###Ground / Drop"; }
inline const char* LabelContactOffsetM() { return japanese ? "接地補正 (m)###Contact Offset (m)" : "Contact Offset (m)###Contact Offset (m)"; }
inline const char* LabelOverrideCollisionSize() { return japanese ? "判定サイズを指定###Override Collision Size" : "Override Collision Size###Override Collision Size"; }
inline const char* LabelGravityMultiplier() { return japanese ? "重力倍率###Gravity Multiplier" : "Gravity Multiplier###Gravity Multiplier"; }
inline const char* LabelRestitution() { return japanese ? "反発係数###Restitution" : "Restitution###Restitution"; }
inline const char* LabelFriction() { return japanese ? "摩擦###Friction" : "Friction###Friction"; }
inline const char* LabelAngularDamping() { return japanese ? "回転減衰###Angular Damping" : "Angular Damping###Angular Damping"; }
inline const char* LabelSleepSpeedMS() { return japanese ? "停止速度 (m/s)###Sleep Speed (m/s)" : "Sleep Speed (m/s)###Sleep Speed (m/s)"; }
inline const char* LabelSleepSpinDegS() { return japanese ? "停止角速度（度/秒）###Sleep Spin (deg/s)" : "Sleep Spin (deg/s)###Sleep Spin (deg/s)"; }
inline const char* LabelMuzzleFlash() { return japanese ? "射撃演出###Muzzle Flash" : "Muzzle Flash###Muzzle Flash"; }
inline const char* TextUnsavedChanges() { return japanese ? "未保存" : "Unsaved Changes"; }
inline const char* TextLinear0smooth0() { return japanese ? "線形\0滑らか\0" : "Linear\0Smooth\0"; }
inline const char* TextNone0loopStart0loopEnd0() { return japanese ? "なし\0開始\0終了\0" : "None\0Loop start\0Loop end\0"; }
inline const char* TextMain0sub0() { return japanese ? "メイン\0サブ\0" : "Main\0Sub\0"; }
inline const char* TextSemiauto0fullauto0burst0() { return japanese ? "単発\0連射\0バースト\0" : "SemiAuto\0FullAuto\0Burst\0"; }
inline const char* TextMagazine0perround0() { return japanese ? "弾倉交換\0一発ずつ\0" : "Magazine\0PerRound\0"; }
inline const char* LabelDiscardUnsavedEnemyAssetEdits() { return japanese ? "敵の未保存の変更を破棄しますか？###Discard unsaved Enemy Asset edits?" : "Discard unsaved Enemy Asset edits?###Discard unsaved Enemy Asset edits?"; }
inline const char* LabelRescanResources() { return japanese ? "再検索###Rescan resources" : "Rescan resources###Rescan resources"; }
inline const char* TextFilterModels() { return japanese ? "モデル検索" : "Filter models"; }
inline const char* TextModel() { return japanese ? "モデル" : "Model"; }
inline const char* LabelModelScale() { return japanese ? "モデル倍率###Model scale" : "Model scale###Model scale"; }
inline const char* TextEnemyAsset() { return japanese ? "敵データ" : "Enemy Asset"; }
inline const char* TextEnemyAssetPath() { return japanese ? "敵データのパス" : "Enemy Asset path"; }
inline const char* LabelLoadJson() { return japanese ? "JSON読込###Load JSON" : "Load JSON###Load JSON"; }
inline const char* LabelDiscardEdits() { return japanese ? "変更を破棄###Discard edits" : "Discard edits###Discard edits"; }
inline const char* LabelSaveAs() { return japanese ? "別名保存###Save As" : "Save As###Save As"; }
inline const char* LabelTestThisDraftInShowroom() { return japanese ? "展示室で下書きをテスト###Test this draft in Showroom" : "Test this draft in Showroom###Test this draft in Showroom"; }
inline const char* TextContinueAndDiscardTheCurrentEdits() { return japanese ? "現在の変更を破棄して続けますか？" : "Continue and discard the current edits?"; }
inline const char* LabelDiscardAndContinue() { return japanese ? "破棄して続行###Discard and continue" : "Discard and continue###Discard and continue"; }
inline const char* LabelKeepEditing() { return japanese ? "編集を続ける###Keep editing" : "Keep editing###Keep editing"; }
inline const char* TextParts() { return japanese ? "部位" : "Parts"; }
inline const char* LabelAddPart() { return japanese ? "部位追加###Add Part" : "Add Part###Add Part"; }
inline const char* LabelDeletePart() { return japanese ? "部位削除###Delete Part" : "Delete Part###Delete Part"; }
inline const char* TextZuUnassignedZuFaces() { return japanese ? "未割当 %zu / 全 %zu 面" : "%zu unassigned / %zu faces"; }
inline const char* LabelUnassignedFacesBlockBullets() { return japanese ? "未割当面にも弾が当たる###Unassigned Faces Block Bullets" : "Unassigned Faces Block Bullets###Unassigned Faces Block Bullets"; }
inline const char* LabelAssignSelection() { return japanese ? "選択面を割当###Assign selection" : "Assign selection###Assign selection"; }
inline const char* LabelUnassignSelection() { return japanese ? "割当解除###Unassign selection" : "Unassign selection###Unassign selection"; }
inline const char* LabelClearSelection() { return japanese ? "選択解除###Clear selection" : "Clear selection###Clear selection"; }
inline const char* LabelUndo() { return japanese ? "元に戻す###Undo" : "Undo###Undo"; }
inline const char* LabelRedo() { return japanese ? "やり直す###Redo" : "Redo###Redo"; }
inline const char* LabelSelectPartFaces() { return japanese ? "部位の面を選択###Select Part faces" : "Select Part faces###Select Part faces"; }
inline const char* LabelBulletCollision() { return japanese ? "弾の当たり判定###Bullet Collision" : "Bullet Collision###Bullet Collision"; }
inline const char* LabelRole() { return japanese ? "役割###Role" : "Role###Role"; }
inline const char* LabelHpMode() { return japanese ? "HP方式###HP mode" : "HP mode###HP mode"; }
inline const char* LabelLocalHp() { return japanese ? "部位HP###Local HP" : "Local HP###Local HP"; }
inline const char* LabelDeathOnZero() { return japanese ? "HPゼロで死亡###Death on Zero" : "Death on Zero###Death on Zero"; }
inline const char* LabelBreakable() { return japanese ? "破壊可能###Breakable" : "Breakable###Breakable"; }
inline const char* LabelSharedHpGroup() { return japanese ? "共有HPグループ###Shared HP group" : "Shared HP group###Shared HP group"; }
inline const char* LabelSharedDamageRate() { return japanese ? "共有ダメージ率###Shared Damage Rate" : "Shared Damage Rate###Shared Damage Rate"; }
inline const char* TextSharedHpGroups() { return japanese ? "共有HPグループ" : "Shared HP groups"; }
inline const char* LabelAddGroup() { return japanese ? "グループ追加###Add Group" : "Add Group###Add Group"; }
inline const char* LabelDeleteGroup() { return japanese ? "グループ削除###Delete Group" : "Delete Group###Delete Group"; }
inline const char* LabelGroup() { return japanese ? "グループ###Group" : "Group###Group"; }
inline const char* LabelGroupHp() { return japanese ? "グループHP###Group HP" : "Group HP###Group HP"; }
inline const char* LabelDeathOnGroupZero() { return japanese ? "共有HPゼロで死亡###Death on Group Zero" : "Death on Group Zero###Death on Group Zero"; }
inline const char* LabelSelectAllFaces() { return japanese ? "全ての面を選択###Select All Faces" : "Select All Faces###Select All Faces"; }
inline const char* LabelIsolate() { return japanese ? "単独表示###Isolate" : "Isolate###Isolate"; }
inline const char* LabelLockSelection() { return japanese ? "選択を固定###Lock Selection" : "Lock Selection###Lock Selection"; }
inline const char* TextMeshesAndMaterials() { return japanese ? "メッシュと材質" : "Meshes and Materials"; }
inline const char* LabelShowAll() { return japanese ? "全表示###Show All" : "Show All###Show All"; }
inline const char* LabelMeshes() { return japanese ? "メッシュ###Meshes" : "Meshes###Meshes"; }
inline const char* LabelMaterials() { return japanese ? "材質###Materials" : "Materials###Materials"; }
inline const char* LabelBoneWeightCandidates() { return japanese ? "ボーンウェイト候補###Bone weight candidates" : "Bone weight candidates###Bone weight candidates"; }
inline const char* TextMinimumMeanWeight() { return japanese ? "最小平均ウェイト" : "Minimum mean weight"; }
inline const char* LabelApplyBoneCandidates() { return japanese ? "候補を適用###Apply Bone Candidates" : "Apply Bone Candidates###Apply Bone Candidates"; }
inline const char* LabelModel() { return japanese ? "モデル###Model" : "Model###Model"; }
inline const char* LabelParts() { return japanese ? "部位###Parts" : "Parts###Parts"; }
inline const char* LabelHpGroups() { return japanese ? "HPグループ###HP Groups" : "HP Groups###HP Groups"; }
inline const char* LabelSelect() { return japanese ? "選択###Select" : "Select###Select"; }
inline const char* LabelDeselect() { return japanese ? "解除###Deselect" : "Deselect###Deselect"; }
inline const char* LabelLockAssignedFaces() { return japanese ? "割当済みの面を固定###Lock assigned faces" : "Lock assigned faces###Lock assigned faces"; }
inline const char* TextFaceScope() { return japanese ? "選択範囲" : "Face scope"; }
inline const char* LabelSelectLinked() { return japanese ? "連結面を選択###Select Linked" : "Select Linked###Select Linked"; }
inline const char* TextZuSelected() { return japanese ? "%zu 面選択中" : "%zu selected"; }
inline const char* LabelFrameModel() { return japanese ? "全体を表示###Frame model" : "Frame model###Frame model"; }
inline const char* LabelPartColors() { return japanese ? "部位別の色###Part colors" : "Part colors###Part colors"; }
inline const char* LabelShowUnassigned() { return japanese ? "未割当を表示###Show unassigned" : "Show unassigned###Show unassigned"; }
inline const char* LabelIsolatePart() { return japanese ? "部位のみ表示###Isolate Part" : "Isolate Part###Isolate Part"; }
inline const char* LabelDimOtherParts() { return japanese ? "他の部位を暗くする###Dim other Parts" : "Dim other Parts###Dim other Parts"; }
inline const char* LabelShowBulletCollisionOverlay() { return japanese ? "弾の判定を色分け###Show Bullet Collision Overlay" : "Show Bullet Collision Overlay###Show Bullet Collision Overlay"; }
inline const char* LabelMagentaBulletsPassThrough() { return japanese ? "紫色は弾が通過###Magenta: bullets pass through" : "Magenta: bullets pass through###Magenta: bullets pass through"; }
inline const char* LabelEnemyEditor() { return japanese ? "敵エディター###Enemy Editor" : "Enemy Editor###Enemy Editor"; }
inline const char* TextEnemyEditor() { return japanese ? "敵エディター" : "Enemy Editor"; }
inline const char* LabelBackToWeaponEditor() { return japanese ? "武器編集に戻る###Back to Weapon Editor" : "Back to Weapon Editor###Back to Weapon Editor"; }
inline const char* TextUnsavedEdits() { return japanese ? "未保存" : "Unsaved edits"; }
inline const char* TextViewport() { return japanese ? "表示領域" : "Viewport"; }
inline const char* TextFaceSelection() { return japanese ? "面選択" : "Face Selection"; }
inline const char* LabelModelParts() { return japanese ? "モデルと部位###Model & Parts" : "Model & Parts###Model & Parts"; }
inline const char* LabelFaceSelection() { return japanese ? "面選択###Face Selection" : "Face Selection###Face Selection"; }
inline const char* TextLocal0shared0localandshared0invincible0() { return japanese ? "部位\0共有\0両方\0無敵\0" : "Local\0Shared\0LocalAndShared\0Invincible\0"; }
inline const char* LabelFreezeEnemies() { return japanese ? "敵の動作を停止###Freeze Enemies" : "Freeze Enemies###Freeze Enemies"; }
inline const char* LabelWeaponTest() { return japanese ? "試射###Weapon Test" : "Weapon Test###Weapon Test"; }
inline const char* LabelOpenEnemyEditor() { return japanese ? "敵エディターを開く###Open Enemy Editor" : "Open Enemy Editor###Open Enemy Editor"; }
inline const char* LabelTestThrowables() { return japanese ? "投擲テスト###Test Throwables" : "Test Throwables###Test Throwables"; }
inline const char* LabelClothPhysicsShowroom() { return japanese ? "布物理の展示室###Cloth Physics Showroom" : "Cloth Physics Showroom###Cloth Physics Showroom"; }
inline const char* LabelResetShowroomF5() { return japanese ? "展示をリセット (F5)###Reset Showroom (F5)" : "Reset Showroom (F5)###Reset Showroom (F5)"; }
inline const char* LabelLightingEditor() { return japanese ? "照明エディター###Lighting Editor" : "Lighting Editor###Lighting Editor"; }
inline const char* LabelPreset() { return japanese ? "プリセット###Preset" : "Preset###Preset"; }
inline const char* LabelAmbientLight() { return japanese ? "環境光###Ambient Light" : "Ambient Light###Ambient Light"; }
inline const char* LabelEnableAmbient() { return japanese ? "有効###Enable##ambient" : "Enable##ambient###Enable##ambient"; }
inline const char* LabelColorAmbient() { return japanese ? "色###Color##ambient" : "Color##ambient###Color##ambient"; }
inline const char* LabelIntensityAmbient() { return japanese ? "光の強さ###Intensity##ambient" : "Intensity##ambient###Intensity##ambient"; }
inline const char* LabelDirectionalLight() { return japanese ? "平行光###Directional Light" : "Directional Light###Directional Light"; }
inline const char* LabelEnableDirectional() { return japanese ? "有効###Enable##directional" : "Enable##directional###Enable##directional"; }
inline const char* LabelColorDirectional() { return japanese ? "色###Color##directional" : "Color##directional###Color##directional"; }
inline const char* LabelIntensityDirectional() { return japanese ? "光の強さ###Intensity##directional" : "Intensity##directional###Intensity##directional"; }
inline const char* LabelDirection() { return japanese ? "方向###Direction" : "Direction###Direction"; }
inline const char* LabelMaterialLighting() { return japanese ? "材質の照明###Material Lighting" : "Material Lighting###Material Lighting"; }
inline const char* LabelDiffuseMode() { return japanese ? "拡散反射方式###Diffuse Mode" : "Diffuse Mode###Diffuse Mode"; }
inline const char* LabelSpecularStrength() { return japanese ? "鏡面反射の強さ###Specular Strength" : "Specular Strength###Specular Strength"; }
inline const char* LabelShadow() { return japanese ? "影###Shadow" : "Shadow###Shadow"; }
inline const char* LabelEnableShadow() { return japanese ? "有効###Enable##shadow" : "Enable##shadow###Enable##shadow"; }
inline const char* LabelStrength() { return japanese ? "強さ###Strength" : "Strength###Strength"; }
inline const char* LabelRoomCastsShadows() { return japanese ? "部屋の影を生成###Room Casts Shadows" : "Room Casts Shadows###Room Casts Shadows"; }
inline const char* LabelFollowCamera() { return japanese ? "カメラ追従###Follow Camera" : "Follow Camera###Follow Camera"; }
inline const char* LabelViewSize() { return japanese ? "描画範囲###View Size" : "View Size###View Size"; }
inline const char* LabelLightDistance() { return japanese ? "光源距離###Light Distance" : "Light Distance###Light Distance"; }
inline const char* LabelDepthBias() { return japanese ? "深度補正###Depth Bias" : "Depth Bias###Depth Bias"; }
inline const char* LabelNearClip() { return japanese ? "近クリップ###Near Clip" : "Near Clip###Near Clip"; }
inline const char* LabelFarClip() { return japanese ? "遠クリップ###Far Clip" : "Far Clip###Far Clip"; }
inline const char* TextRoomLighting() { return japanese ? "室内照明" : "Room Lighting"; }
inline const char* LabelDirectLightEnable() { return japanese ? "直接光###Direct Light Enable" : "Direct Light Enable###Direct Light Enable"; }
inline const char* LabelIndirectLightEnable() { return japanese ? "間接光###Indirect Light Enable" : "Indirect Light Enable###Indirect Light Enable"; }
inline const char* LabelNormalSmokeEnable() { return japanese ? "通常煙###Normal Smoke Enable" : "Normal Smoke Enable###Normal Smoke Enable"; }
inline const char* LabelVerticalSmokeEnable() { return japanese ? "上昇煙###Vertical Smoke Enable" : "Vertical Smoke Enable###Vertical Smoke Enable"; }
inline const char* LabelLightMode() { return japanese ? "光源方式###Light Mode" : "Light Mode###Light Mode"; }
inline const char* LabelForwardBias() { return japanese ? "前方補正###Forward Bias" : "Forward Bias###Forward Bias"; }
inline const char* LabelLightColor() { return japanese ? "光の色###Light Color" : "Light Color###Light Color"; }
inline const char* LabelIntensity() { return japanese ? "光の強さ###Intensity" : "Intensity###Intensity"; }
inline const char* LabelRangeM() { return japanese ? "光の到達範囲 (m)###Range (m)" : "Range (m)###Range (m)"; }
inline const char* LabelDurationS() { return japanese ? "持続時間（秒）###Duration (s)" : "Duration (s)###Duration (s)"; }
inline const char* LabelDecay() { return japanese ? "減衰###Decay" : "Decay###Decay"; }
inline const char* LabelAreaWidthM() { return japanese ? "面光源の幅 (m)###Area Width (m)" : "Area Width (m)###Area Width (m)"; }
inline const char* LabelAreaHeightM() { return japanese ? "面光源の高さ (m)###Area Height (m)" : "Area Height (m)###Area Height (m)"; }
inline const char* LabelAreaPitchYawRollDeg() { return japanese ? "面の回転（度）###Area Pitch / Yaw / Roll (deg)" : "Area Pitch / Yaw / Roll (deg)###Area Pitch / Yaw / Roll (deg)"; }
inline const char* LabelIndirectIntensity() { return japanese ? "間接光の強さ###Indirect Intensity" : "Indirect Intensity###Indirect Intensity"; }
inline const char* LabelIndirectRangeM() { return japanese ? "間接光の範囲 (m)###Indirect Range (m)" : "Indirect Range (m)###Indirect Range (m)"; }
inline const char* LabelMuzzleLocalXyzM() { return japanese ? "銃口の相対位置 (m)###Muzzle Local XYZ (m)" : "Muzzle Local XYZ (m)###Muzzle Local XYZ (m)"; }
inline const char* LabelTestFlash() { return japanese ? "発光テスト###Test Flash" : "Test Flash###Test Flash"; }
inline const char* LabelHoldLight() { return japanese ? "点灯を維持###Hold Light" : "Hold Light###Hold Light"; }
inline const char* LabelShowMuzzleAnchor() { return japanese ? "銃口位置を表示###Show Muzzle Anchor" : "Show Muzzle Anchor###Show Muzzle Anchor"; }
inline const char* LabelShowBulletTracerDebug() { return japanese ? "弾道を表示###Show Bullet Tracer Debug" : "Show Bullet Tracer Debug###Show Bullet Tracer Debug"; }
inline const char* LabelLightDirectionDebug() { return japanese ? "光の方向確認###Light Direction Debug" : "Light Direction Debug###Light Direction Debug"; }
inline const char* LabelShowLightDirections() { return japanese ? "光の方向を表示###Show Light Directions" : "Show Light Directions###Show Light Directions"; }
inline const char* LabelBounceLighting() { return japanese ? "反射光###Bounce Lighting" : "Bounce Lighting###Bounce Lighting"; }
inline const char* LabelBounceLightEnable() { return japanese ? "反射光を有効化###Bounce Light Enable" : "Bounce Light Enable###Bounce Light Enable"; }
inline const char* LabelBounceIntensity() { return japanese ? "反射光の強さ###Bounce Intensity" : "Bounce Intensity###Bounce Intensity"; }
inline const char* LabelBounceRangeM() { return japanese ? "反射光の範囲 (m)###Bounce Range (m)" : "Bounce Range (m)###Bounce Range (m)"; }
inline const char* LabelRayCount() { return japanese ? "レイ数###Ray Count" : "Ray Count###Ray Count"; }
inline const char* LabelRayDistanceM() { return japanese ? "レイの長さ (m)###Ray Distance (m)" : "Ray Distance (m)###Ray Distance (m)"; }
inline const char* LabelMaxBounceLights() { return japanese ? "反射光の上限数###Max Bounce Lights" : "Max Bounce Lights###Max Bounce Lights"; }
inline const char* LabelSurfaceOffsetM() { return japanese ? "表面からの距離 (m)###Surface Offset (m)" : "Surface Offset (m)###Surface Offset (m)"; }
inline const char* LabelBounceDecay() { return japanese ? "反射光の減衰###Bounce Decay" : "Bounce Decay###Bounce Decay"; }
inline const char* LabelOcclusionEnable() { return japanese ? "遮蔽判定###Occlusion Enable" : "Occlusion Enable###Occlusion Enable"; }
inline const char* LabelShowBounceRays() { return japanese ? "反射レイを表示###Show Bounce Rays" : "Show Bounce Rays###Show Bounce Rays"; }
inline const char* LabelShowBouncePoints() { return japanese ? "反射点を表示###Show Bounce Points" : "Show Bounce Points###Show Bounce Points"; }
inline const char* LabelShowBounceNormals() { return japanese ? "反射面の法線を表示###Show Bounce Normals" : "Show Bounce Normals###Show Bounce Normals"; }
inline const char* LabelRecalculateBouncePoints() { return japanese ? "反射点を再計算###Recalculate Bounce Points" : "Recalculate Bounce Points###Recalculate Bounce Points"; }
inline const char* TextWeaponScales() { return japanese ? "武器別倍率" : "Weapon Scales"; }
inline const char* LabelUseWeaponSpecificScales() { return japanese ? "武器別倍率を使用###Use weapon-specific scales" : "Use weapon-specific scales###Use weapon-specific scales"; }
inline const char* LabelLightScale() { return japanese ? "光量倍率###Light Scale" : "Light Scale###Light Scale"; }
inline const char* LabelShortSmokeCountScale() { return japanese ? "通常煙の発生量倍率###Short Smoke Count Scale" : "Short Smoke Count Scale###Short Smoke Count Scale"; }
inline const char* LabelVerticalSmokeCountScale() { return japanese ? "上昇煙の発生量倍率###Vertical Smoke Count Scale" : "Vertical Smoke Count Scale###Vertical Smoke Count Scale"; }
inline const char* LabelSaveLightWeaponScales() { return japanese ? "照明と倍率を保存###Save Light & Weapon Scales" : "Save Light & Weapon Scales###Save Light & Weapon Scales"; }
inline const char* LabelReloadLightWeaponScales() { return japanese ? "照明と倍率を再読込###Reload Light & Weapon Scales" : "Reload Light & Weapon Scales###Reload Light & Weapon Scales"; }
inline const char* TextSharedSmokePresets() { return japanese ? "共通の煙設定" : "Shared Smoke Presets"; }
inline const char* LabelSmokeParticles() { return japanese ? "通常煙の粒子###Smoke Particles" : "Smoke Particles###Smoke Particles"; }
inline const char* LabelVerticalSmokeParticles() { return japanese ? "上昇煙の粒子###Vertical Smoke Particles" : "Vertical Smoke Particles###Vertical Smoke Particles"; }
inline const char* TextNone0pointLight0spotLightLegacy0areaLight0forwardLight0() { return japanese ? "なし\0点光源\0スポット（旧）\0面光源\0前方光\0" : "None\0Point Light\0Spot Light (Legacy)\0Area Light\0Forward Light\0"; }
inline const char* TextSettings() { return japanese ? "設定" : "Settings"; }
inline const char* TextPreview() { return japanese ? "プレビュー" : "Preview"; }
inline const char* LabelReturnToShowroom() { return japanese ? "展示室に戻る###Return to Showroom" : "Return to Showroom###Return to Showroom"; }
inline const char* LabelGame() { return japanese ? "ゲーム###Game" : "Game###Game"; }
inline const char* LabelReloadBoneProfile() { return japanese ? "ボーン設定を再読込###Reload bone profile" : "Reload bone profile###Reload bone profile"; }
inline const char* LabelProceduralMotion() { return japanese ? "動作###Procedural motion" : "Procedural motion###Procedural motion"; }
inline const char* LabelGaitAmplitude() { return japanese ? "歩幅###Gait amplitude" : "Gait amplitude###Gait amplitude"; }
inline const char* LabelMoveCharacterInertia() { return japanese ? "キャラ移動（慣性）###Move character (inertia)" : "Move character (inertia)###Move character (inertia)"; }
inline const char* LabelCharacterDirection() { return japanese ? "キャラの向き###Character direction" : "Character direction###Character direction"; }
inline const char* LabelOrbitCamera() { return japanese ? "カメラ旋回###Orbit camera" : "Orbit camera###Orbit camera"; }
inline const char* LabelCameraPitch() { return japanese ? "カメラ上下角###Camera pitch" : "Camera pitch###Camera pitch"; }
inline const char* LabelCameraDistance() { return japanese ? "カメラ距離###Camera distance" : "Camera distance###Camera distance"; }
inline const char* LabelCameraTargetHeight() { return japanese ? "注視点の高さ###Camera target height" : "Camera target height###Camera target height"; }
inline const char* LabelFollowCharacterCamera() { return japanese ? "キャラ追従###Follow character camera" : "Follow character camera###Follow character camera"; }
inline const char* TextIdle0walk0run0() { return japanese ? "待機\0歩行\0走行\0" : "Idle\0Walk\0Run\0"; }
inline const char* LabelPhysicsEnabled() { return japanese ? "物理演算###Physics enabled" : "Physics enabled###Physics enabled"; }
inline const char* LabelResetCloth() { return japanese ? "布をリセット###Reset cloth" : "Reset cloth###Reset cloth"; }
inline const char* LabelColliderDisplay() { return japanese ? "衝突形状###Collider display" : "Collider display###Collider display"; }
inline const char* LabelParticleDisplay() { return japanese ? "粒子表示###Particle display" : "Particle display###Particle display"; }
inline const char* LabelConstraintDisplay() { return japanese ? "拘束表示###Constraint display" : "Constraint display###Constraint display"; }
inline const char* LabelCollisionSampleDisplay() { return japanese ? "衝突サンプル表示###Collision Sample display" : "Collision Sample display###Collision Sample display"; }
inline const char* LabelEnabled() { return japanese ? "有効###Enabled" : "Enabled###Enabled"; }
inline const char* LabelGravity() { return japanese ? "重力###Gravity" : "Gravity###Gravity"; }
inline const char* LabelDamping() { return japanese ? "減衰###Damping" : "Damping###Damping"; }
inline const char* LabelMaxSwingAngle() { return japanese ? "最大振れ角###Max swing angle" : "Max swing angle###Max swing angle"; }
inline const char* LabelConstraintIterations() { return japanese ? "拘束の反復回数###Constraint iterations" : "Constraint iterations###Constraint iterations"; }
inline const char* LabelStiffnessReturn() { return japanese ? "復元力###Stiffness / return" : "Stiffness / return###Stiffness / return"; }
inline const char* LabelSamplesPerSegment() { return japanese ? "区間のサンプル数###Samples per segment" : "Samples per segment###Samples per segment"; }
inline const char* LabelParticleManager() { return japanese ? "粒子管理###Particle Manager" : "Particle Manager###Particle Manager"; }
inline const char* LabelLifetimeMinMax() { return japanese ? "寿命（最小と最大）###LifeTime (Min/Max)" : "LifeTime (Min/Max)###LifeTime (Min/Max)"; }
inline const char* LabelScaleStart() { return japanese ? "開始倍率###Scale Start" : "Scale Start###Scale Start"; }
inline const char* LabelScaleEnd() { return japanese ? "終了倍率###Scale End" : "Scale End###Scale End"; }
inline const char* LabelVelocityBase() { return japanese ? "基本速度###Velocity Base" : "Velocity Base###Velocity Base"; }
inline const char* LabelVelocityVariance() { return japanese ? "速度のばらつき###Velocity Variance" : "Velocity Variance###Velocity Variance"; }
inline const char* LabelStartColor() { return japanese ? "開始色###Start Color" : "Start Color###Start Color"; }
inline const char* LabelEndColor() { return japanese ? "終了色###End Color" : "End Color###End Color"; }

// Unknown UI text passes through unchanged.
inline const char* Translate(const char* english) {
    if (!japanese) return english;
    const std::string_view key(english);
    if (key == "Position (m), rotation (deg). Ctrl + click to type.") return "位置（m）・回転（度）　Ctrl＋クリックで数値入力";
    if (key == "Restore the last saved value.") return "前回保存した値に戻します。";
    if (key == "Model Scale") return "モデル倍率";
    if (key == "Position X") return "位置 X";
    if (key == "Position Y") return "位置 Y";
    if (key == "Position Z") return "位置 Z";
    if (key == "Rotation X") return "回転 X";
    if (key == "Rotation Y") return "回転 Y";
    if (key == "Rotation Z") return "回転 Z";
    if (key == "Saved") return "保存済み";
    if (key == "Search weapons") return "武器を検索";
    if (key == "Settings") return "設定";
    if (key == "Weapon Preview") return "武器プレビュー";
    if (key == "Parameters") return "パラメーター";
    if (key == "Summary") return "概要";
    if (key == "Enemy Editor") return "敵エディター";
    if (key == "Weapon Editor") return "武器エディター";
    return english;
}
inline void LeftHandToReloadGripHint() { Hint("値を上げると左手が装填位置に近づきます。", "Blend the left hand toward the reload grip."); }
inline void DamagePelletHint() { Hint("射撃後、次の射撃までの待ち時間です。", "Delay before the next shot."); }
inline void HipSpreadDegreesHint() { Hint("照準時の弾道のばらつきです。大きいほど広がります。", "Higher values widen aimed spread."); }
inline void FrictionHint() { Hint("接地時の滑りにくさです。", "Resistance to sliding on contact."); }
inline void LockAssignedFacesHint() { Hint("割り当て済みの面を編集から保護します。", "Protect assigned faces from edits."); }
inline void RayCountHint() { Hint("反射点の探索に使うレイの本数です。", "Rays used to find bounce points."); }
inline void ShortSmokeCountScaleHint() { Hint("通常煙の粒子数に掛ける倍率です。", "Multiplier for normal smoke particle count."); }
inline const char* LabelReadAgain() { return japanese ? "再読込###Reload" : "Reload###Reload"; }
}
