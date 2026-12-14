#pragma once
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
#include "Core/EditorLanguage.h"
#include "WeaponEditor.h"
#include "imgui.h"
#include <functional>
#include <span>

enum class WeaponEditorMode { Edit, Test, TestThrowables };
enum class WeaponDropPreviewAction { None, Play, Reset };
namespace yanEngine { class GameApp; }

class WeaponEditorUI {
public:
    bool visible=false;
    WeaponEditorMode mode=WeaponEditorMode::Edit;
    bool returnToGame=false;
    void SetArmProfiles(const std::span<const WeaponArmProfile>& profiles) { armProfiles_=profiles; }
    const std::string& ArmProfileId() const { return model_.armProfileId; }
    bool GroundPreview() const { return groundPreview_; }
    float ReloadPreviewProgress() const { return reloadPreviewProgress_; }
    WeaponReloadPlayback ReloadPreviewPlayback(const WeaponDefinition& weapon) const {
        const float progress=reloadPreviewProgress_;
        if (weapon.reloadMode!=WeaponReloadMode::kPerRound || progress<=0 || progress>=1) return {progress};
        const double start=weapon.reloadStartTime, perRound=weapon.reloadPerRoundTime, finish=weapon.reloadEndTime;
        double elapsed=progress*PreviewReloadDuration(weapon);
        if (elapsed<start) return {progress,WeaponReloadState::kStarting,static_cast<float>(elapsed/start)};
        elapsed-=start;
        const double inserts=(PreviewReloadRounds(weapon)-1)*perRound;
        if (elapsed<inserts) {
            return {progress,WeaponReloadState::kInsertingRound,static_cast<float>(std::fmod(elapsed,perRound)/perRound)};
        }
        return {progress,WeaponReloadState::kFinishing,
            finish>0 ? static_cast<float>(std::clamp((elapsed-inserts)/finish,0.0,1.0)) : 1.f};
    }
    bool ShowReloadTargets() const { return showReloadTargets_; }
    bool ShowReloadBones() const { return showReloadBones_; }
    void AdvanceReloadPreview(float dt) {
        const auto* weapon=Selected();
        const std::string id=weapon ? weapon->id : std::string{};
        if (id!=reloadPreviewWeapon_) { ResetReloadPreview(); reloadPreviewWeapon_=id; }
        if (!reloadPreviewPlaying_ || groundPreview_ || !weapon || !weapon->reloadMotion || !std::isfinite(dt)) return;
        const float duration=PreviewReloadDuration(*weapon);
        if (duration<=0 || !std::isfinite(duration)) return;
        reloadPreviewProgress_=std::min(1.0f,reloadPreviewProgress_+std::max(0.0f,dt)/duration);
        if (reloadPreviewProgress_>=1) reloadPreviewPlaying_=false;
    }
    WeaponDropPreviewAction TakeDropPreviewAction() {
        const auto action = dropPreviewAction_;
        dropPreviewAction_ = WeaponDropPreviewAction::None;
        return action;
    }
    const WeaponDefinition* Selected() const {
        return selected_>=0 && static_cast<size_t>(selected_)<model_.entries.size()
            ? &model_.entries[static_cast<size_t>(selected_)].value : nullptr;
    }
    std::optional<WeaponDefinition> TakeTestRequest() {
        auto request=testRequest_; testRequest_.reset(); return request;
    }
    // A value signals a successful save; nonempty value requests the shared Debug Equip path.
    std::optional<std::string> Draw(WeaponSystem& live,const std::string& level,bool canEquip,
        const std::function<void()>& preview={},const std::function<void()>& showroomControls={},
        const std::function<void()>& showroomSidebar={},
        const std::function<void(const WeaponDefinition&)>& muzzleEffects={},
        const std::function<void(const WeaponDefinition&)>& assetThumbnail={}) {
        if (!visible || mode!=WeaponEditorMode::Edit) return std::nullopt;
        std::optional<std::string> result;
        ImGuiWindowFlags flags=0;
        if (preview) {
            const auto* viewport=ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(viewport->WorkPos);
            ImGui::SetNextWindowSize(viewport->WorkSize);
            ImGui::SetNextWindowViewport(viewport->ID);
            // Keep the full-screen workspace behind floating tools when it receives focus.
            flags=ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoDocking|
                ImGuiWindowFlags_NoBringToFrontOnFocus;
        } else ImGui::SetNextWindowSize({1080,660},ImGuiCond_FirstUseEver);
        if (!ImGui::Begin(EditorLang::LabelWeaponEditor(),preview ? nullptr : &visible,flags)) { ImGui::End(); return result; }
        EditorLang::Picker();
        if (!model_.IsOpen()) {
            if (!model_.Open(path_,level)) {
                ImGui::TextWrapped("%s",model_.error.c_str()); ImGui::End(); return result;
            }
        }
        ImGui::TextUnformatted(model_.Dirty()?EditorLang::TextUnsavedChanges():EditorLang::Translate("Saved"));
        ImGui::SameLine(); ImGui::TextUnformatted("resources/Data/weapons.json");
        if (ImGui::Button(EditorLang::LabelSave())) {
            if (model_.Save(level,live)) result=std::string{};
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!canEquip || selected_<0 || static_cast<size_t>(selected_)>=model_.entries.size());
        if (ImGui::Button(EditorLang::LabelSaveEquip())) {
            const auto id=model_.entries[static_cast<size_t>(selected_)].value.id;
            if (model_.Save(level,live)) result=id;
        }
        ImGui::EndDisabled(); ImGui::SameLine();
        if (ImGui::Button(EditorLang::LabelRevert())) ImGui::OpenPopup(EditorLang::LabelRevertAllEdits());
        if (ImGui::BeginPopupModal(EditorLang::LabelRevertAllEdits(),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted(EditorLang::TextDiscardAllDraftsAndReloadWeaponsJsonFromDisk());
            if (ImGui::Button(EditorLang::LabelRevertFromDisk())) {
                if (model_.Open(path_,level)) {
                    selected_=0;
                    dropPreviewAction_=WeaponDropPreviewAction::Reset;
                    ResetReloadPreview();
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelCancel())) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (preview) {
            ImGui::SameLine();
            ImGui::BeginDisabled(!Selected() || !model_.Validate().empty());
            if (ImGui::Button(EditorLang::LabelTestWeapon())) testRequest_=*Selected();
            ImGui::EndDisabled(); ImGui::SameLine();
            if (ImGui::Button(EditorLang::LabelReturnToGame())) returnToGame=true;
            if (showroomControls) showroomControls();
        }
        DrawArmProfilePicker();
        if (!model_.error.empty()) ImGui::TextWrapped(EditorLang::TextErrorS(),model_.error.c_str());
        const auto validation=model_.Validate();
        if (!validation.empty()) ImGui::TextWrapped(EditorLang::TextValidationS(),validation.c_str());
        ImGui::Separator();
        // Resizable list / tabbed properties / summary; panes scroll independently.
        if (ImGui::BeginTable("Weapon editor panes",3,ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn(EditorLang::TextWeaponList(),ImGuiTableColumnFlags_WidthStretch,1);
            ImGui::TableSetupColumn(preview ? EditorLang::Translate("Weapon Preview") : EditorLang::Translate("Settings"),ImGuiTableColumnFlags_WidthStretch,2.2f);
            ImGui::TableSetupColumn(preview ? EditorLang::Translate("Parameters") : EditorLang::Translate("Summary"),ImGuiTableColumnFlags_WidthStretch,2);
            ImGui::TableHeadersRow();
            ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
            ImGui::BeginChild("List",{0,0});
            if (showroomSidebar) { showroomSidebar(); ImGui::Separator(); }
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputTextWithHint("##WeaponSearch",EditorLang::Translate("Search weapons"),search_.InputBuf,IM_ARRAYSIZE(search_.InputBuf)))
                search_.Build();
            if (ImGui::Button(EditorLang::LabelNewWeapon())) { duplicate_=-1; newId_.clear(); newName_.clear(); ImGui::OpenPopup(EditorLang::LabelCreateWeapon()); }
            const bool hasSelection=selected_>=0 && static_cast<size_t>(selected_)<model_.entries.size();
            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button(EditorLang::LabelDuplicate())) {
                duplicate_=selected_; newId_.clear(); newName_=model_.entries[static_cast<size_t>(selected_)].value.displayName;
                ImGui::OpenPopup(EditorLang::LabelCreateWeapon());
            }
            ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelDelete())) ImGui::OpenPopup(EditorLang::LabelDeleteWeapon());
            ImGui::EndDisabled();
            if (ImGui::BeginPopupModal(EditorLang::LabelCreateWeapon(),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
                if (duplicate_>=0) ImGui::Text("Source: %s",model_.entries[static_cast<size_t>(duplicate_)].value.id.c_str());
                Text("New ID",newId_); Text("Display Name",newName_);
                ImGui::TextUnformatted("ID: letter first; letters, digits, '_' or '-'; max 64.");
                if (ImGui::Button(EditorLang::LabelCreate())) {
                    if (model_.Create(newId_,newName_,duplicate_)) {
                        selected_=static_cast<int>(model_.entries.size())-1; ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelCancel())) ImGui::CloseCurrentPopup();
                if (!model_.error.empty()) ImGui::TextWrapped("%s",model_.error.c_str());
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopupModal(EditorLang::LabelDeleteWeapon(),nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("Delete %s from the draft?",model_.entries[static_cast<size_t>(selected_)].value.id.c_str());
                ImGui::TextUnformatted("Other stages / Blender files may reference this ID.");
                ImGui::TextUnformatted("Save checks the current stage and active pickups only.");
                ImGui::TextUnformatted("An equipped deleted weapon switches to Initial Weapon after Save.");
                if (ImGui::Button("Delete from draft")) {
                    model_.entries.erase(model_.entries.begin()+selected_); selected_=0; ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelCancel())) ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            for (size_t i=0;i<model_.entries.size();++i) {
                const auto& w=model_.entries[i].value;
                const auto label=w.id+" / "+w.displayName;
                if (!search_.PassFilter(label.c_str())) continue;
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(label.c_str(),selected_==static_cast<int>(i))) selected_=static_cast<int>(i);
                ImGui::PopID();
            }
            ImGui::EndChild();
            if (preview) {
                ImGui::TableSetColumnIndex(1); ImGui::BeginChild("3D Preview",{0,0});
                if (ImGui::RadioButton("Held", !groundPreview_)) ShowHeldPreview();
                ImGui::SameLine();
                if (ImGui::RadioButton(EditorLang::LabelGround(), groundPreview_)) groundPreview_=true;
                if (groundPreview_) {
                    ImGui::BeginDisabled(!Selected() || !ValidateWeaponGroundSettings(*Selected()).empty());
                    if (ImGui::Button(EditorLang::LabelPlayDrop())) dropPreviewAction_=WeaponDropPreviewAction::Play;
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button(EditorLang::LabelResetDrop())) dropPreviewAction_=WeaponDropPreviewAction::Reset;
                }
                preview(); ImGui::EndChild();
            }
            ImGui::TableSetColumnIndex(preview ? 2 : 1); ImGui::BeginChild("Properties",{0,0});
            if (const auto* selected=Selected()) {
                ImGui::TextWrapped("Editing: %s / %s",selected->id.c_str(),selected->displayName.c_str());
                ImGui::Separator();
                if (assetThumbnail) assetThumbnail(*selected);
                DrawFields(model_.entries[static_cast<size_t>(selected_)],selected_,muzzleEffects,static_cast<bool>(preview));
            } else {
                viewModelTabActive_=false;
                ImGui::TextUnformatted("Select a weapon from the Weapon List to edit.");
            }
            ImGui::Separator();
            if (ImGui::CollapsingHeader("Game Start Settings")) {
                ImGui::TextWrapped("Initial Weapon sets the starting loadout. Select the weapon to edit in the Weapon List.");
                if (ImGui::BeginCombo(EditorLang::LabelInitialWeapon(),model_.initialWeapon.empty() ? "None (unarmed)" : model_.initialWeapon.c_str())) {
                    if (ImGui::Selectable("None (unarmed)",model_.initialWeapon.empty())) model_.initialWeapon.clear();
                    for (const auto& entry:model_.entries)
                        if (ImGui::Selectable(entry.value.id.c_str(),model_.initialWeapon==entry.value.id)) model_.initialWeapon=entry.value.id;
                    ImGui::EndCombo();
                }
            }
            if (!preview) { ImGui::EndChild(); ImGui::TableSetColumnIndex(2); ImGui::BeginChild(EditorLang::Translate("Summary"),{0,0}); }
            else ImGui::Separator();
            if (selected_>=0 && static_cast<size_t>(selected_)<model_.entries.size()) Summary(model_.entries[static_cast<size_t>(selected_)].value);
            ImGui::EndChild(); ImGui::EndTable();
        }
        ImGui::End(); return result;
    }
private:
    friend void RunWeaponReloadRuntimeTests(yanEngine::GameApp& app);
    WeaponEditor model_;
    std::span<const WeaponArmProfile> armProfiles_;
    std::optional<WeaponDefinition> testRequest_;
    bool groundPreview_=false;
    bool viewModelTabActive_=false;
    bool reloadPreviewPlaying_=false, showReloadTargets_=false, showReloadBones_=false;
    float reloadPreviewProgress_=0;
    int reloadPreviewRounds_=3;
    std::string reloadPreviewWeapon_;
    WeaponDropPreviewAction dropPreviewAction_=WeaponDropPreviewAction::None;
    ImGuiTextFilter search_;
    int selected_=0,duplicate_=-1;
    std::string newId_,newName_;
    const std::string path_="resources/Data/weapons.json";
    void ShowHeldPreview() {
        groundPreview_=false;
        dropPreviewAction_=WeaponDropPreviewAction::Reset;
    }
    void ResetReloadPreview() { reloadPreviewProgress_=0; reloadPreviewPlaying_=false; }
    static int MaxPreviewReloadRounds(const WeaponDefinition& weapon) {
        return std::max(1,weapon.infiniteReserveAmmo ? weapon.magazineSize : std::min(weapon.magazineSize,weapon.reserveAmmo));
    }
    int PreviewReloadRounds(const WeaponDefinition& weapon) const {
        return std::clamp(reloadPreviewRounds_,1,MaxPreviewReloadRounds(weapon));
    }
    float PreviewReloadDuration(const WeaponDefinition& weapon) const {
        if (weapon.reloadMode==WeaponReloadMode::kMagazine) return weapon.reloadTime;
        return weapon.reloadStartTime+static_cast<float>(PreviewReloadRounds(weapon)-1)*weapon.reloadPerRoundTime+weapon.reloadEndTime;
    }
    static void Text(const char* label,std::string& value) {
        std::vector<char> buffer(value.size()+256,0);
        std::copy(value.begin(),value.end(),buffer.begin());
        if (ImGui::InputText(label,buffer.data(),buffer.size())) value=buffer.data();
    }
    const WeaponArmProfile* SelectedArmProfile() const {
        if (armProfiles_.empty()) return nullptr;
        const auto selected=std::ranges::find(armProfiles_,model_.armProfileId,&WeaponArmProfile::id);
        return selected==armProfiles_.end() ? &armProfiles_.front() : &*selected;
    }
    void DrawArmProfilePicker() {
        const auto* selected=SelectedArmProfile();
        if (!selected || !ImGui::BeginCombo(EditorLang::LabelFirstPersonArms(),selected->displayName.c_str())) return;
        for (const auto& profile:armProfiles_) {
            if (ImGui::Selectable(profile.displayName.c_str(),selected==&profile))
                model_.armProfileId=&profile==&armProfiles_.front() ? std::string{} : profile.id;
        }
        ImGui::EndCombo();
    }
    static bool VectorField(const char* label, yanEngine::Vector3& value) {
        float components[]{value.x, value.y, value.z};
        if (!ImGui::InputFloat3(label, components)) return false;
        value={components[0], components[1], components[2]};
        return true;
    }
    static bool ReloadTransformFields(const char* label,WeaponReloadTransform& transform) {
        if (!ImGui::TreeNode(label)) return false;
        bool changed=VectorField("Position",transform.position);
        changed|=VectorField("Rotation (degrees)",transform.rotationDegrees);
        ImGui::TreePop();
        return changed;
    }
    static void DrawArmFitting(WeaponReloadMotion& motion,const WeaponArmProfile* profile) {
        const auto key=profile ? std::string_view(profile->fittingKey) : std::string_view{};
        auto fit=motion.FittingFor(key);
        bool changed=ReloadTransformFields("Right grip (model space)",fit.rightGrip);
        changed|=ReloadTransformFields("Left support (model space)",fit.leftSupport);
        changed|=ReloadTransformFields("Left reload grip (part space)",fit.leftReload);
        changed|=VectorField("Right elbow direction",fit.rightElbow);
        changed|=VectorField("Left elbow direction",fit.leftElbow);
        if (ImGui::TreeNode(EditorLang::LabelArmFitting())) {
            changed|=ImGui::SliderFloat(EditorLang::LabelArmModelScale(),&fit.armScale,WeaponArmFitting::kMinArmScale,
                WeaponArmFitting::kMaxArmScale,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            changed|=VectorField("Right shoulder offset (view m)",fit.rightShoulderOffset);
            changed|=VectorField("Left shoulder offset (view m)",fit.leftShoulderOffset);
            changed|=VectorField("Right wrist correction (deg)",fit.rightWristCorrectionDegrees);
            changed|=VectorField("Left wrist correction (deg)",fit.leftWristCorrectionDegrees);
            changed|=VectorField("Left hand transfer clearance (view m)",fit.leftTransitionClearance);
            if (!profile || profile->hasFingers) {
                changed|=ImGui::SliderFloat(EditorLang::LabelRightHandCurl(),&fit.rightFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                changed|=ImGui::SliderFloat(EditorLang::LabelLeftSupportCurl(),&fit.leftSupportFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                changed|=ImGui::SliderFloat(EditorLang::LabelLeftReloadCurl(),&fit.leftReloadFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            }
            ImGui::TreePop();
        }
        if (changed) {
            if (key.empty()) static_cast<WeaponArmFitting&>(motion)=fit;
            else motion.armProfiles.insert_or_assign(std::string(key),fit);
        }
    }
    void DrawReloadMotion(WeaponDefinition& weapon,bool hasPreview) {
        if (!weapon.shotEffects) return;
        bool enabled=weapon.reloadMotion.has_value();
        if (ImGui::Checkbox(EditorLang::LabelUseReloadMotionAndArmIk(),&enabled)) {
            ResetReloadPreview();
            if (enabled) {
                weapon.reloadMotion.emplace();
                weapon.reloadMotion->keys.resize(2);
                weapon.reloadMotion->keys.back().time=1;
                ShowHeldPreview();
            } else weapon.reloadMotion.reset();
        }
        if (!weapon.reloadMotion) return;
        auto& motion=*weapon.reloadMotion;
        if (hasPreview && weapon.reloadMode==WeaponReloadMode::kPerRound) {
            int rounds=PreviewReloadRounds(weapon);
            if (ImGui::SliderInt(EditorLang::LabelPreviewRounds(),&rounds,1,MaxPreviewReloadRounds(weapon),"%d",ImGuiSliderFlags_AlwaysClamp)) {
                reloadPreviewRounds_=rounds;
                ResetReloadPreview();
            }
        }
        const float duration=PreviewReloadDuration(weapon);
        if (hasPreview) {
            ImGui::BeginDisabled(!std::isfinite(duration) || duration<=0 || !ValidateWeaponReloadMotion(weapon).empty());
            if (ImGui::Button(EditorLang::LabelPlayReload())) {
                ShowHeldPreview();
                reloadPreviewWeapon_=weapon.id;
                if (reloadPreviewProgress_>=1) reloadPreviewProgress_=0;
                reloadPreviewPlaying_=true;
            }
            ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelPause())) reloadPreviewPlaying_=false;
            ImGui::SameLine(); if (ImGui::Button(EditorLang::LabelHeldPose())) { ResetReloadPreview(); ShowHeldPreview(); }
            float seconds=reloadPreviewProgress_*duration;
            if (ImGui::SliderFloat(EditorLang::LabelTimelineS(),&seconds,0,duration,"%.3f",ImGuiSliderFlags_AlwaysClamp) && duration>0) {
                ShowHeldPreview();
                reloadPreviewWeapon_=weapon.id;
                reloadPreviewPlaying_=false;
                reloadPreviewProgress_=std::clamp(seconds/duration,0.0f,1.0f);
            }
            ImGui::EndDisabled();
            if (weapon.reloadMode==WeaponReloadMode::kPerRound)
                ImGui::Text(EditorLang::TextPhaseS(),WeaponReloadStateName(ReloadPreviewPlayback(weapon).state));
            ImGui::Checkbox(EditorLang::LabelHandTargets(),&showReloadTargets_);
            EditorLang::HandTargetHint();
            ImGui::SameLine(); ImGui::Checkbox(EditorLang::LabelArmBones(),&showReloadBones_);
        }
        const auto* profile=SelectedArmProfile();
        DrawArmFitting(motion,profile);
        Text("Moving mesh prefix",motion.movingMeshPrefix);
        VectorField("Moving part pivot (model space)",motion.partPivot);
        auto& keys=motion.keys;
        if (keys.size()<24 && ImGui::Button(EditorLang::LabelAddKey())) {
            size_t interval=1;
            for (size_t i=2;i<keys.size();++i)
                if (keys[i].time-keys[i-1].time>keys[interval].time-keys[interval-1].time) interval=i;
            auto key=keys[interval-1];
            key.time=(key.time+keys[interval].time)*.5f;
            key.label.clear();
            key.boundary=WeaponReloadKeyBoundary::kNone;
            keys.insert(keys.begin()+interval,std::move(key));
        }
        std::optional<size_t> remove;
        for (size_t i=0;i<keys.size();++i) {
            auto& key=keys[i];
            ImGui::PushID(static_cast<int>(i));
            const bool endpoint=i==0 || i+1==keys.size();
            const char* label=key.label.empty() ? "Reload key" : key.label.c_str();
            const bool perRound=weapon.reloadMode==WeaponReloadMode::kPerRound;
            if (ImGui::TreeNode(EditorLang::LabelKey(),perRound ? "%.1f%% | %s" : "%.3f s | %s",
                key.time*(perRound ? 100.f : duration),label)) {
                Text("Label",key.label);
                int interpolation=static_cast<int>(key.interpolation);
                if (i+1<keys.size() && ImGui::Combo(EditorLang::LabelInterpolationToNext(),&interpolation,EditorLang::TextLinear0smooth0()))
                    key.interpolation=static_cast<WeaponReloadInterpolation>(interpolation);
                if (!endpoint) {
                    ImGui::SliderFloat(EditorLang::LabelTimeFraction(),&key.time,keys[i-1].time+.0001f,keys[i+1].time-.0001f,
                        "%.4f",ImGuiSliderFlags_AlwaysClamp);
                    if (perRound || key.boundary!=WeaponReloadKeyBoundary::kNone) {
                        int boundary=static_cast<int>(key.boundary);
                        if (ImGui::Combo(EditorLang::LabelPerRoundLoopBoundary(),&boundary,EditorLang::TextNone0loopStart0loopEnd0())) {
                            key.boundary=static_cast<WeaponReloadKeyBoundary>(boundary);
                            if (key.boundary!=WeaponReloadKeyBoundary::kNone) {
                                for (auto& other:keys)
                                    if (&other!=&key && other.boundary==key.boundary) other.boundary=WeaponReloadKeyBoundary::kNone;
                            }
                        }
                    }
                    if (key.boundary==WeaponReloadKeyBoundary::kLoopEnd) {
                        ImGui::TextUnformatted("Pose matches the loop start.");
                    } else {
                        ImGui::SliderFloat(EditorLang::LabelLeftHandToReloadGrip(),&key.leftHandBlend,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                        EditorLang::LeftHandToReloadGripHint();
                        VectorField("Left hand offset (part space)",key.leftHandOffset);
                        if (!profile || profile->hasFingers)
                            ImGui::SliderFloat(EditorLang::LabelLeftFingerCurlOffset(),&key.leftFingerCurlOffset,-1,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                        ImGui::Checkbox(EditorLang::LabelMovingPartVisible(),&key.partVisible);
                        ReloadTransformFields("Weapon (view space)",key.weapon);
                        ReloadTransformFields("Moving part (model space)",key.part);
                    }
                    if (ImGui::SmallButton(EditorLang::LabelRemoveKey())) remove=i;
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (remove) keys.erase(keys.begin()+*remove);
    }
    static bool DrawViewModelFields(WeaponShotEffects& effects, const nlohmann::json& saved) {
        bool changed=false;
        ImGui::TextWrapped("%s", EditorLang::Translate("Position (m), rotation (deg). Ctrl + click to type."));
        if (ImGui::BeginTable("ViewModelFields", 3, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn(EditorLang::TextParameter());
            ImGui::TableSetupColumn(EditorLang::TextValue(), ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn(EditorLang::TextReset());
            const auto edit = [&](const char* label, float& value, float savedValue, float low, float high, ImGuiSliderFlags flags=0) {
                ImGui::PushID(label);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(EditorLang::Translate(label));
                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(-1);
                // Keep the range stable during a drag. Ctrl-click accepts precise values beyond it.
                changed |= ImGui::SliderFloat("##Value", &value, std::min(low,savedValue),
                    std::max(high,savedValue), "%.4f", flags);
                ImGui::TableSetColumnIndex(2);
                if (ImGui::Button(EditorLang::LabelReset())) {
                    value=savedValue;
                    changed=true;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",EditorLang::Translate("Restore the last saved value."));
                ImGui::PopID();
            };
            const auto& offset=saved.at("viewOffset");
            const auto& rotation=saved.at("modelRotationDegrees");
            edit("Model Scale", effects.modelScale, saved.at("modelScale").get<float>(),
                WeaponShotEffects::kMinModelScale, WeaponShotEffects::kMaxModelScale, ImGuiSliderFlags_Logarithmic);
            edit("Position X", effects.viewOffset.x, offset[0].get<float>(), -1.f, 1.f);
            edit("Position Y", effects.viewOffset.y, offset[1].get<float>(), -1.f, 1.f);
            edit("Position Z", effects.viewOffset.z, offset[2].get<float>(), -1.f, 1.f);
            edit("Rotation X", effects.modelRotationDegrees.x, rotation[0].get<float>(), -180.f, 180.f);
            edit("Rotation Y", effects.modelRotationDegrees.y, rotation[1].get<float>(), -180.f, 180.f);
            edit("Rotation Z", effects.modelRotationDegrees.z, rotation[2].get<float>(), -180.f, 180.f);
            ImGui::EndTable();
        }
        return changed;
    }
    static void DrawTracerFields(WeaponDefinition& weapon) {
        ImGui::TextWrapped("%s", EditorLang::TextTracerPreviewHint());
        if (!weapon.tracer) {
            ImGui::TextUnformatted(EditorLang::TextTracerLegacy());
            if (!ImGui::Button(EditorLang::LabelAddTracer())) return;
            weapon.tracer.emplace();
        }
        auto& t = *weapon.tracer;
        ImGui::Checkbox(EditorLang::LabelTracerEnabled(), &t.enabled);
        ImGui::BeginDisabled(!t.enabled);
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        ImGui::DragFloat(EditorLang::LabelTracerBrightness(), &t.brightness, .02f, .01f, 5.f, "%.2f", clamp);
        const auto color = [](const char* label, yanEngine::Vector3& rgb) {
            float channels[]{rgb.x, rgb.y, rgb.z};
            if (ImGui::ColorEdit3(label,channels)) rgb = {
                std::clamp(channels[0],0.f,1.f), std::clamp(channels[1],0.f,1.f), std::clamp(channels[2],0.f,1.f)};
        };
        color(EditorLang::LabelTracerCoreColor(), t.coreColor);
        color(EditorLang::LabelTracerGlowColor(), t.glowColor);
        if (ImGui::DragFloat(EditorLang::LabelTracerWidth(), &t.width, .0002f, .001f, .1f, "%.4f", clamp))
            t.glowWidth = std::max(t.glowWidth, t.width);
        ImGui::DragFloat(EditorLang::LabelTracerGlowWidth(), &t.glowWidth, .0005f, t.width, .5f, "%.4f", clamp);
        ImGui::DragFloat(EditorLang::LabelTracerLength(), &t.trailLength, .02f, .02f, 30.f, "%.2f", clamp);
        ImGui::DragFloat(EditorLang::LabelTracerLifetime(), &t.lifetime, .01f, .02f, 10.f, "%.2f", clamp);
        ImGui::DragFloat(EditorLang::LabelTracerFade(), &t.fadeOutTime, .005f, .001f, 2.f, "%.3f", clamp);
        EditorLang::Hint("近くの壁や敵に当たったとき、弾道が消えるまでの時間です。",
                         "Controls how long a streak fades after reaching a nearby impact.");
        ImGui::EndDisabled();
    }
    void DrawFields(WeaponEditor::Entry& entry,int selection,
        const std::function<void(const WeaponDefinition&)>& muzzleEffects,bool hasPreview) {
        if (!ImGui::BeginTabBar("Categories", ImGuiTabBarFlags_FittingPolicyScroll)) { viewModelTabActive_=false; return; }
        auto& w=entry.value;
        if (ImGui::BeginTabItem(EditorLang::LabelGeneral())) {
            ImGui::PushID(selection);
            Text("ID",w.id); Text("Display Name",w.displayName);
            ImGui::TextWrapped("Changing ID does not rename stage or Blender references.");
            int slot=static_cast<int>(w.slot); if (ImGui::Combo(EditorLang::LabelSlot(),&slot,EditorLang::TextMain0sub0())) w.slot=static_cast<WeaponSlot>(slot);
            Text("Type",w.type);
            ImGui::SliderInt(EditorLang::LabelRarityStars(),&w.rarity,1,5);
            ImGui::InputDouble(EditorLang::LabelWeight(),&w.spawnWeight);
            float scale[]{w.pickupScale.x,w.pickupScale.y,w.pickupScale.z};
            if (ImGui::InputFloat3(EditorLang::LabelPickupScale(),scale)) w.pickupScale={scale[0],scale[1],scale[2]};
            float color[]{w.pickupColor.x,w.pickupColor.y,w.pickupColor.z};
            if (ImGui::ColorEdit3(EditorLang::LabelPickupColor(),color)) w.pickupColor={color[0],color[1],color[2]};
            ImGui::PopID(); ImGui::EndTabItem();
        }
        const bool viewModelOpen=ImGui::BeginTabItem(EditorLang::LabelViewModel());
        if (viewModelOpen) {
            if (!viewModelTabActive_) ShowHeldPreview();
            ImGui::PushID(selection);
            if (w.shotEffects) {
                if (DrawViewModelFields(*w.shotEffects, entry.baseline.at("shotEffects"))) ShowHeldPreview();
            } else {
                ImGui::TextWrapped("This weapon has no first-person model settings.");
            }
            ImGui::PopID(); ImGui::EndTabItem();
        }
        viewModelTabActive_=viewModelOpen;
        if (ImGui::BeginTabItem(EditorLang::LabelFire())) {
            ImGui::PushID(selection);
            int fireMode=static_cast<int>(w.fireMode);
            if (ImGui::Combo(EditorLang::LabelFireMode(),&fireMode,EditorLang::TextSemiauto0fullauto0burst0())) w.fireMode=static_cast<WeaponFireMode>(fireMode);
            ImGui::InputFloat(EditorLang::LabelDamagePellet(),&w.damage); ImGui::InputFloat(EditorLang::LabelFireIntervalS(),&w.fireInterval);
            EditorLang::DamagePelletHint();
            ImGui::InputFloat(EditorLang::LabelRange(),&w.range); ImGui::InputInt(EditorLang::LabelAmmoPerShot(),&w.ammoPerShot);
            ImGui::InputInt(EditorLang::LabelPelletCount(),&w.pelletCount);
            if (w.fireMode==WeaponFireMode::kBurst) {
                ImGui::InputInt(EditorLang::LabelBurstCount(),&w.burstCount); ImGui::InputFloat(EditorLang::LabelBurstIntervalS(),&w.burstInterval);
            }
            ImGui::InputFloat(EditorLang::LabelBulletSpeed(),&w.bulletSpeed); ImGui::InputFloat(EditorLang::LabelBulletLifetimeS(),&w.bulletLifeTime);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(EditorLang::LabelTracerTab())) {
            ImGui::PushID(selection);
            DrawTracerFields(w);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(EditorLang::LabelAmmo())) {
            ImGui::PushID(selection);
            ImGui::Checkbox(EditorLang::LabelInfiniteReserveReloadRequired(),&w.infiniteReserveAmmo);
            ImGui::InputInt(EditorLang::LabelMagazineSize(),&w.magazineSize); ImGui::InputInt(EditorLang::LabelReserveAmmo(),&w.reserveAmmo);
            ImGui::InputInt(EditorLang::LabelMaxReserveAmmo(),&w.maxReserveAmmo); ImGui::InputInt(EditorLang::LabelAmmoPerShot(),&w.ammoPerShot);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(EditorLang::LabelReload())) {
            ImGui::PushID(selection);
            int reloadMode=static_cast<int>(w.reloadMode);
            if (ImGui::Combo(EditorLang::LabelReloadMode(),&reloadMode,EditorLang::TextMagazine0perround0())) w.reloadMode=static_cast<WeaponReloadMode>(reloadMode);
            if (w.reloadMode==WeaponReloadMode::kMagazine) ImGui::InputFloat(EditorLang::LabelReloadTimeS(),&w.reloadTime);
            else {
                ImGui::InputFloat(EditorLang::LabelReloadStartTime(),&w.reloadStartTime);
                ImGui::InputFloat(EditorLang::LabelReloadPerRoundTime(),&w.reloadPerRoundTime);
                ImGui::InputFloat(EditorLang::LabelReloadEndTime(),&w.reloadEndTime);
                ImGui::Checkbox(EditorLang::LabelReloadCanInterrupt(),&w.reloadCanInterrupt);
            }
            DrawReloadMotion(w,hasPreview);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(EditorLang::LabelAdsAccuracy())) {
            ImGui::PushID(selection);
            ImGui::InputFloat(EditorLang::LabelHipSpreadDegrees(),&w.hipSpreadDegrees); ImGui::InputFloat(EditorLang::LabelAdsSpreadDegrees(),&w.adsSpreadDegrees);
            EditorLang::HipSpreadDegreesHint();
            ImGui::InputFloat(EditorLang::LabelAdsFov(),&w.adsFovDegrees); ImGui::InputFloat(EditorLang::LabelAdsTransitionTime(),&w.adsTransitionTime);
            ImGui::InputFloat(EditorLang::LabelAdsSensitivityMultiplier(),&w.adsSensitivityMultiplier);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(EditorLang::LabelGroundDrop())) {
            ImGui::PushID(selection);
            auto& ground=w.groundModel;
            VectorField("Position Offset (m)", ground.positionOffset);
            VectorField("Rotation (deg)", ground.rotationDegrees);
            VectorField("Model Scale", ground.scale);
            ImGui::InputFloat(EditorLang::LabelContactOffsetM(), &ground.contactOffset, .001f, .01f, "%.4f");
            bool overrideSize=ground.collisionSize.has_value();
            if (ImGui::Checkbox(EditorLang::LabelOverrideCollisionSize(), &overrideSize)) {
                if (overrideSize) ground.collisionSize=w.pickupScale * 2;
                else ground.collisionSize.reset();
            }
            if (ground.collisionSize) VectorField("Collision Size (m)", *ground.collisionSize);
            ImGui::Separator();
            auto& drop=w.drop;
            VectorField("Release Velocity (m/s)", drop.initialVelocity);
            VectorField("Angular Velocity (deg/s)", drop.initialAngularVelocity);
            ImGui::InputFloat(EditorLang::LabelGravityMultiplier(), &drop.gravityMultiplier);
            ImGui::InputFloat(EditorLang::LabelRestitution(), &drop.restitution);
            ImGui::InputFloat(EditorLang::LabelFriction(), &drop.friction);
            EditorLang::FrictionHint();
            ImGui::InputFloat(EditorLang::LabelAngularDamping(), &drop.angularDamping);
            ImGui::InputFloat(EditorLang::LabelSleepSpeedMS(), &drop.sleepLinearSpeed);
            ImGui::InputFloat(EditorLang::LabelSleepSpinDegS(), &drop.sleepAngularSpeed);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (muzzleEffects && ImGui::BeginTabItem(EditorLang::LabelMuzzleFlash())) {
            ImGui::PushID(selection);
            muzzleEffects(w);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    static void Summary(const WeaponDefinition& w) {
        ImGui::TextWrapped("%s (%s)",w.displayName.c_str(),w.id.c_str());
        ImGui::Text("%s | Rarity %d/5",WeaponSlotName(w.slot),w.rarity);
        ImGui::TextWrapped("Type: %s",w.type.c_str());
        ImGui::Separator();
        ImGui::Text("RPM (60 / fireInterval): %.1f",w.fireInterval>0?60.0/w.fireInterval:0);
        if (w.fireMode==WeaponFireMode::kBurst) {
            ImGui::Text("Burst: %d shots / %.3f s interval",w.burstCount,w.burstInterval);
            ImGui::TextWrapped("RPM above uses the post-burst cooldown, not the interval within a burst.");
        }
        ImGui::Text("Pellet Count: %d",w.pelletCount); ImGui::Text("Damage / Pellet: %.2f",w.damage);
        ImGui::Text("All Pellets Damage: %.2f",static_cast<double>(w.damage)*w.pelletCount);
        ImGui::Text("Shots / Magazine: %d",w.ammoPerShot>0?w.magazineSize/w.ammoPerShot:0);
        if (w.infiniteReserveAmmo) ImGui::TextUnformatted("Total Ammo: INF (finite magazine / reload required)");
        else ImGui::Text("Initial Total Ammo: %lld",static_cast<long long>(w.magazineSize)+std::min(w.reserveAmmo,w.maxReserveAmmo));
        ImGui::Separator();
        ImGui::TextWrapped("Test Weapon in Showroom uses unsaved parameters. ESC returns to the editor.");
        ImGui::TextWrapped("Save preserves current pickups. Spawn Filter changes affect future stage starts.");
    }
};
#endif
