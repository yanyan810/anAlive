#pragma once
#include "GameApp.h"
#include <cstdint>
#include "scene/Main/GameScene.h"
#include "DirectXTex.h"
#include "ImGuiManager.h"
#include "Input.h"
#include <fstream>
#include <stdexcept>

inline void RunWeaponReloadRuntimeTests(yanEngine::GameApp& app) {
    std::string fixture="rifle";
    const auto check=[&](bool value,const char* message) { if (!value) throw std::runtime_error(fixture+": "+message); };
    const auto draw=[&] {
#ifdef USE_IMGUI
        app.ImGui()->Begin();
#endif
        app.Draw();
    };
    const auto capture=[&](const std::filesystem::path& name) {
        draw();
        auto* dx=app.Dx();
        dx->WaitForGPU();
        DirectX::ScratchImage image;
        const auto* offscreen=app.Render()->GetOffscreen();
        const auto state=offscreen->GetState();
        check(SUCCEEDED(DirectX::CaptureTexture(dx->GetCommandQueue(),offscreen->GetResource(),false,
            image,state,state)),"Reload capture readback failed");
        const auto path=std::filesystem::path("generated/weapon-reload-tests")/name;
        check(SUCCEEDED(DirectX::SaveToWICFile(*image.GetImage(0,0,0),DirectX::WIC_FLAGS_NONE,
            DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG),path.c_str())),"Reload capture save failed");
    };
    const auto verifyRig=[&](const GameScene& scene,size_t partCount=3,std::string_view profile="white") {
        const auto& rig=scene.reloadRig_;
        check(rig.loadedArmProfile_==profile && rig.poseValid_ && rig.armModel_ && rig.arms_->HasSkinningModel(),
            "The selected first-person model did not apply its IK pose");
        const bool ema=profile=="ema";
        const auto& meshes=rig.arms_->GetModel()->GetModelData().meshes;
        const auto* skeleton=rig.arms_->GetSkeleton();
        if (ema) {
            check(rig.armModel_->sourcePath=="resources/ema/SakurabaEma_ByPOWER.pmx" && skeleton->joints.size()>100,
                "EMA did not retain its original source skeleton");
            check(meshes.size()==3 && std::none_of(meshes.begin(),meshes.end(),[](const auto& mesh) {
                return !mesh.skinned || mesh.name.find("Face")!=std::string::npos || mesh.name.find("Hair")!=std::string::npos;
            }),"EMA view mesh included non-arm materials");
        } else {
            check(rig.armModel_->sourcePath=="resources/enemy/boss/normal.enemy.json" && skeleton->joints.size()==9 &&
                meshes.size()==2 && meshes[0].name=="RightArm" && meshes[1].name=="LeftArm" &&
                meshes[0].indexCount==86*3 && meshes[1].indexCount==86*3 && rig.fingerCurls_[0]==0 && rig.fingerCurls_[1]==0,
                "White humanoid did not reuse the two Normal arm surfaces and fingerless chain");
        }
        check(rig.partMeshes_.size()==partCount && rig.movingParts_.size()==1,"Moving part material meshes were not separated");
        for (size_t side=0;side<rig.poses_.size();++side) {
            const auto& pose=rig.poses_[side];
            const auto& arm=rig.armModel_->arms[side];
            check(std::abs(StageLength(pose.elbow-pose.shoulder)-arm.upperLength*rig.armScale_)<.0001f &&
                std::abs(StageLength(pose.wrist-pose.elbow)-arm.lowerLength*rig.armScale_)<.0001f,"EMA arm stretched beyond its configured scale");
            check(StageLength(pose.wrist-rig.targets_[side])<.004f,"Default target escaped IK reach");
            check(arm.fingers.size()==(ema ? 15u : 0u),"Unexpected finger mapping");
            const auto& wrist=skeleton->joints[arm.wrist].name;
            const auto worldPosition=StagePoint({},rig.arms_->GetJointWorldMatrix(wrist));
            check(StageLength(StagePoint(worldPosition,scene.camera_.GetViewMatrix())-pose.wrist)<.0002f,"EMA wrist missed the solved target");
        }
    };
    const auto sameMatrix=[](const yanEngine::Matrix4x4& a,const yanEngine::Matrix4x4& b) {
        for (size_t row=0;row<4;++row) for (size_t col=0;col<4;++col)
            if (std::abs(a.m[row][col]-b.m[row][col])>.0001f) return false;
        return true;
    };
    const auto partIsSeated=[&](const GameScene& scene) {
        const auto& rig=scene.reloadRig_;
        const auto& moving=rig.movingParts_.front();
        const auto bind=rig.boundModel_->GetNodeWorldMatrix(rig.boundModel_->GetMeshOwnerNodeIndex(rig.partMeshes_.front()));
        return sameMatrix(moving.object->GetWorldMatrix(),bind*scene.heldWeaponVisual_->GetWorldMatrix());
    };
    struct WeaponFixture { const char* id; size_t partCount; float magazineProgress; };
    const WeaponFixture weapons[]={{"burst_rifle",3,.46f},{"smg",3,.46f},{"auto_shotgun",3,.49f},{"Revolver",3,0}};
    const auto sampleTime=[](const WeaponDefinition& weapon,float magazineProgress) {
        return weapon.reloadMode==WeaponReloadMode::kPerRound ?
            weapon.reloadStartTime+.44f*weapon.reloadPerRoundTime : weapon.reloadTime*magazineProgress;
    };

#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
    app.Scenes().Change(app,"Showroom");
    auto* showroom=dynamic_cast<GameScene*>(app.Scenes().Current());
    check(showroom && showroom->showroom_ && showroom->stageLoaded_,"Showroom failed to load");
    auto& editor=showroom->weaponEditor_;
    check(editor.model_.Open("resources/Data/weapons.json",showroom->LevelPath()),"Weapon Editor failed to open");
    const auto rifleEntry=std::find_if(editor.model_.entries.begin(),editor.model_.entries.end(),
        [](const auto& entry) { return entry.value.id=="rifle"; });
    check(rifleEntry!=editor.model_.entries.end(),"Rifle missing in Weapon Editor");
    editor.selected_=static_cast<int>(rifleEntry-editor.model_.entries.begin());
    showroom->UpdateWeaponPreview(0);
    capture("showroom-white-rifle-held.png");
    verifyRig(*showroom);
    auto& editedView=*rifleEntry->value.shotEffects;
    const auto savedView=editedView;
    // Editor-persisted hand fitting may predate a change in display scale.
    const float referenceScale=rifleEntry->value.reloadMotion->gripReferenceScale;
    const auto checkDraft=[&](const char* file) {
        showroom->UpdateWeaponPreview(0);
        capture(file);
        verifyRig(*showroom);
        const auto& rig=showroom->reloadRig_;
        for (size_t side=0;side<2;++side) {
            const auto& contact=rig.contacts_[side];
            const float expected=StageLength(contact.wrist-contact.surface)*referenceScale;
            check(expected>.0001f && std::abs(StageLength(rig.poses_[side].wrist-rig.grips_[side])-expected)<.0003f,
                "Edited grip lost wrist contact");
        }
    };
    editedView.modelScale=.4526f;
    checkDraft("showroom-rifle-scale-only.png");
    editedView.viewOffset={.42f,-.12f,.52f};
    editedView.modelRotationDegrees={6,-8,4};
    checkDraft("showroom-rifle-expanded.png");
    editedView.modelScale=.22f;
    editedView.viewOffset={.12f,-.09f,.39f};
    editedView.modelRotationDegrees={-7,9,-5};
    checkDraft("showroom-rifle-reduced.png");
    editedView=savedView;
    editor.reloadPreviewWeapon_="rifle";
    editor.reloadPreviewPlaying_=true;
    editor.showReloadTargets_=editor.showReloadBones_=true;
    showroom->UpdateWeaponPreview(rifleEntry->value.reloadTime*.49f);
    check(std::abs(editor.ReloadPreviewProgress()-.49f)<.0001f,"Showroom reload preview did not advance");
    editor.reloadPreviewPlaying_=false;
    showroom->UpdateWeaponPreview(.5f);
    check(std::abs(editor.ReloadPreviewProgress()-.49f)<.0001f,"Paused Showroom preview advanced");
    capture("showroom-white-rifle-extraction.png");
    verifyRig(*showroom);
    const auto whiteWorld=showroom->weaponPreview_->GetWorldMatrix();
    const auto whiteRightWrist=showroom->reloadRig_.wristMatrices_[0];
    editor.model_.armProfileId="ema";
    capture(L"showroom-extraction.png");
    verifyRig(*showroom,3,"ema");
    check(sameMatrix(whiteWorld,showroom->weaponPreview_->GetWorldMatrix()) &&
        !sameMatrix(whiteRightWrist,showroom->reloadRig_.wristMatrices_[0]),"Arm selection changed the weapon pose or reused the wrong fitting");
    auto& draft=*rifleEntry->value.reloadMotion;
    const auto firstShoulder=showroom->reloadRig_.poses_[0].shoulder;
    const auto weaponBefore=showroom->weaponPreview_->GetWorldMatrix();
    const auto wristBefore=showroom->reloadRig_.wristMatrices_[0];
    draft.rightShoulderOffset.x+=.02f;
    draft.rightFingerGrip=.2f;
    draft.armScale+=.07f;
    draft.rightWristCorrectionDegrees.z+=25.f;
    capture(L"showroom-shoulder-adjusted.png");
    check(std::abs(showroom->reloadRig_.poses_[0].shoulder.x-firstShoulder.x-.02f)<.0001f &&
        showroom->reloadRig_.fingerCurls_[0]==.2f && showroom->reloadRig_.armScale_==draft.armScale,
        "Preview did not apply shoulder, scale and finger adjustments");
    const yanEngine::Vector3 wristDirection{.05f,0,0};
    const auto& wristAfter=showroom->reloadRig_.wristMatrices_[0];
    check(StageLength((StagePoint(wristDirection,wristAfter)-StagePoint({},wristAfter))-
        (StagePoint(wristDirection,wristBefore)-StagePoint({},wristBefore)))>.01f,"Preview did not apply wrist correction");
    const auto& weaponAfter=showroom->weaponPreview_->GetWorldMatrix();
    for (size_t row=0;row<4;++row) for (size_t col=0;col<4;++col)
        check(std::abs(weaponBefore.m[row][col]-weaponAfter.m[row][col])<.00001f,"Arm fitting moved the weapon transform");
    editor.ResetReloadPreview();
    showroom->UpdateWeaponPreview(0);
    capture(L"showroom-held.png");
    check(editor.ReloadPreviewProgress()==0,"Showroom reset failed");
    editor.model_.armProfileId.clear();
    for (const auto& [id,partCount,progress]:weapons) {
        fixture=id;
        const auto entry=std::find_if(editor.model_.entries.begin(),editor.model_.entries.end(),
            [id](const auto& e) { return e.value.id==id; });
        check(entry!=editor.model_.entries.end(),"No editor entry");
        const auto& weapon=entry->value;
        editor.selected_=static_cast<int>(entry-editor.model_.entries.begin());
        showroom->UpdateWeaponPreview(0);
        editor.reloadPreviewPlaying_=true;
        const float sample=sampleTime(weapon,progress);
        showroom->UpdateWeaponPreview(sample);
        capture("showroom-"+fixture+"-reload.png");
        verifyRig(*showroom,partCount);
        WeaponRuntime runtime;
        check(runtime.Equip(weapon),"Showroom timing fixture could not equip");
        const int rounds=weapon.reloadMode==WeaponReloadMode::kPerRound ? editor.PreviewReloadRounds(weapon) : 1;
        for (int32_t i=0;i<rounds;++i) { check(runtime.TryFire(),"Cannot prepare reload preview"); if (i+1<rounds) runtime.Update(1); }
        check(runtime.StartReload(),"Cannot start reload timing fixture");
        runtime.Update(sample);
        const auto preview=SampleWeaponReload(*weapon.reloadMotion,editor.ReloadPreviewPlayback(weapon));
        const auto actual=SampleWeaponReload(*weapon.reloadMotion,runtime.ReloadPlayback());
        check(sameMatrix(preview.part.Matrix(),actual.part.Matrix()) && sameMatrix(preview.weapon.Matrix(),actual.weapon.Matrix()) &&
            StageLength(preview.leftHandOffset-actual.leftHandOffset)<.0001f,"Showroom and gameplay sampled different poses");
        editor.ResetReloadPreview();
        showroom->UpdateWeaponPreview(0);
        draw();
        verifyRig(*showroom,partCount);
    }
#endif

    fixture="rifle";
    app.Scenes().Register("ReloadStageTest",[] {
        auto scene=std::make_unique<GameScene>(false,"stage03");
        scene->SetStartSequenceEnabled(false);
        return scene;
    });
    app.Scenes().Change(app,"ReloadStageTest");
    auto* game=dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && game->stageLoaded_,"Reload test stage failed to load");
    const auto* rifle=game->weapons_.Find("rifle");
    check(rifle && rifle->reloadMotion,"Rifle motion was not loaded");
    {
        yanEngine::Input input;
        auto definition=*rifle;
        definition.magazineSize=2;
        WeaponRuntime weapon;
        check(weapon.Equip(definition) && weapon.TryFire(),"Could not prepare fire-to-reload fixture");
        weapon.Update(definition.fireInterval);
        game->player_.RestoreWeaponForDebug(weapon);
        input.leftMouseDown_=true;
        check(game->player_.UpdateShooting(input,0,true,true)==1 && !game->player_.CurrentWeapon().Reloading(),
            "Fire did not shoot the last loaded round");

        game->player_.RestoreWeaponForDebug(weapon);
        input.leftMouseDown_=false;
        input.keys_[DIK_R]=0x80;
        game->player_.UpdateShooting(input,0,true,true);
        check(game->player_.CurrentWeapon().Reloading(),"R did not reload a partially loaded weapon");

        check(weapon.TryFire(),"Could not empty fire-to-reload fixture");
        game->player_.RestoreWeaponForDebug(weapon);
        input.keys_[DIK_R]=0;
        input.keys_[DIK_LCONTROL]=0x80;
        game->player_.UpdateShooting(input,0,true,true);
        check(!game->player_.CurrentWeapon().Reloading(),"Crouch triggered a reload");
        input.keys_[DIK_LCONTROL]=0;
        input.leftMouseDown_=input.prevLeftMouseDown_=true;
        game->player_.UpdateShooting(input,0,true,true);
        check(!game->player_.CurrentWeapon().Reloading(),"Holding fire triggered a reload without a new press");
        input.prevLeftMouseDown_=false;
        game->player_.UpdateShooting(input,0,true,false);
        game->player_.UpdateShooting(input,0,false,true);
        check(!game->player_.CurrentWeapon().Reloading(),"Fire triggered a reload while an input was disabled");
        check(game->player_.UpdateShooting(input,0,true,true)==0 && game->player_.CurrentWeapon().Reloading(),
            "Fire did not start a reload on an empty weapon");
        input.leftMouseDown_=false;
        game->player_.UpdateShooting(input,definition.reloadTime+.01f,true,true);
        check(game->player_.CurrentWeapon().Magazine()==2 && !game->player_.CurrentWeapon().Reloading(),
            "Fire-to-reload did not complete on the normal timeline");

        definition.magazineSize=1;
        definition.reserveAmmo=0;
        check(weapon.Equip(definition) && weapon.TryFire(),"Could not prepare empty reserve fixture");
        game->player_.RestoreWeaponForDebug(weapon);
        input.leftMouseDown_=true;
        game->player_.UpdateShooting(input,0,true,true);
        check(!game->player_.CurrentWeapon().Reloading(),"Fire reloaded a weapon with no reserve");
    }
    game->player_.RefreshVisuals();
    WeaponRuntime runtime;
    check(runtime.Equip(*rifle) && runtime.TryFire() && runtime.StartReload(),"Could not start reload");
    game->player_.RestoreWeaponForDebug(runtime);
    float previous=0;
    yanEngine::Vector3 previousLeftPlane{};
    const std::pair<float,const wchar_t*> snapshots[]={{0.f,L"01-held.png"},{.235f,L"01b-transfer.png"},{.31f,L"02-grip.png"},
        {.49f,L"03-extracted.png"},{.56f,L"04-hidden.png"},{.66f,L"05-replacement.png"},{.81f,L"06-inserted.png"},{1.001f,L"07-ready.png"}};
    for (const auto& [progress,name]:snapshots) {
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
        if (progress==.31f || progress==.81f) {
            auto crouch=game->player_.CaptureDebug();
            crouch.motion.crouched=progress==.31f;
            crouch.motion.crouchBlend=crouch.motion.crouched ? 1.0f : 0.0f;
            crouch.transform.rotate.x=crouch.motion.crouched ? .18f : 0.0f;
            game->player_.RestoreDebug(crouch);
            check(game->player_.IsCrouched()==crouch.motion.crouched,"Crouched reload fixture failed");
        }
#endif
        game->UpdateCombat(app,(progress-previous)*rifle->reloadTime,false);
        capture(name);
        verifyRig(*game);
        const auto& left=game->reloadRig_.poses_[1];
        if (progress==0.f) {
            check(left.wrist.y<-.13f && left.elbow.y<left.wrist.y-.08f,
                "Held rifle must be supported by a lowered left arm");
        } else {
            check(StageDot(previousLeftPlane,left.planeNormal)>.4f,"Left elbow plane flipped over during reload");
        }
        previousLeftPlane=left.planeNormal;
        if (progress==.49f || progress==.66f) {
            const auto& wrist=game->reloadRig_.targets_[1];
            check(wrist.y*game->camera_.GetProjectionMatrix().m[1][1]/wrist.z>-.92f,
                "Magazine hand left the viewport during the exchange");
        }
        const auto& held=game->player_.CurrentWeapon();
        if (progress<1) check(held.Reloading() && held.Magazine()==rifle->magazineSize-1,"Rounds transferred before reload finished");
        previous=progress;
    }
    const auto& held=game->player_.CurrentWeapon();
    check(!held.Reloading() && held.Magazine()==rifle->magazineSize && held.Reserve()==rifle->reserveAmmo-1,
        "Rounds did not transfer at reload completion");

    const auto readyWrist=game->reloadRig_.poses_[0].wrist;
    WeaponShotTimes shot;
    shot.Add(0);
    std::array<yanEngine::Vector3,1> muzzle{};
    game->UpdateWeaponEffects(.012f,shot,muzzle);
    capture(L"08-recoil.png");
    verifyRig(*game);
    check(StageLength(game->reloadRig_.poses_[0].wrist-readyWrist)>.004f,"EMA hand did not follow recoil");

    const auto beforeJump=game->player_.GetTransform();
    game->player_.SetStage(&game->level_.EditCollision(),beforeJump.translate+yanEngine::Vector3{0,.7f,0},beforeJump.rotate);
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    auto airborne=game->player_.CaptureDebug();
    airborne.motion.verticalSpeed=3.0f;
    game->player_.RestoreDebug(airborne);
#endif
    game->player_.Update(*app.GetInput(),1.f/60);
    capture(L"09-airborne.png");
    verifyRig(*game);
    check(game->player_.GetTransform().translate.y>beforeJump.translate.y+.5f && !game->player_.IsGrounded(),
        "Airborne fixture failed");

    auto interrupted=held;
    check(interrupted.TryFire() && interrupted.StartReload(),"Second reload did not start");
    interrupted.Update(rifle->reloadTime*.55f);
    game->player_.RestoreWeaponForDebug(interrupted);
    const auto* sub=game->weapons_.Find("pistol");
    check(sub && game->player_.EquipWeapon(*sub),"Weapon replacement failed");
    capture(L"10-swapped.png");
    check(!game->reloadRig_.poseValid_ && !game->player_.CurrentWeapon().Reloading(),"Previous reload survived weapon replacement");
    game->player_.RestoreWeaponForDebug(interrupted);
    game->BeginGameOver(app);
    check(!game->player_.CurrentWeapon().Reloading(),"Previous reload survived death");
    app.Scenes().Change(app,"ReloadStageTest");
    game=dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && !game->reloadRig_.poseValid_ && !game->player_.CurrentWeapon().Reloading(),"Previous reload survived Restart");
    for (const auto& [id,partCount,progress]:weapons) {
        fixture=id;
        const auto* weapon=game->weapons_.Find(id);
        check(weapon && weapon->reloadMotion && weapon->shotEffects,"Reload data was not loaded");
        const bool perRound=weapon->reloadMode==WeaponReloadMode::kPerRound;
        const auto prepare=[&] {
            WeaponRuntime result;
            check(result.Equip(*weapon),"Cannot equip reload fixture");
            const int missing=perRound ? 3 : 1;
            for (int32_t i=0;i<missing;++i) { check(result.TryFire(),"Cannot prepare reload fixture"); if (i+1<missing) result.Update(1); }
            check(result.StartReload(),"Cannot start reload fixture");
            return result;
        };
        auto reloading=prepare();
        game->player_.RestoreWeaponForDebug(reloading);
        capture(fixture+"-01-held.png");
        verifyRig(*game,partCount);
        auto& rig=game->reloadRig_;
        const auto neutral=game->heldWeaponVisual_->GetWorldMatrix()*game->camera_.GetViewMatrix();
        const auto readyArms=rig.poses_;
        check(partIsSeated(*game),"Held part did not include its glTF bind transform");
        const float sample=sampleTime(*weapon,progress);
        game->UpdateCombat(app,sample,false);
        capture(fixture+"-02-reload.png");
        verifyRig(*game,partCount);
        check(StageLength(rig.poses_[1].wrist-readyArms[1].wrist)>.015f &&
            !partIsSeated(*game),"Reload did not move the left hand and part");
        const float duration=perRound ? weapon->reloadStartTime+2*weapon->reloadPerRoundTime+weapon->reloadEndTime :
            weapon->reloadTime;
        game->UpdateCombat(app,duration-sample+.001f,false);
        capture(fixture+"-03-ready.png");
        verifyRig(*game,partCount);
        check(!game->player_.CurrentWeapon().Reloading() &&
            game->player_.CurrentWeapon().Magazine()==weapon->magazineSize,"Reload did not finish");
        check(sameMatrix(neutral,game->heldWeaponVisual_->GetWorldMatrix()*game->camera_.GetViewMatrix()) &&
            partIsSeated(*game),"Ready weapon or part did not reset");

        const auto equipped=game->player_.CurrentWeapon();
        game->UpdateWeaponEffects(weapon->shotEffects->recoil.kickTime,shot,muzzle);
        draw();
        verifyRig(*game,partCount);
        for (size_t side=0;side<readyArms.size();++side)
            check(StageLength(rig.poses_[side].wrist-readyArms[side].wrist)>.003f,"EMA hand did not follow recoil");

        auto repeat=equipped;
        check(repeat.TryFire() && repeat.StartReload(),"Second reload did not start");
        if (perRound) {
            repeat.Update(weapon->reloadStartTime+.03f);
            check(repeat.Reloading() && repeat.TryFire(),"Per-round reload did not interrupt on fire");
            game->player_.RestoreWeaponForDebug(repeat);
            capture(fixture+"-04-interrupted.png");
            verifyRig(*game,partCount);
            check(partIsSeated(*game),"Cylinder remained open");
        }
        reloading.Update(sample);
        game->player_.RestoreWeaponForDebug(reloading);
        const auto* replacement=game->weapons_.Find("rifle");
        check(replacement && game->player_.EquipWeapon(*replacement),"Could not swap mid-reload");
        draw();
        verifyRig(*game);
        check(!game->player_.CurrentWeapon().Reloading() && rig.boundModel_==game->heldWeaponVisual_->GetModel() &&
            partIsSeated(*game),"Old part or motion survived the swap");
        game->player_.RestoreWeaponForDebug(reloading);
        game->BeginGameOver(app);
        draw();
        check(!game->player_.CurrentWeapon().Reloading() && !rig.poseValid_,"Arms or reload survived death");
        app.Scenes().Change(app,"ReloadStageTest");
        game=dynamic_cast<GameScene*>(app.Scenes().Current());
        check(game && !game->reloadRig_.poseValid_ && !game->player_.CurrentWeapon().Reloading(),"Previous reload survived Restart");
    }
    fixture="model switch";
    rifle=game->weapons_.Find("rifle");
    check(rifle && game->player_.EquipWeapon(*rifle),"Could not equip rifle for the model switch");
    auto switching=game->player_.CurrentWeapon();
    check(switching.TryFire() && switching.StartReload(),"Could not start switch fixture");
    switching.Update(rifle->reloadTime*.49f);
    game->player_.RestoreWeaponForDebug(switching);
    draw();
    verifyRig(*game);
    const auto bodyBefore=game->heldWeaponVisual_->GetWorldMatrix();
    const auto partBefore=game->reloadRig_.movingParts_.front().object->GetWorldMatrix();
    const auto definitionsPath="resources/Data/weapons.json";
    const auto draftPath="generated/weapon-reload-tests/profile-test.json";
    std::ifstream definitionsFile(definitionsPath);
    auto definitions=nlohmann::json::parse(definitionsFile);
    definitions["armProfile"]="ema";
    std::ofstream(draftPath)<<definitions;
    const bool selectedEma=game->weapons_.ReloadForEditor(draftPath,game->LevelPath());
    std::filesystem::remove(draftPath);
    check(selectedEma,"Could not select EMA in gameplay configuration");
    capture("rifle-ema-extraction.png");
    verifyRig(*game,3,"ema");
    check(sameMatrix(bodyBefore,game->heldWeaponVisual_->GetWorldMatrix()) &&
        sameMatrix(partBefore,game->reloadRig_.movingParts_.front().object->GetWorldMatrix()),"Switching profiles changed the shared reload pose");
    check(game->weapons_.ReloadForEditor(definitionsPath,game->LevelPath()),"Could not restore the white profile");
    draw();
    verifyRig(*game);
    std::ofstream("generated/weapon-reload-tests/result.txt")<<"PASS: five white humanoid rigs, EMA switching, shared moving meshes and phases, ready/reload/recoil, Showroom parity (Debug), fire-to-reload, ammo, interruption, swap, death and Restart.\n";
}
