#pragma once
#if (defined(_DEBUG) || defined(DEVELOPMENT_BUILD)) && defined(USE_IMGUI)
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
        if (!ImGui::Begin("Weapon Editor",preview ? nullptr : &visible,flags)) { ImGui::End(); return result; }
        if (!model_.IsOpen()) {
            if (!model_.Open(path_,level)) {
                ImGui::TextWrapped("%s",model_.error.c_str()); ImGui::End(); return result;
            }
        }
        ImGui::TextUnformatted(model_.Dirty()?"Unsaved Changes":"Saved");
        ImGui::SameLine(); ImGui::TextUnformatted("resources/Data/weapons.json");
        if (ImGui::Button("Save")) {
            if (model_.Save(level,live)) result=std::string{};
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!canEquip || selected_<0 || static_cast<size_t>(selected_)>=model_.entries.size());
        if (ImGui::Button("Save & Equip")) {
            const auto id=model_.entries[static_cast<size_t>(selected_)].value.id;
            if (model_.Save(level,live)) result=id;
        }
        ImGui::EndDisabled(); ImGui::SameLine();
        if (ImGui::Button("Revert")) ImGui::OpenPopup("Revert all edits?");
        if (ImGui::BeginPopupModal("Revert all edits?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Discard all drafts and reload weapons.json from disk?");
            if (ImGui::Button("Revert from disk")) {
                if (model_.Open(path_,level)) {
                    selected_=0;
                    dropPreviewAction_=WeaponDropPreviewAction::Reset;
                    ResetReloadPreview();
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (preview) {
            ImGui::SameLine();
            ImGui::BeginDisabled(!Selected() || !model_.Validate().empty());
            if (ImGui::Button("Test Weapon")) testRequest_=*Selected();
            ImGui::EndDisabled(); ImGui::SameLine();
            if (ImGui::Button("Return to Game")) returnToGame=true;
            if (showroomControls) showroomControls();
        }
        DrawArmProfilePicker();
        if (!model_.error.empty()) ImGui::TextWrapped("Error: %s",model_.error.c_str());
        const auto validation=model_.Validate();
        if (!validation.empty()) ImGui::TextWrapped("Validation: %s",validation.c_str());
        ImGui::Separator();
        // Resizable list / tabbed properties / summary; panes scroll independently.
        if (ImGui::BeginTable("Weapon editor panes",3,ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Weapon List",ImGuiTableColumnFlags_WidthStretch,1);
            ImGui::TableSetupColumn(preview ? "Weapon Preview" : "Settings",ImGuiTableColumnFlags_WidthStretch,2.2f);
            ImGui::TableSetupColumn(preview ? "Parameters" : "Summary",ImGuiTableColumnFlags_WidthStretch,2);
            ImGui::TableHeadersRow();
            ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
            ImGui::BeginChild("List",{0,0});
            if (showroomSidebar) { showroomSidebar(); ImGui::Separator(); }
            ImGui::SetNextItemWidth(-1);
            if (ImGui::InputTextWithHint("##WeaponSearch","Search weapons",search_.InputBuf,IM_ARRAYSIZE(search_.InputBuf)))
                search_.Build();
            if (ImGui::Button("New Weapon")) { duplicate_=-1; newId_.clear(); newName_.clear(); ImGui::OpenPopup("Create Weapon"); }
            const bool hasSelection=selected_>=0 && static_cast<size_t>(selected_)<model_.entries.size();
            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button("Duplicate")) {
                duplicate_=selected_; newId_.clear(); newName_=model_.entries[static_cast<size_t>(selected_)].value.displayName;
                ImGui::OpenPopup("Create Weapon");
            }
            ImGui::SameLine(); if (ImGui::Button("Delete")) ImGui::OpenPopup("Delete Weapon?");
            ImGui::EndDisabled();
            if (ImGui::BeginPopupModal("Create Weapon",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
                if (duplicate_>=0) ImGui::Text("Source: %s",model_.entries[static_cast<size_t>(duplicate_)].value.id.c_str());
                Text("New ID",newId_); Text("Display Name",newName_);
                ImGui::TextUnformatted("ID: letter first; letters, digits, '_' or '-'; max 64.");
                if (ImGui::Button("Create")) {
                    if (model_.Create(newId_,newName_,duplicate_)) {
                        selected_=static_cast<int>(model_.entries.size())-1; ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
                if (!model_.error.empty()) ImGui::TextWrapped("%s",model_.error.c_str());
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopupModal("Delete Weapon?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::Text("Delete %s from the draft?",model_.entries[static_cast<size_t>(selected_)].value.id.c_str());
                ImGui::TextUnformatted("Other stages / Blender files may reference this ID.");
                ImGui::TextUnformatted("Save checks the current stage and active pickups only.");
                ImGui::TextUnformatted("An equipped deleted weapon switches to Initial Weapon after Save.");
                if (ImGui::Button("Delete from draft")) {
                    model_.entries.erase(model_.entries.begin()+selected_); selected_=0; ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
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
                if (ImGui::RadioButton("Ground", groundPreview_)) groundPreview_=true;
                if (groundPreview_) {
                    ImGui::BeginDisabled(!Selected() || !ValidateWeaponGroundSettings(*Selected()).empty());
                    if (ImGui::Button("Play Drop")) dropPreviewAction_=WeaponDropPreviewAction::Play;
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button("Reset Drop")) dropPreviewAction_=WeaponDropPreviewAction::Reset;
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
                if (ImGui::BeginCombo("Initial Weapon",model_.initialWeapon.empty() ? "None (unarmed)" : model_.initialWeapon.c_str())) {
                    if (ImGui::Selectable("None (unarmed)",model_.initialWeapon.empty())) model_.initialWeapon.clear();
                    for (const auto& entry:model_.entries)
                        if (ImGui::Selectable(entry.value.id.c_str(),model_.initialWeapon==entry.value.id)) model_.initialWeapon=entry.value.id;
                    ImGui::EndCombo();
                }
            }
            if (!preview) { ImGui::EndChild(); ImGui::TableSetColumnIndex(2); ImGui::BeginChild("Summary",{0,0}); }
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
        if (!selected || !ImGui::BeginCombo("First-person arms",selected->displayName.c_str())) return;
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
        if (ImGui::TreeNode("Arm fitting")) {
            changed|=ImGui::SliderFloat("Arm model scale",&fit.armScale,WeaponArmFitting::kMinArmScale,
                WeaponArmFitting::kMaxArmScale,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            changed|=VectorField("Right shoulder offset (view m)",fit.rightShoulderOffset);
            changed|=VectorField("Left shoulder offset (view m)",fit.leftShoulderOffset);
            changed|=VectorField("Right wrist correction (deg)",fit.rightWristCorrectionDegrees);
            changed|=VectorField("Left wrist correction (deg)",fit.leftWristCorrectionDegrees);
            changed|=VectorField("Left hand transfer clearance (view m)",fit.leftTransitionClearance);
            if (!profile || profile->hasFingers) {
                changed|=ImGui::SliderFloat("Right hand curl",&fit.rightFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                changed|=ImGui::SliderFloat("Left support curl",&fit.leftSupportFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                changed|=ImGui::SliderFloat("Left reload curl",&fit.leftReloadFingerGrip,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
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
        if (ImGui::Checkbox("Use reload motion and arm IK",&enabled)) {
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
            if (ImGui::SliderInt("Preview rounds",&rounds,1,MaxPreviewReloadRounds(weapon),"%d",ImGuiSliderFlags_AlwaysClamp)) {
                reloadPreviewRounds_=rounds;
                ResetReloadPreview();
            }
        }
        const float duration=PreviewReloadDuration(weapon);
        if (hasPreview) {
            ImGui::BeginDisabled(!std::isfinite(duration) || duration<=0 || !ValidateWeaponReloadMotion(weapon).empty());
            if (ImGui::Button("Play Reload")) {
                ShowHeldPreview();
                reloadPreviewWeapon_=weapon.id;
                if (reloadPreviewProgress_>=1) reloadPreviewProgress_=0;
                reloadPreviewPlaying_=true;
            }
            ImGui::SameLine(); if (ImGui::Button("Pause")) reloadPreviewPlaying_=false;
            ImGui::SameLine(); if (ImGui::Button("Held Pose")) { ResetReloadPreview(); ShowHeldPreview(); }
            float seconds=reloadPreviewProgress_*duration;
            if (ImGui::SliderFloat("Timeline (s)",&seconds,0,duration,"%.3f",ImGuiSliderFlags_AlwaysClamp) && duration>0) {
                ShowHeldPreview();
                reloadPreviewWeapon_=weapon.id;
                reloadPreviewPlaying_=false;
                reloadPreviewProgress_=std::clamp(seconds/duration,0.0f,1.0f);
            }
            ImGui::EndDisabled();
            if (weapon.reloadMode==WeaponReloadMode::kPerRound)
                ImGui::Text("Phase: %s",WeaponReloadStateName(ReloadPreviewPlayback(weapon).state));
            ImGui::Checkbox("Hand targets",&showReloadTargets_);
            ImGui::SameLine(); ImGui::Checkbox("Arm bones",&showReloadBones_);
        }
        const auto* profile=SelectedArmProfile();
        DrawArmFitting(motion,profile);
        Text("Moving mesh prefix",motion.movingMeshPrefix);
        VectorField("Moving part pivot (model space)",motion.partPivot);
        auto& keys=motion.keys;
        if (keys.size()<24 && ImGui::Button("Add key")) {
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
            if (ImGui::TreeNode("Key",perRound ? "%.1f%% | %s" : "%.3f s | %s",
                key.time*(perRound ? 100.f : duration),label)) {
                Text("Label",key.label);
                int interpolation=static_cast<int>(key.interpolation);
                if (i+1<keys.size() && ImGui::Combo("Interpolation to next",&interpolation,"Linear\0Smooth\0"))
                    key.interpolation=static_cast<WeaponReloadInterpolation>(interpolation);
                if (!endpoint) {
                    ImGui::SliderFloat("Time (fraction)",&key.time,keys[i-1].time+.0001f,keys[i+1].time-.0001f,
                        "%.4f",ImGuiSliderFlags_AlwaysClamp);
                    if (perRound || key.boundary!=WeaponReloadKeyBoundary::kNone) {
                        int boundary=static_cast<int>(key.boundary);
                        if (ImGui::Combo("Per-round loop boundary",&boundary,"None\0Loop start\0Loop end\0")) {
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
                        ImGui::SliderFloat("Left hand to reload grip",&key.leftHandBlend,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                        VectorField("Left hand offset (part space)",key.leftHandOffset);
                        if (!profile || profile->hasFingers)
                            ImGui::SliderFloat("Left finger curl offset",&key.leftFingerCurlOffset,-1,1,"%.2f",ImGuiSliderFlags_AlwaysClamp);
                        ImGui::Checkbox("Moving part visible",&key.partVisible);
                        ReloadTransformFields("Weapon (view space)",key.weapon);
                        ReloadTransformFields("Moving part (model space)",key.part);
                    }
                    if (ImGui::SmallButton("Remove key")) remove=i;
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (remove) keys.erase(keys.begin()+*remove);
    }
    static bool DrawViewModelFields(WeaponShotEffects& effects, const nlohmann::json& saved) {
        bool changed=false;
        ImGui::TextUnformatted("First-person view. Position in meters, rotation in degrees.");
        if (ImGui::BeginTable("ViewModelFields", 3, ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Parameter");
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Reset");
            const auto edit = [&](const char* label, float& value, float savedValue, bool modelScale=false) {
                ImGui::PushID(label);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(label);
                ImGui::TableSetColumnIndex(1);
                if (modelScale) {
                    ImGui::SetNextItemWidth(-1);
                    changed |= ImGui::SliderFloat("##ScaleSlider", &value, WeaponShotEffects::kMinModelScale,
                        WeaponShotEffects::kMaxModelScale, "%.4f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoInput);
                }
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputFloat("##Value", &value, 0, 0, "%.4f");
                ImGui::TableSetColumnIndex(2);
                if (ImGui::Button("Reset")) {
                    value=savedValue;
                    changed=true;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Restore the last saved value.");
                ImGui::PopID();
            };
            const auto& offset=saved.at("viewOffset");
            const auto& rotation=saved.at("modelRotationDegrees");
            edit("Model Scale", effects.modelScale, saved.at("modelScale").get<float>(), true);
            edit("Position X", effects.viewOffset.x, offset[0].get<float>());
            edit("Position Y", effects.viewOffset.y, offset[1].get<float>());
            edit("Position Z", effects.viewOffset.z, offset[2].get<float>());
            edit("Rotation X", effects.modelRotationDegrees.x, rotation[0].get<float>());
            edit("Rotation Y", effects.modelRotationDegrees.y, rotation[1].get<float>());
            edit("Rotation Z", effects.modelRotationDegrees.z, rotation[2].get<float>());
            ImGui::EndTable();
        }
        return changed;
    }
    void DrawFields(WeaponEditor::Entry& entry,int selection,
        const std::function<void(const WeaponDefinition&)>& muzzleEffects,bool hasPreview) {
        if (!ImGui::BeginTabBar("Categories")) { viewModelTabActive_=false; return; }
        auto& w=entry.value;
        if (ImGui::BeginTabItem("General")) {
            ImGui::PushID(selection);
            Text("ID",w.id); Text("Display Name",w.displayName);
            ImGui::TextWrapped("Changing ID does not rename stage or Blender references.");
            int slot=static_cast<int>(w.slot); if (ImGui::Combo("Slot",&slot,"Main\0Sub\0")) w.slot=static_cast<WeaponSlot>(slot);
            Text("Type",w.type);
            ImGui::SliderInt("Rarity (stars)",&w.rarity,1,5);
            ImGui::InputDouble("Weight",&w.spawnWeight);
            float scale[]{w.pickupScale.x,w.pickupScale.y,w.pickupScale.z};
            if (ImGui::InputFloat3("Pickup Scale",scale)) w.pickupScale={scale[0],scale[1],scale[2]};
            float color[]{w.pickupColor.x,w.pickupColor.y,w.pickupColor.z};
            if (ImGui::ColorEdit3("Pickup Color",color)) w.pickupColor={color[0],color[1],color[2]};
            ImGui::PopID(); ImGui::EndTabItem();
        }
        const bool viewModelOpen=ImGui::BeginTabItem("View Model");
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
        if (ImGui::BeginTabItem("Fire")) {
            ImGui::PushID(selection);
            int fireMode=static_cast<int>(w.fireMode);
            if (ImGui::Combo("Fire Mode",&fireMode,"SemiAuto\0FullAuto\0Burst\0")) w.fireMode=static_cast<WeaponFireMode>(fireMode);
            ImGui::InputFloat("Damage / Pellet",&w.damage); ImGui::InputFloat("Fire Interval (s)",&w.fireInterval);
            ImGui::InputFloat("Range",&w.range); ImGui::InputInt("Ammo Per Shot",&w.ammoPerShot);
            ImGui::InputInt("Pellet Count",&w.pelletCount);
            if (w.fireMode==WeaponFireMode::kBurst) {
                ImGui::InputInt("Burst Count",&w.burstCount); ImGui::InputFloat("Burst Interval (s)",&w.burstInterval);
            }
            ImGui::InputFloat("Bullet Speed",&w.bulletSpeed); ImGui::InputFloat("Bullet Lifetime (s)",&w.bulletLifeTime);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Ammo")) {
            ImGui::PushID(selection);
            ImGui::Checkbox("Infinite Reserve (reload required)",&w.infiniteReserveAmmo);
            ImGui::InputInt("Magazine Size",&w.magazineSize); ImGui::InputInt("Reserve Ammo",&w.reserveAmmo);
            ImGui::InputInt("Max Reserve Ammo",&w.maxReserveAmmo); ImGui::InputInt("Ammo Per Shot",&w.ammoPerShot);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Reload")) {
            ImGui::PushID(selection);
            int reloadMode=static_cast<int>(w.reloadMode);
            if (ImGui::Combo("Reload Mode",&reloadMode,"Magazine\0PerRound\0")) w.reloadMode=static_cast<WeaponReloadMode>(reloadMode);
            if (w.reloadMode==WeaponReloadMode::kMagazine) ImGui::InputFloat("Reload Time (s)",&w.reloadTime);
            else {
                ImGui::InputFloat("Reload Start Time",&w.reloadStartTime);
                ImGui::InputFloat("Reload Per Round Time",&w.reloadPerRoundTime);
                ImGui::InputFloat("Reload End Time",&w.reloadEndTime);
                ImGui::Checkbox("Reload Can Interrupt",&w.reloadCanInterrupt);
            }
            DrawReloadMotion(w,hasPreview);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("ADS / Accuracy")) {
            ImGui::PushID(selection);
            ImGui::InputFloat("Hip Spread Degrees",&w.hipSpreadDegrees); ImGui::InputFloat("ADS Spread Degrees",&w.adsSpreadDegrees);
            ImGui::InputFloat("ADS FOV",&w.adsFovDegrees); ImGui::InputFloat("ADS Transition Time",&w.adsTransitionTime);
            ImGui::InputFloat("ADS Sensitivity Multiplier",&w.adsSensitivityMultiplier);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Ground / Drop")) {
            ImGui::PushID(selection);
            auto& ground=w.groundModel;
            VectorField("Position Offset (m)", ground.positionOffset);
            VectorField("Rotation (deg)", ground.rotationDegrees);
            VectorField("Model Scale", ground.scale);
            ImGui::InputFloat("Contact Offset (m)", &ground.contactOffset, .001f, .01f, "%.4f");
            bool overrideSize=ground.collisionSize.has_value();
            if (ImGui::Checkbox("Override Collision Size", &overrideSize)) {
                if (overrideSize) ground.collisionSize=w.pickupScale * 2;
                else ground.collisionSize.reset();
            }
            if (ground.collisionSize) VectorField("Collision Size (m)", *ground.collisionSize);
            ImGui::Separator();
            auto& drop=w.drop;
            VectorField("Release Velocity (m/s)", drop.initialVelocity);
            VectorField("Angular Velocity (deg/s)", drop.initialAngularVelocity);
            ImGui::InputFloat("Gravity Multiplier", &drop.gravityMultiplier);
            ImGui::InputFloat("Restitution", &drop.restitution);
            ImGui::InputFloat("Friction", &drop.friction);
            ImGui::InputFloat("Angular Damping", &drop.angularDamping);
            ImGui::InputFloat("Sleep Speed (m/s)", &drop.sleepLinearSpeed);
            ImGui::InputFloat("Sleep Spin (deg/s)", &drop.sleepAngularSpeed);
            ImGui::PopID(); ImGui::EndTabItem();
        }
        if (muzzleEffects && ImGui::BeginTabItem("Muzzle Flash")) {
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
