#include "WeaponViewRig.h"
#include "GameApp.h"
#include <cstring>
#ifdef USE_IMGUI
#include "imgui.h"
#endif

namespace {
yanEngine::Vector3 TranslationOf(const yanEngine::Matrix4x4& m) { return {m.m[3][0],m.m[3][1],m.m[3][2]}; }

// Find the contact on the static body once per fitting, not per frame.
// The nearest point on a triangle is its plane projection or an edge point.
yanEngine::Vector3 GripSurface(const yanEngine::Model& model,const std::vector<uint32_t>& moving,
    const yanEngine::Vector3& wrist) {
    using V=yanEngine::Vector3;
    V result=wrist;
    float best=std::numeric_limits<float>::max();
    const auto consider=[&](V point) {
        const float squared=StageDot(point-wrist,point-wrist);
        if (squared<best) { best=squared; result=point; }
    };
    const auto edge=[&](V a,V b) {
        const auto ab=b-a;
        consider(a+ab*std::clamp(StageDot(wrist-a,ab)/std::max(StageDot(ab,ab),1e-15f),0.f,1.f));
    };
    const auto& data=model.GetModelData();
    for (uint32_t i=0;i<data.meshes.size();++i) {
        if (std::ranges::find(moving,i)!=moving.end()) continue;
        const auto& mesh=data.meshes[i];
        const auto vertex=[&](uint32_t index) {
            const auto& p=mesh.vertices[index].position;
            return V{p.x,p.y,p.z};
        };
        for (size_t j=mesh.startIndex;j+2<size_t(mesh.startIndex)+mesh.indexCount && j+2<data.indices.size();j+=3) {
            const auto ia=data.indices[j], ib=data.indices[j+1], ic=data.indices[j+2];
            if (std::max({ia,ib,ic})>=mesh.vertices.size()) continue;
            const auto a=vertex(ia), b=vertex(ib), c=vertex(ic);
            const auto ab=b-a, ac=c-a, ap=wrist-a;
            const float u=StageDot(ab,ab), v=StageDot(ac,ac), w=StageDot(ab,ac);
            const float det=u*v-w*w;
            const float s=v*StageDot(ab,ap)-w*StageDot(ac,ap);
            const float t=u*StageDot(ac,ap)-w*StageDot(ab,ap);
            if (det>1e-16f && s>=0 && t>=0 && s+t<=det) consider(a+ab*(s/det)+ac*(t/det));
            else { edge(a,b); edge(b,c); edge(c,a); }
        }
    }
    return result;
}

yanEngine::Matrix4x4 RemoveScale(const yanEngine::Matrix4x4& transform) {
    auto matrix = transform;
    for (size_t row=0;row<3;++row) {
        const auto axis=yanEngine::Matrix4x4::Normalize(yanEngine::Vector3{matrix.m[row][0],matrix.m[row][1],matrix.m[row][2]});
        matrix.m[row][0]=axis.x; matrix.m[row][1]=axis.y; matrix.m[row][2]=axis.z;
    }
    return matrix;
}
}

bool WeaponViewRig::InitializeArms(yanEngine::GameApp& app,yanEngine::Camera& camera,const WeaponArmProfile& profile) {
    if (loadedArmProfile_!=profile.id) {
        if (arms_) app.Dx()->WaitForGPU();
        arms_.reset();
        armModel_.reset();
        loadedArmProfile_=profile.id;
        try {
            armModel_=FirstPersonArmModel::Load(profile);
            arms_=std::make_unique<yanEngine::Object3d>();
            arms_->SetModel(armModel_->model);
            arms_->Initialize(app.ObjCom(),app.Dx());
            arms_->SetEnableLighting(armModel_->lightingMode);
            arms_->SetShininess(18);
            arms_->SetPoseModifier([this](yanEngine::Model::Skeleton& pose,const yanEngine::Matrix4x4&,float) {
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

void WeaponViewRig::BindMovingPart(yanEngine::GameApp& app,yanEngine::Model& model,yanEngine::Camera& camera,const std::string& prefix) {
    if (boundModel_==&model && boundPrefix_==prefix) return;
    contacts_={};
    boundModel_=&model;
    boundPrefix_=prefix;
    partMeshes_.clear();
    if (!prefix.empty() && !model.HasSkinning()) {
        for (uint32_t i=0;i<model.GetMeshCount();++i) {
            const auto& node=model.GetNodeName(model.GetMeshOwnerNodeIndex(i));
            if (node.starts_with(prefix)) partMeshes_.push_back(i);
        }
        if (partMeshes_.size()==model.GetMeshCount()) partMeshes_.clear();
    }

    // Static mesh draws consume the vertex positions as stored. Restore the
    // glTF bind transform for the moving geometry before applying the model-space pivot.
    struct BindGroup {
        yanEngine::Matrix4x4 bind;
        std::vector<uint32_t> meshes;
    };
    std::vector<BindGroup> groups;
    for (const auto mesh:partMeshes_) {
        const auto bind=model.GetNodeWorldMatrix(model.GetMeshOwnerNodeIndex(mesh));
        const auto group=std::ranges::find_if(groups,[&](const auto& candidate) {
            return std::memcmp(candidate.bind.m,bind.m,sizeof(bind.m))==0;
        });
        if (group==groups.end()) groups.push_back({bind,{mesh}});
        else group->meshes.push_back(mesh);
    }
    if (movingParts_.size()>groups.size()) app.Dx()->WaitForGPU();
    movingParts_.resize(groups.size());
    for (size_t j=0;j<groups.size();++j) {
        const auto& group=groups[j];
        std::vector<uint32_t> hidden;
        for (uint32_t i=0;i<model.GetMeshCount();++i)
            if (!std::binary_search(group.meshes.begin(),group.meshes.end(),i)) hidden.push_back(i);
        auto& moving=movingParts_[j];
        moving.bind=group.bind;
        if (!moving.object) {
            moving.object=std::make_unique<yanEngine::Object3d>();
            moving.object->Initialize(app.ObjCom(),app.Dx());
            moving.object->SetEnableLighting(1);
            moving.object->SetShininess(36);
        }
        moving.object->SetCamera(&camera);
        moving.object->SetModel(&model);
        moving.object->SetHiddenMeshes(std::move(hidden));
    }
}

yanEngine::Matrix4x4 WeaponViewRig::Draw(yanEngine::GameApp& app,yanEngine::Object3d& body,yanEngine::Camera& camera,const WeaponReloadMotion& motion,
    const yanEngine::Matrix4x4& baseWorld,const WeaponReloadPlayback& playback,const std::string_view& armProfileId) {
    const auto reload=SampleWeaponReload(motion,playback);
    const auto& cameraWorld=camera.GetWorldMatrix();
    auto weapon=baseWorld*camera.GetViewMatrix();
    const auto origin=TranslationOf(weapon);
    weapon=weapon*yanEngine::Matrix4x4::Translation(origin*-1)*reload.weapon.Matrix()*yanEngine::Matrix4x4::Translation(origin);
    const auto part=reload.part.Matrix()*yanEngine::Matrix4x4::Translation(motion.partPivot);
    const auto world=weapon*cameraWorld;
    BindMovingPart(app,*body.GetModel(),camera,motion.movingMeshPrefix);
    body.SetHiddenMeshes(partMeshes_);
    body.SetWorldMatrixOverride(world);
    body.Update(0);
    body.Draw();
    if (reload.partVisible) {
        const auto partWorld=yanEngine::Matrix4x4::Translation(motion.partPivot*-1)*part*world;
        for (const auto& moving:movingParts_) {
            moving.object->SetWorldMatrixOverride(moving.bind*partWorld);
            moving.object->Update(0);
            moving.object->Draw();
        }
    }
    const auto profiles=FirstPersonArmModel::Profiles();
    if (profiles.empty()) return world;
    const auto selected=std::ranges::find(profiles,armProfileId,&WeaponArmProfile::id);
    const auto& profile=selected==profiles.end() ? profiles.front() : *selected;
    if (!InitializeArms(app,camera,profile)) return world;
    const auto& fit=motion.FittingFor(profile.fittingKey);

    // Grip positions follow the weapon. Arm sizing and wrist corrections are
    // local to the hands and never enter the weapon or muzzle transforms.
    const float scaleNow=StageLength({weapon.m[0][0],weapon.m[0][1],weapon.m[0][2]});
    const auto adjust=[&](size_t side,WeaponReloadTransform transform) {
        auto& contact=contacts_[side];
        if (!contact.valid || StageLength(contact.wrist-transform.position)>1e-6f) {
            contact={transform.position,GripSurface(*body.GetModel(),partMeshes_,transform.position),true};
        }
        grips_[side]=StagePoint(contact.surface,weapon);
        // Only the surface follows model scale. The palm remains arm-sized.
        if (motion.gripReferenceScale>0 && scaleNow>1e-6f)
            transform.position=contact.surface+(contact.wrist-contact.surface)*(motion.gripReferenceScale/scaleNow);
        return ReloadTransform(transform);
    };
    wristMatrices_[0]=ReloadTransform({{},fit.rightWristCorrectionDegrees}).Matrix()*
        RemoveScale(adjust(0,fit.rightGrip).Matrix()*weapon);
    const auto support=adjust(1,fit.leftSupport);
    const auto gripping=ReloadTransform(fit.leftReload);
    const auto gripPosition=StagePoint(gripping.position+reload.leftHandOffset,part);
    const auto a=reload.part.rotation;
    const auto b=gripping.rotation;
    const yanEngine::Quaternion gripRotation{a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
        a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
    const float blend=reload.leftHandBlend;
    const ReloadPoseTransform left{support.position+(gripPosition-support.position)*blend,Slerp(support.rotation,gripRotation,blend)};
    const float clearanceEnvelope=4*blend*(1-blend);
    wristMatrices_[1]=ReloadTransform({{},fit.leftWristCorrectionDegrees}).Matrix()*
        RemoveScale(left.Matrix()*weapon)*yanEngine::Matrix4x4::Translation(fit.leftTransitionClearance*clearanceEnvelope);
    armScale_=fit.armScale;
    const yanEngine::Vector3 poles[]{fit.rightElbow,fit.leftElbow};
    const yanEngine::Vector3 shoulderOffsets[]{fit.rightShoulderOffset,fit.leftShoulderOffset};
    fingerCurls_={};
    if (profile.hasFingers) {
        fingerCurls_={fit.rightFingerGrip,std::clamp(
            std::lerp(fit.leftSupportFingerGrip,fit.leftReloadFingerGrip,blend)+reload.leftFingerCurlOffset,0.f,1.f)};
    }
    yanEngine::Vector3 shoulders[2];
    float reach[2];
    for (size_t i=0;i<2;++i) {
        const auto& arm=armModel_->arms[i];
        shoulders[i]=arm.shoulderPosition+shoulderOffsets[i];
        reach[i]=(arm.upperLength+arm.lowerLength)*armScale_-.002f;
        targets_[i]=TranslationOf(wristMatrices_[i]);
    }
    // Use the animated targets, including intentional left-hand releases.
    const auto right=targets_[0]-shoulders[0], leftDelta=targets_[1]-shoulders[1];
    // Keep elbow bend for wrist alignment. Release the reserve if the hands
    // are widely separated so a feasible target never loses actual reach.
    const float reserve=std::clamp(StageLength(right-leftDelta)/(reach[0]+reach[1]),.85f,1.f);
    auto shift=ArmRootShift(right,reach[0]*reserve,leftDelta,reach[1]*reserve);
    if (StageLength(right-shift)>reach[0] || StageLength(leftDelta-shift)>reach[1])
        shift=ArmRootShift(right,reach[0],leftDelta,reach[1]);
    for (size_t i=0;i<2;++i) {
        auto& wrist=wristMatrices_[i];
        const auto& arm=armModel_->arms[i];
        poses_[i]=SolveArmIK(shoulders[i]+shift,targets_[i],poles[i],
            arm.upperLength*armScale_,arm.lowerLength*armScale_);
        wrist.m[3][0]=poses_[i].wrist.x; wrist.m[3][1]=poses_[i].wrist.y; wrist.m[3][2]=poses_[i].wrist.z;
    }
    const float scale=armModel_->metersPerUnit*armScale_;
    arms_->SetWorldMatrixOverride(yanEngine::Matrix4x4::Scale({scale,scale,scale})*cameraWorld);
    arms_->Update(0);
    arms_->Draw();
    poseValid_=true;
    return world;
}

void WeaponViewRig::Reset() {
    poseValid_=false;
}

#ifdef USE_IMGUI
void WeaponViewRig::DrawDebug(const yanEngine::Camera& camera,const RECT& image,bool targets,bool bones) const {
    if (!poseValid_ || (!targets && !bones)) return;
    const ImVec2 min{static_cast<float>(image.left),static_cast<float>(image.top)};
    const ImVec2 max{static_cast<float>(image.right),static_cast<float>(image.bottom)};
    auto* draw=ImGui::GetWindowDrawList();
    draw->PushClipRect(min,max,true);
    const auto& p=camera.GetProjectionMatrix().m;
    const auto screen=[&](const yanEngine::Vector3& v) {
        return ImVec2{min.x+(max.x-min.x)*.5f*(1+v.x*p[0][0]/v.z),
            min.y+(max.y-min.y)*.5f*(1-v.y*p[1][1]/v.z)};
    };
    const auto line=[&](const yanEngine::Vector3& from,const yanEngine::Vector3& to,ImU32 color) {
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
        if (targets) {
            if (grips_[i].z>.105f) {
                const auto g=screen(grips_[i]);
                draw->AddRect({g.x-5,g.y-5},{g.x+5,g.y+5},IM_COL32(120,255,120,255));
            }
            if (arm.wrist.z>.105f) draw->AddCircleFilled(screen(arm.wrist),3,colors[i]);
            line(arm.wrist,targets_[i],IM_COL32(255,80,80,255));
        }
        if (targets && targets_[i].z>.105f) {
            draw->AddCircle(screen(targets_[i]),7,colors[i],12,2);
            const auto& wrist=wristMatrices_[i].m;
            line(targets_[i],targets_[i]+yanEngine::Vector3{wrist[2][0],wrist[2][1],wrist[2][2]}*.045f,colors[i]);
        }
    }
    draw->PopClipRect();
}
#endif
