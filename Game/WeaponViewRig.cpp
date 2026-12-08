#include "WeaponViewRig.h"
#include "GameApp.h"
#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
YanEngine::Vector3 TranslationOf(const YanEngine::Matrix4x4& m) { return {m.m[3][0],m.m[3][1],m.m[3][2]}; }

YanEngine::Matrix4x4 RemoveScale(const YanEngine::Matrix4x4& transform) {
    auto matrix = transform;
    for (size_t row=0;row<3;++row) {
        const auto axis=YanEngine::Matrix4x4::Normalize(YanEngine::Vector3{matrix.m[row][0],matrix.m[row][1],matrix.m[row][2]});
        matrix.m[row][0]=axis.x; matrix.m[row][1]=axis.y; matrix.m[row][2]=axis.z;
    }
    return matrix;
}
}

bool WeaponViewRig::InitializeArms(YanEngine::GameApp& app,YanEngine::Camera& camera) {
    if (!armInitializationTried_) {
        armInitializationTried_=true;
        try {
            armModel_=FirstPersonArmModel::Load();
            arms_=std::make_unique<YanEngine::Object3d>();
            arms_->SetModel(armModel_->model);
            arms_->Initialize(app.ObjCom(),app.Dx());
            arms_->SetEnableLighting(1);
            arms_->SetShininess(18);
            arms_->SetPoseModifier([this](YanEngine::Model::Skeleton& pose,const YanEngine::Matrix4x4&,float) {
                armModel_->ApplyPose(pose,poses_,wristMatrices_,fingerCurls_,armScale_);
            });
        } catch (const std::exception& error) {
            arms_.reset();
            armModel_.reset();
            OutputDebugStringA((std::string("Player view rig: ")+error.what()+"\n").c_str());
        }
    }
    if (!arms_) return false;
    arms_->SetCamera(&camera);
    return true;
}

void WeaponViewRig::BindMovingPart(YanEngine::GameApp& app,YanEngine::Model& model,YanEngine::Camera& camera,const std::string& prefix) {
    if (boundModel_==&model && boundPrefix_==prefix) return;
    boundModel_=&model;
    boundPrefix_=prefix;
    partMeshes_.clear();
    if (prefix.empty() || model.HasSkinning()) return;
    std::vector<uint32_t> bodyMeshes;
    for (uint32_t i=0;i<model.GetMeshCount();++i) {
        const auto& node=model.GetNodeName(model.GetMeshOwnerNodeIndex(i));
        (node.starts_with(prefix) ? partMeshes_ : bodyMeshes).push_back(i);
    }
    if (bodyMeshes.empty()) partMeshes_.clear();
    if (partMeshes_.empty()) return;
    if (!movingPart_) {
        movingPart_=std::make_unique<YanEngine::Object3d>();
        movingPart_->Initialize(app.ObjCom(),app.Dx());
        movingPart_->SetEnableLighting(1);
        movingPart_->SetShininess(36);
    }
    movingPart_->SetCamera(&camera);
    movingPart_->SetModel(&model);
    movingPart_->SetHiddenMeshes(std::move(bodyMeshes));
}

YanEngine::Matrix4x4 WeaponViewRig::Draw(YanEngine::GameApp& app,YanEngine::Object3d& body,YanEngine::Camera& camera,const WeaponReloadMotion& motion,
    const YanEngine::Matrix4x4& baseWorld,float progress) {
    const auto reload=SampleWeaponReload(motion,progress);
    const auto& cameraWorld=camera.GetWorldMatrix();
    auto weapon=baseWorld*camera.GetViewMatrix();
    const auto origin=TranslationOf(weapon);
    weapon=weapon*YanEngine::Matrix4x4::Translation(origin*-1)*reload.weapon.Matrix()*YanEngine::Matrix4x4::Translation(origin);
    const auto part=reload.part.Matrix()*YanEngine::Matrix4x4::Translation(motion.partPivot);
    const auto world=weapon*cameraWorld;
    BindMovingPart(app,*body.GetModel(),camera,motion.movingMeshPrefix);
    body.SetHiddenMeshes(partMeshes_);
    body.SetWorldMatrixOverride(world);
    body.Update(0);
    body.Draw();
    if (!partMeshes_.empty() && reload.partVisible) {
        movingPart_->SetWorldMatrixOverride(YanEngine::Matrix4x4::Translation(motion.partPivot*-1)*part*world);
        movingPart_->Update(0);
        movingPart_->Draw();
    }
    if (!InitializeArms(app,camera)) return world;

    // Grip positions follow the weapon. Arm sizing and wrist corrections are
    // local to the hands and never enter the weapon or muzzle transforms.
    wristMatrices_[0]=ReloadTransform({{},motion.rightWristCorrectionDegrees}).Matrix()*
        RemoveScale(ReloadTransform(motion.rightGrip).Matrix()*weapon);
    const auto support=ReloadTransform(motion.leftSupport);
    const auto gripping=ReloadTransform(motion.leftReload);
    const auto gripPosition=StagePoint(gripping.position,part);
    const auto a=reload.part.rotation;
    const auto b=gripping.rotation;
    const YanEngine::Quaternion gripRotation{a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
        a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
    const float blend=reload.leftHandBlend;
    const ReloadPoseTransform left{support.position+(gripPosition-support.position)*blend,Slerp(support.rotation,gripRotation,blend)};
    const float clearanceEnvelope=4*blend*(1-blend);
    wristMatrices_[1]=ReloadTransform({{},motion.leftWristCorrectionDegrees}).Matrix()*
        RemoveScale(left.Matrix()*weapon)*YanEngine::Matrix4x4::Translation(motion.leftTransitionClearance*clearanceEnvelope);
    armScale_=motion.armScale;
    const YanEngine::Vector3 poles[]{motion.rightElbow,motion.leftElbow};
    const YanEngine::Vector3 shoulderOffsets[]{motion.rightShoulderOffset,motion.leftShoulderOffset};
    fingerCurls_={motion.rightFingerGrip,std::lerp(motion.leftSupportFingerGrip,motion.leftReloadFingerGrip,blend)};
    for (size_t i=0;i<2;++i) {
        auto& wrist=wristMatrices_[i];
        const auto& arm=armModel_->arms[i];
        targets_[i]=TranslationOf(wrist);
        poses_[i]=SolveArmIK(arm.shoulderPosition+shoulderOffsets[i],targets_[i],poles[i],
            arm.upperLength*armScale_,arm.lowerLength*armScale_);
        wrist.m[3][0]=poses_[i].wrist.x; wrist.m[3][1]=poses_[i].wrist.y; wrist.m[3][2]=poses_[i].wrist.z;
    }
    const float scale=armModel_->metersPerUnit*armScale_;
    arms_->SetWorldMatrixOverride(YanEngine::Matrix4x4::Scale({scale,scale,scale})*cameraWorld);
    arms_->Update(0);
    arms_->Draw();
    poseValid_=true;
    return world;
}

void WeaponViewRig::Reset() {
    poseValid_=false;
}

#ifdef USE_IMGUI
void WeaponViewRig::DrawDebug(const YanEngine::Camera& camera,const RECT& image,bool targets,bool bones) const {
    if (!poseValid_ || (!targets && !bones)) return;
    const ImVec2 min{static_cast<float>(image.left),static_cast<float>(image.top)};
    const ImVec2 max{static_cast<float>(image.right),static_cast<float>(image.bottom)};
    auto* draw=ImGui::GetWindowDrawList();
    draw->PushClipRect(min,max,true);
    const auto& p=camera.GetProjectionMatrix().m;
    const auto screen=[&](const YanEngine::Vector3& v) {
        return ImVec2{min.x+(max.x-min.x)*.5f*(1+v.x*p[0][0]/v.z),
            min.y+(max.y-min.y)*.5f*(1-v.y*p[1][1]/v.z)};
    };
    const auto line=[&](const YanEngine::Vector3& from,const YanEngine::Vector3& to,ImU32 color) {
        auto start = from;
        auto end = to;
        constexpr float clip=.105f;
        if (start.z<clip && end.z<clip) return;
        if (start.z<clip) start=start+(end-start)*((clip-start.z)/(end.z-start.z));
        if (end.z<clip) end=end+(start-end)*((clip-end.z)/(start.z-end.z));
        draw->AddLine(screen(start),screen(end),color,2);
    };
    const ImU32 colors[]{IM_COL32(255,200,83,255),IM_COL32(85,221,255,255)};
    for (size_t i=0;i<poses_.size();++i) {
        const auto& arm=poses_[i];
        if (bones) {
            line(arm.shoulder,arm.elbow,colors[i]); line(arm.elbow,arm.wrist,colors[i]);
            if (arm.elbow.z>.105f) draw->AddCircleFilled(screen(arm.elbow),4,colors[i]);
            if (arm.wrist.z>.105f) draw->AddCircleFilled(screen(arm.wrist),3,colors[i]);
        }
        if (targets && targets_[i].z>.105f) {
            draw->AddCircle(screen(targets_[i]),7,colors[i],12,2);
            const auto& wrist=wristMatrices_[i].m;
            line(targets_[i],targets_[i]+YanEngine::Vector3{wrist[2][0],wrist[2][1],wrist[2][2]}*.045f,colors[i]);
        }
    }
    draw->PopClipRect();
}
#endif
