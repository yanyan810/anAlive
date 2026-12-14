#include "Core/EditorLanguage.h"
#include "ClothShowroomScene.h"
#include <cstdint>
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
#include "GameApp.h"
#include "ImGuiManager.h"
#include <cmath>
#include <chrono>
#ifdef USE_IMGUI
#include "imgui.h"
#endif

void ClothShowroomScene::OnEnter(yanEngine::GameApp& app) {
    app.GetInput()->SetCameraControlEnabled(false);
#ifdef USE_IMGUI
    app.ImGui()->SetWeaponWorkspace(true);
    ImGui::GetIO().ConfigFlags &= ~(ImGuiConfigFlags_NoMouse|ImGuiConfigFlags_NoMouseCursorChange);
#endif
    app_=&app;
    EnsureCharacter(selected_);
    // Parse/cache the other model without delaying the initial screen. No worker owns GPU objects.
    yanEngine::ModelManager::GetInstance()->PreloadModel(selected_==0 ? "ema/SakurabaEma_ByPOWER.pmx" : "MyGtYUhe6t/安比.pmx");
    Update(app,0);
}

void ClothShowroomScene::EnsureCharacter(int index) {
    if(characters_[index] || !app_) return;
    const std::array<std::string,2> paths{"MyGtYUhe6t/安比.pmx","ema/SakurabaEma_ByPOWER.pmx"};
    const std::array<std::string,2> profiles{"resources/physics/anby.json","resources/physics/ema.json"};
    const size_t i=static_cast<size_t>(index);
    auto& app=*app_;
    {
        characters_[i]=std::make_unique<yanEngine::Object3d>();
        auto& object=*characters_[i];
        object.Initialize(app.ObjCom(),app.Dx(),app.Srv(),app.SkinCom());
        object.SetModel(paths[i]); object.SetCamera(&camera_); object.SetScale({.1f,.1f,.1f});
        object.SetRotate({0,0,0}); object.SetTranslate({0,0,0}); object.SetEnableLighting(0);
        cloth_[i].Load(profiles[i],object.GetModel()->GetSkeleton());
        object.SetPoseModifier([this,i](yanEngine::Model::Skeleton& pose,const yanEngine::Matrix4x4& world,float dt) {
            const auto begin=std::chrono::steady_clock::now();
            cloth_[i].Update(pose,world,dt);
            lastClothMilliseconds_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        });
    }
}

void ClothShowroomScene::OnExit(yanEngine::GameApp& app) {
    pendingSelected_=-1; app_=nullptr;
    app.GetInput()->SetCameraControlEnabled(false);
#ifdef USE_IMGUI
    app.ImGui()->SetWeaponWorkspace(false);
#endif
}

void ClothShowroomScene::SelectModel(int index,bool wait) {
    index=std::clamp(index,0,1);
    if(!app_) return;
    const char* path=index==0 ? "MyGtYUhe6t/安比.pmx" : "ema/SakurabaEma_ByPOWER.pmx";
    if(!wait && !characters_[index] && !yanEngine::ModelManager::GetInstance()->IsModelPrepared(path)) {
        if(yanEngine::ModelManager::GetInstance()->PreloadModel(path)) { pendingSelected_=index; return; }
    }
    EnsureCharacter(index); selected_=index; pendingSelected_=-1; time_=0; lastMotionTime_=-1; Cloth().Reset();
}

void ClothShowroomScene::Update(yanEngine::GameApp&,float dt) {
    const auto begin=std::chrono::steady_clock::now();
    if(pendingSelected_>=0) SelectModel(pendingSelected_);
    if (!std::isfinite(dt) || dt<0) dt=0;
    if(paused_) dt=0;
    const float elapsed=std::min(dt,.1f);
    const float frequency=motion_==2 ? 2.5f : 1.3f;
    const float targetStride=motion_==0 ? 0 : motion_==2 ? .8f : .52f;
    const float targetKnee=motion_==0 ? 0 : motion_==2 ? 1.1f : .65f;
    const float targetLean=motion_==2 ? -.09f : 0;
    const float targetActivity=motion_==0 ? 0.0f : 1.0f;
    // Integrate phase instead of time * the newly selected frequency. Retain
    // cloth momentum while blending FK parameters over about 0.2 seconds.
    if(lastMotionTime_<0 || time_<lastMotionTime_) {
        motionPhase_=time_*frequency*6.2831853f;
        motionFrequency_=frequency; motionStride_=targetStride; motionKnee_=targetKnee;
        motionLean_=targetLean; motionActivity_=targetActivity;
    } else {
        const float blend=1-std::exp(-elapsed/.18f);
        motionFrequency_+=(frequency-motionFrequency_)*blend;
        motionStride_+=(targetStride-motionStride_)*blend;
        motionKnee_+=(targetKnee-motionKnee_)*blend;
        motionLean_+=(targetLean-motionLean_)*blend;
        motionActivity_+=(targetActivity-motionActivity_)*blend;
    }
    time_+=elapsed; lastMotionTime_=time_;
    motionPhase_=std::fmod(motionPhase_+elapsed*motionFrequency_*6.2831853f,6.2831853f);
    const float phase=motionPhase_;
    const float stride=motionStride_*gaitAmplitude_;
    auto& object=Character();
    object.ResetManualJointTransforms();
    const auto set=[&](const char* name,const yanEngine::Vector3& rotation) { object.SetManualJointTransform(name,{0,0,0},rotation,{1,1,1}); };
    for(int32_t side=0;side<2;++side) {
        const float p=phase+static_cast<float>(side)*3.14159265f;
        const float hip=std::sin(p)*stride;
        const float knee=-std::max(0.0f,std::cos(p))*motionKnee_;
        set(side==0 ? "左足D" : "右足D",{hip,0,0});
        set(side==0 ? "左ひざD" : "右ひざD",{knee,0,0});
        set(side==0 ? "左足" : "右足",{hip,0,0});
        set(side==0 ? "左ひざ" : "右ひざ",{knee,0,0});
        set(side==0 ? "左腕" : "右腕",{-hip*.45f,0,side==0 ? -.45f : .45f});
    }
    set("上半身",{motionLean_,std::sin(phase)*stride*.08f,0});
    set("頭",{0,std::sin(time_)*.09f,0});
    object.SetRotate({0,yaw_,0});
    object.SetTranslate({moving_ ? std::sin(time_*1.1f)*.55f*motionActivity_ : 0,
        std::sin(time_*2)*.006f*(1-motionActivity_)+std::abs(std::sin(phase))*.035f*motionActivity_,0});
    const auto translation=object.GetTranslate();
    const yanEngine::Vector3 center{cameraFollowsCharacter_ ? translation.x : 0,cameraTargetHeight_,cameraFollowsCharacter_ ? translation.z : 0};
    const float horizontal=std::cos(cameraPitch_)*cameraDistance_;
    camera_.SetTranslate(center+yanEngine::Vector3{std::sin(cameraYaw_)*horizontal,std::sin(cameraPitch_)*cameraDistance_,-std::cos(cameraYaw_)*horizontal});
    camera_.SetRotate({cameraPitch_,-cameraYaw_,0}); camera_.SetFovY(.48f); camera_.SetAspect(1280.0f/720);
    camera_.Update(); object.Update(dt);
    lastUpdateMilliseconds_=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
}

void ClothShowroomScene::Draw3D(yanEngine::GameApp&) { if(characters_[selected_]) Character().Draw(); }

void ClothShowroomScene::DrawImGui(yanEngine::GameApp& app) {
#ifdef USE_IMGUI
    const auto* viewport=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos); ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin(EditorLang::LabelClothPhysicsShowroom(),nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoDocking);
    if(ImGui::BeginTable("Workspace",2,ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn(EditorLang::TextSettings(),ImGuiTableColumnFlags_WidthFixed,370);
        ImGui::TableSetupColumn(EditorLang::TextPreview(),ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow(); ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("Preview"); app.ImGui()->DrawScenePreview(); ImGui::EndChild();
        ImGui::TableSetColumnIndex(0); ImGui::BeginChild("Settings");
        EditorLang::Picker();
        ImGui::TextUnformatted("Secondary motion / Verlet + PBD");
        ImGui::Text("CPU update %.2f ms (cloth %.2f ms)",lastUpdateMilliseconds_,lastClothMilliseconds_);
        if(ImGui::Button(EditorLang::LabelReturnToShowroom())) RequestChangeScene("Showroom");
        ImGui::SameLine(); if(ImGui::Button(EditorLang::LabelGame())) RequestChangeScene("Game");
        int model=pendingSelected_>=0 ? pendingSelected_ : selected_; if(ImGui::Combo(EditorLang::LabelModel(),&model,"MyGtYUhe6t (Anby)\0ema\0")) SelectModel(model);
        if(pendingSelected_>=0) ImGui::TextUnformatted("Preparing model... the current preview remains interactive.");
        if(ImGui::Button(EditorLang::LabelReloadBoneProfile())) Cloth().Load(selected_==0 ? "resources/physics/anby.json" : "resources/physics/ema.json",Character().GetModel()->GetSkeleton());
        ImGui::Combo(EditorLang::LabelProceduralMotion(),&motion_,EditorLang::TextIdle0walk0run0());
        ImGui::SliderFloat(EditorLang::LabelGaitAmplitude(),&gaitAmplitude_,.5f,1.5f);
        ImGui::TextWrapped("Source models contain no animation clips. This preview drives FK legs, arms and head; PMX IK/grant transforms are not evaluated.");
        ImGui::Checkbox(EditorLang::LabelMoveCharacterInertia(),&moving_); ImGui::Checkbox(EditorLang::LabelPause(),&paused_);
        ImGui::SliderAngle(EditorLang::LabelCharacterDirection(),&yaw_,-180,180);
        ImGui::SliderAngle(EditorLang::LabelOrbitCamera(),&cameraYaw_,-180,180);
        ImGui::SliderAngle(EditorLang::LabelCameraPitch(),&cameraPitch_,-40,60);
        ImGui::SliderFloat(EditorLang::LabelCameraDistance(),&cameraDistance_,1,8);
        ImGui::SliderFloat(EditorLang::LabelCameraTargetHeight(),&cameraTargetHeight_,.2f,2.2f);
        ImGui::Checkbox(EditorLang::LabelFollowCharacterCamera(),&cameraFollowsCharacter_);
        RECT rect{}; app.ImGui()->GetSceneImageRect(rect);
        Cloth().DrawImGui(camera_.GetViewProjectionMatrix(),{static_cast<float>(rect.left),static_cast<float>(rect.top)},{static_cast<float>(rect.right),static_cast<float>(rect.bottom)});
        ImGui::TextWrapped("Orange: bone colliders. Yellow: pinned roots. Green: free particles. Cyan: distance constraints. Edit resources/physics/*.json to select exact bones or add body colliders.");
        ImGui::EndChild(); ImGui::EndTable();
    }
    ImGui::End();
#else
    (void)app;
#endif
}
#endif
