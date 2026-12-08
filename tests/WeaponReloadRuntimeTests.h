#pragma once
#include "GameApp.h"
#include "scene/Main/GameScene.h"
#include "DirectXTex.h"
#include "ImGuiManager.h"
#include <fstream>
#include <stdexcept>

inline void RunWeaponReloadRuntimeTests(YanEngine::GameApp& app) {
    const auto check=[](bool value,const char* message) { if (!value) throw std::runtime_error(message); };
    const auto capture=[&](const wchar_t* name) {
#ifdef USE_IMGUI
        app.ImGui()->Begin();
#endif
        app.Draw();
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
    const auto verifyRig=[&](const GameScene& scene) {
        const auto& rig=scene.reloadRig_;
        check(rig.poseValid_ && rig.armModel_ && rig.arms_->HasSkinningModel() &&
            rig.armModel_->sourcePath=="resources/ema/SakurabaEma_ByPOWER.pmx" && rig.arms_->GetSkeleton()->joints.size()>100,
            "First-person arms did not retain EMA's source skeleton");
        const auto& meshes=rig.arms_->GetModel()->GetModelData().meshes;
        check(meshes.size()==3 && std::none_of(meshes.begin(),meshes.end(),[](const auto& mesh) {
            return !mesh.skinned || mesh.name.find("Face")!=std::string::npos || mesh.name.find("Hair")!=std::string::npos;
        }),"View mesh included non-arm materials");
        check(rig.partMeshes_.size()==3,"The three rifle magazine material meshes were not separated");
        for (size_t side=0;side<rig.poses_.size();++side) {
            const auto& pose=rig.poses_[side];
            const auto& arm=rig.armModel_->arms[side];
            check(std::abs(StageLength(pose.elbow-pose.shoulder)-arm.upperLength*rig.armScale_)<.0001f &&
                std::abs(StageLength(pose.wrist-pose.elbow)-arm.lowerLength*rig.armScale_)<.0001f,"EMA arm stretched beyond its configured scale");
            check(StageLength(pose.wrist-rig.targets_[side])<.004f,"Default rifle target escaped IK reach");
            check(arm.fingers.size()==15,"EMA finger mapping was incomplete");
            const auto& wrist=rig.arms_->GetSkeleton()->joints[arm.wrist].name;
            const auto worldPosition=StagePoint({},rig.arms_->GetJointWorldMatrix(wrist));
            check(StageLength(StagePoint(worldPosition,scene.camera_.GetViewMatrix())-pose.wrist)<.0002f,"EMA wrist missed the solved target");
        }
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
    editor.reloadPreviewWeapon_="rifle";
    editor.reloadPreviewPlaying_=true;
    editor.showReloadTargets_=editor.showReloadBones_=true;
    showroom->UpdateWeaponPreview(rifleEntry->value.reloadTime*.49f);
    check(std::abs(editor.ReloadPreviewProgress()-.49f)<.0001f,"Showroom reload preview did not advance");
    editor.reloadPreviewPlaying_=false;
    showroom->UpdateWeaponPreview(.5f);
    check(std::abs(editor.ReloadPreviewProgress()-.49f)<.0001f,"Paused Showroom preview advanced");
    capture(L"showroom-extraction.png");
    verifyRig(*showroom);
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
    const YanEngine::Vector3 wristDirection{.05f,0,0};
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
#endif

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
    game->player_.RefreshVisuals();
    WeaponRuntime runtime;
    check(runtime.Equip(*rifle) && runtime.TryFire() && runtime.StartReload(),"Could not start reload");
    game->player_.RestoreWeaponForDebug(runtime);
    float previous=0;
    YanEngine::Vector3 previousLeftPlane{};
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
    std::array<YanEngine::Vector3,1> muzzle{};
    game->UpdateWeaponEffects(.012f,shot,muzzle);
    capture(L"08-recoil.png");
    verifyRig(*game);
    check(StageLength(game->reloadRig_.poses_[0].wrist-readyWrist)>.004f,"EMA hand did not follow recoil");

    const auto beforeJump=game->player_.GetTransform();
    game->player_.SetStage(&game->level_.collision,beforeJump.translate+YanEngine::Vector3{0,.7f,0},beforeJump.rotate);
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
    const auto* sub=game->weapons_.Find("Revolver");
    check(sub && game->player_.EquipWeapon(*sub),"Weapon replacement failed");
    capture(L"10-swapped.png");
    check(!game->reloadRig_.poseValid_ && !game->player_.CurrentWeapon().Reloading(),"Previous reload survived weapon replacement");
    game->player_.RestoreWeaponForDebug(interrupted);
    game->BeginGameOver(app);
    check(!game->player_.CurrentWeapon().Reloading(),"Previous reload survived death");
    app.Scenes().Change(app,"ReloadStageTest");
    game=dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && !game->reloadRig_.poseValid_ && !game->player_.CurrentWeapon().Reloading(),"Previous reload survived Restart");
    std::ofstream("generated/weapon-reload-tests/result.txt")<<"PASS: EMA arm fitting, low support pose, elbow continuity, wrist correction, editor preview (Debug), weapon transform isolation, recoil, airborne, reload, ammo, swap, death and Restart.\n";
}
