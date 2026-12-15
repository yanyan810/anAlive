#include "WeaponEditor.h"
#include <cstdint>
#include "WeaponEditorUI.h"
#include "imgui_internal.h"
#include <cassert>
#include <iostream>
#include <limits>

using Json=nlohmann::json;
static std::string ReadBytes(const std::string& path) {
    std::ifstream file(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
int main() {
    // Report failed assertions to the test runner without a modal CRT dialog.
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    const std::string path="editor-weapons-test.json",level="editor-level-test.json";
    auto source=Json::parse(ReadBytes("../../resources/Data/weapons.json"));
    source["futureEditorMetadata"]={{"preserve",true}};
    source["weapons"][0]["futureField"]=123;
    source["weapons"][0].erase("ammoPerShot");
    source["weapons"][0].erase("reloadMode");
    source["weapons"][0]["groundModel"]={{"futureField",42},{"collisionSize",{.5f,.1f,.2f}}};
    auto& catalog=source.at("weapons");
    const auto rifleRow=std::find_if(catalog.begin(),catalog.end(),[](const auto& row) { return row["id"]=="rifle"; });
    assert(rifleRow!=catalog.end());
    const auto rifleIndex=static_cast<size_t>(std::distance(catalog.begin(),rifleRow));
    (*rifleRow)["shotEffects"]["futureField"]={{"preserve",true}};
    (*rifleRow)["shotEffects"]["casing"]["futureField"]=42;
    // Keep the view-model test independent of tuned shipping values.
    (*rifleRow)["shotEffects"]["modelScale"]=.29f;
    (*rifleRow)["tracer"]["futureTracerMetadata"]={{"preserve",true}};
    (*rifleRow)["tracer"].erase("glowWidth");
    (*rifleRow)["tracer"].erase("fadeOutTime");
    std::ofstream(path)<<source;
    std::ofstream(level)<<Json{{"weaponSpawnPoints",Json::array({
        {{"id","pickup"},{"position",{0,0,0}},{"weaponPool",{"pistol"}}}})}};
    WeaponSystem live;
    assert(live.Load(path,level,WeaponRandomSettings{true,123}));
    WeaponRuntime runtime;
    assert(live.TryPickup({0,0,0},runtime));
    WeaponEditor editor;
    assert(editor.Open(path,level));
    assert(!editor.Dirty() && editor.Document()==source);
    assert(!editor.Create("","Empty"));
    assert(!editor.Create("bad id","Bad"));
    assert(!editor.Create("pistol","Duplicate"));
    assert(!editor.Create("new_weapon",""));
    assert(editor.Create("new_weapon","New Weapon"));
    assert(editor.entries.back().value.damage>0);
    const size_t newIndex=editor.entries.size()-1;
    int pump=-1;
    for (size_t i=0;i<editor.entries.size();++i) if(editor.entries[i].value.id=="pump_shotgun") pump=static_cast<int>(i);
    assert(pump>=0 && editor.Create("heavy_pump_shotgun","Heavy Pump",pump));
    assert(editor.entries.back().value.reloadMode==WeaponReloadMode::kPerRound);
    assert(editor.entries.back().value.damage==editor.entries[static_cast<size_t>(pump)].value.damage);
    const auto original=ReadBytes(path);
    editor.entries[newIndex].value.damage=-1;
    assert(!editor.Save(level,live) && editor.error.find("damage")!=std::string::npos);
    assert(ReadBytes(path)==original && !live.Find("new_weapon"));
    editor.entries[newIndex].value.damage=31;
    editor.entries[newIndex].value.adsTransitionTime=.01f;
    assert(editor.Save(level,live) && !editor.Dirty());
    assert(live.Find("new_weapon")->damage==31);
    assert(live.Pickups()[0].pickedUp && !live.Pickups()[0].visible); // Saving definitions must not respawn a pickup.
    assert(live.ActualSeed()==123);
    auto saved=Json::parse(ReadBytes(path));
    assert(saved["futureEditorMetadata"]==source["futureEditorMetadata"]);
    assert(saved["weapons"][0]==source["weapons"][0]);
    assert(std::filesystem::exists(path+".debug-backup"));

    // All runtime state is reset by the same Equip used by the UI.
    runtime.Equip(*live.Find("burst_rifle"));
    assert(runtime.TryFire() && runtime.BurstRemaining()>0);
    runtime.Equip(*live.Find("new_weapon"));
    assert(runtime.Magazine()==12 && runtime.Reserve()==60 && runtime.Cooldown()==0);
    assert(!runtime.Reloading() && runtime.BurstRemaining()==0 && runtime.BurstTimer()==0);
    assert(runtime.TryFire() && runtime.StartReload());
    runtime.Equip(*live.Find("heavy_pump_shotgun"));
    assert(!runtime.Reloading() && runtime.ReloadRemaining()==0);

    // Remove current-stage reference: transaction rejects it and preserves live pickups.
    editor.initialWeapon="new_weapon";
    editor.entries.erase(editor.entries.begin());
    const auto beforeDelete=ReadBytes(path);
    assert(!editor.Save(level,live));
    assert(ReadBytes(path)==beforeDelete && live.Find("pistol"));
    assert(editor.Open(path,level));
    // Remove an unreferenced duplicate successfully (equipped runtimes own their definition).
    editor.entries.pop_back();
    assert(editor.Save(level,live) && !live.Find("heavy_pump_shotgun"));
    assert(runtime.Definition().id=="heavy_pump_shotgun");

    // External writes are never overwritten; a directory replacing the temp file simulates I/O failure.
    editor.entries[0].value.damage+=1;
    std::ofstream(path,std::ios::app)<<"\n";
    const auto external=ReadBytes(path);
    assert(!editor.Save(level,live) && ReadBytes(path)==external);
    assert(editor.Open(path,level));
    editor.entries[0].value.damage+=2;
    std::filesystem::create_directory(path+".debug-tmp");
    assert(!editor.Save(level,live) && ReadBytes(path)==external);
    std::filesystem::remove(path+".debug-tmp");
    editor.entries[0].value.damage=std::numeric_limits<float>::infinity();
    assert(!editor.Save(level,live) && ReadBytes(path)==external);
    assert(editor.Open(path,level) && !editor.Dirty());
    auto legacy=source;
    legacy["weapons"][0].erase("adsSpreadDegrees");
    legacy["weapons"][0].erase("maxReserveAmmo");
    std::ofstream(path)<<legacy;
    assert(live.Load(path,level) && editor.Open(path,level));
    const float oldADS=editor.entries[0].value.adsSpreadDegrees;
    const int oldMax=editor.entries[0].value.maxReserveAmmo;
    editor.entries[0].value.reserveAmmo=0;
    editor.entries[0].value.hipSpreadDegrees=4;
    assert(editor.Save(level,live));
    assert(live.Find("pistol")->adsSpreadDegrees==oldADS && live.Find("pistol")->maxReserveAmmo==oldMax);
    auto& groundDraft=editor.entries[0].value;
    groundDraft.groundModel.collisionSize.reset();
    groundDraft.groundModel.positionOffset={.01f,0,-.03f};
    groundDraft.groundModel.rotationDegrees={0,20,90};
    groundDraft.drop.restitution=.4f;
    groundDraft.drop.gravityMultiplier=-1;
    assert(!editor.Save(level,live) && editor.error.find("drop.gravityMultiplier")!=std::string::npos);
    groundDraft.drop.gravityMultiplier=1.1f;
    assert(editor.Save(level,live));
    const auto edited=Json::parse(ReadBytes(path))["weapons"][0];
    assert(edited["groundModel"]["futureField"]==42 && !edited["groundModel"].contains("collisionSize"));
    assert(!edited["groundModel"].contains("scale") && !edited["drop"].contains("initialVelocity"));
    assert(editor.Open(path,level) && !editor.Dirty());
    assert(editor.entries[0].value.groundModel.positionOffset.x==.01f);
    assert(editor.entries[0].value.groundModel.rotationDegrees.y==20);
    assert(editor.entries[0].value.drop.restitution==.4f && live.Find("pistol")->drop.gravityMultiplier==1.1f);

    const auto viewBefore=ReadBytes(path);
    auto expectedRifle=Json::parse(viewBefore)["weapons"][rifleIndex];
    auto& view=*editor.entries[rifleIndex].value.shotEffects;
    assert(view.modelScale==.29f);
    view.modelScale=0;
    assert(!editor.Save(level,live) && editor.error.find("modelScale")!=std::string::npos);
    view.modelScale=.34f;
    assert(editor.Dirty() && ReadBytes(path)==viewBefore && live.Find("rifle")->shotEffects->modelScale==.29f);
    expectedRifle["shotEffects"]["modelScale"]=.34f;
    expectedRifle["reloadMotion"]["gripReferenceScale"]=.29f;
    assert(editor.Document()["weapons"][rifleIndex]==expectedRifle);
    view.viewOffset.x=std::numeric_limits<float>::infinity();
    assert(!editor.Save(level,live) && editor.error.find("viewOffset")!=std::string::npos);
    view.viewOffset.x=.14f;
    view.modelRotationDegrees.z=1e7f;
    assert(!editor.Save(level,live) && editor.error.find("modelRotationDegrees")!=std::string::npos);
    view.modelRotationDegrees.z=4;
    assert(ReadBytes(path)==viewBefore);
    expectedRifle["shotEffects"]["viewOffset"][0]=.14f;
    expectedRifle["shotEffects"]["modelRotationDegrees"][2]=4;
    assert(editor.Save(level,live) && !editor.Dirty());
    const auto viewSaved=Json::parse(ReadBytes(path));
    assert(viewSaved["weapons"][rifleIndex]==expectedRifle && !viewSaved["weapons"][0].contains("shotEffects"));
    assert(editor.Open(path,level) && !editor.Dirty());
    const auto& loadedView=*editor.entries[rifleIndex].value.shotEffects;
    assert(editor.entries[rifleIndex].value.reloadMotion->gripReferenceScale==.29f);
    assert(live.Find("rifle")->reloadMotion->gripReferenceScale==.29f);
    assert(loadedView.modelScale==.34f && loadedView.viewOffset.x==.14f && loadedView.modelRotationDegrees.z==4);
    assert(live.Find("rifle")->shotEffects->modelScale==.34f);

    const auto originalReload=ReadBytes(path);
    auto& reloadDraft=editor.entries[rifleIndex].value;
    reloadDraft.reloadTime=2.55f;
    reloadDraft.reloadMotion->leftReload.rotationDegrees.z=-24;
    reloadDraft.reloadMotion->rightShoulderOffset.y=.025f;
    reloadDraft.reloadMotion->leftReloadFingerGrip=.62f;
    reloadDraft.reloadMotion->armScale=.91f;
    reloadDraft.reloadMotion->rightWristCorrectionDegrees.z=-17;
    reloadDraft.reloadMotion->leftWristCorrectionDegrees.x=9;
    reloadDraft.reloadMotion->leftTransitionClearance.y=-.035f;
    reloadDraft.reloadMotion->keys[1].time=0;
    assert(!editor.Save(level,live) && ReadBytes(path)==originalReload);
    reloadDraft.reloadMotion->keys[1].time=.17f;
    reloadDraft.reloadMotion->keys[1].interpolation=WeaponReloadInterpolation::kLinear;
    assert(editor.Save(level,live) && editor.Open(path,level) && !editor.Dirty());
    const auto* reloadedRifle=live.Find("rifle");
    assert(reloadedRifle->reloadTime==2.55f && reloadedRifle->reloadMotion->leftReload.rotationDegrees.z==-24);
    assert(reloadedRifle->reloadMotion->rightShoulderOffset.y==.025f && reloadedRifle->reloadMotion->leftReloadFingerGrip==.62f);
    assert(reloadedRifle->reloadMotion->armScale==.91f && reloadedRifle->reloadMotion->rightWristCorrectionDegrees.z==-17);
    assert(reloadedRifle->reloadMotion->leftWristCorrectionDegrees.x==9 && reloadedRifle->reloadMotion->leftTransitionClearance.y==-.035f);
    assert(reloadedRifle->reloadMotion->keys[1].time==.17f);
    assert(editor.entries[rifleIndex].value.reloadMotion->keys[1].interpolation==WeaponReloadInterpolation::kLinear);
    auto originalFitting=Json::parse(ReadBytes(path))["weapons"][rifleIndex]["reloadMotion"];
    originalFitting.erase("armProfiles");
    auto& whiteFit=editor.entries[rifleIndex].value.reloadMotion->armProfiles.at("white");
    whiteFit.rightGrip.position.z=-.526f;
    whiteFit.armScale=.79f;
    editor.armProfileId="ema";
    assert(editor.Save(level,live) && editor.Open(path,level) && !editor.Dirty());
    const auto& independent=*live.Find("rifle")->reloadMotion;
    assert(editor.armProfileId=="ema" && live.ArmProfileId()=="ema" && independent.FittingFor("").armScale==.91f);
    assert(independent.FittingFor("white").armScale==.79f && independent.FittingFor("white").rightGrip.position.z==-.526f);
    assert(independent.keys[1].time==.17f);
    auto savedFitting=Json::parse(ReadBytes(path))["weapons"][rifleIndex]["reloadMotion"];
    savedFitting.erase("armProfiles");
    assert(savedFitting==originalFitting);
    editor.armProfileId.clear();
    assert(editor.Save(level,live) && editor.Open(path,level) && live.ArmProfileId().empty());
    editor.entries[rifleIndex].value.reloadMotion.reset();
    assert(!editor.Document()["weapons"][rifleIndex].contains("reloadMotion"));
    assert(editor.Open(path,level) && editor.entries[rifleIndex].value.reloadMotion);

    for (const auto* id:{"burst_rifle","smg","auto_shotgun","Revolver"}) {
        const auto row=std::find_if(editor.entries.begin(),editor.entries.end(),
            [id](const auto& entry) { return entry.value.id==id; });
        assert(row!=editor.entries.end() && row->value.reloadMotion);
        auto& motion=*row->value.reloadMotion;
        motion.leftSupport.position.z+=.015f;
        const float expectedSupport=motion.leftSupport.position.z;
        motion.keys[1].leftHandOffset.y=.025f;
        motion.keys[1].leftFingerCurlOffset=-.07f;
        const auto before=ReadBytes(path);
        if (row->value.reloadMode==WeaponReloadMode::kPerRound) {
            motion.keys[1].boundary=WeaponReloadKeyBoundary::kLoopEnd;
            assert(!editor.Save(level,live) && ReadBytes(path)==before);
            motion.keys[1].boundary=WeaponReloadKeyBoundary::kNone;
        }
        assert(editor.Save(level,live) && editor.Open(path,level) && !editor.Dirty());
        const auto& savedMotion=*live.Find(id)->reloadMotion;
        assert(savedMotion.leftSupport.position.z==expectedSupport && savedMotion.keys[1].leftHandOffset.y==.025f &&
            savedMotion.keys[1].leftFingerCurlOffset==-.07f);
        if (live.Find(id)->reloadMode==WeaponReloadMode::kPerRound)
            assert(std::count_if(savedMotion.keys.begin(),savedMotion.keys.end(),[](const auto& key) {
                return key.boundary!=WeaponReloadKeyBoundary::kNone;
            })==2);
    }

    const auto smgRow=std::find_if(editor.entries.begin(),editor.entries.end(),[](const auto& entry) { return entry.value.id=="smg"; });
    assert(smgRow!=editor.entries.end() && smgRow->value.shotEffects && smgRow->value.groundModel.collisionSize);
    const float smgMuzzleDepth=smgRow->value.shotEffects->muzzle.position.z;
    smgRow->value.shotEffects->modelScale=.45f;
    smgRow->value.groundModel.scale={.57f,.57f,.57f};
    smgRow->value.drop.restitution=.23f;
    assert(editor.Save(level,live) && editor.Open(path,level) && !editor.Dirty());
    const auto* savedSmg=live.Find("smg");
    assert(savedSmg->shotEffects->modelScale==.45f && savedSmg->groundModel.scale.x==.57f && savedSmg->drop.restitution==.23f);
    assert(savedSmg->shotEffects->muzzle.position.z==smgMuzzleDepth && savedSmg->tracer->enabled);
    const float savedSmgBrightness=savedSmg->tracer->brightness;

    // The same owned definition copied by Test Weapon must carry unsaved tracer values.
    const auto beforeTracer=ReadBytes(path);
    auto& tracerDraft=editor.entries[rifleIndex].value;
    assert(tracerDraft.tracer && !editor.entries[0].value.tracer);
    const auto originalTrail=*live.Find("rifle")->tracer;
    tracerDraft.tracer->brightness=2.3f;
    tracerDraft.tracer->width=.013f;
    tracerDraft.tracer->trailLength=3.2f;
    tracerDraft.tracer->lifetime=.41f;
    tracerDraft.tracer->coreColor={.2f,.4f,.7f};
    tracerDraft.tracer->glowColor={.1f,.3f,.5f};
    runtime.Equip(tracerDraft);
    assert(runtime.Definition().tracer->brightness==2.3f &&
        runtime.Definition().tracer->width==.013f && live.Find("rifle")->tracer->brightness==originalTrail.brightness);
    assert(runtime.Definition().bulletSpeed==live.Find("rifle")->bulletSpeed &&
        runtime.Definition().hipSpreadDegrees==live.Find("rifle")->hipSpreadDegrees &&
        runtime.Definition().damage==live.Find("rifle")->damage &&
        runtime.Definition().pelletCount==live.Find("rifle")->pelletCount && ReadBytes(path)==beforeTracer);
    const auto tracerDocument=editor.Document()["weapons"][rifleIndex]["tracer"];
    assert(tracerDocument["futureTracerMetadata"]["preserve"]==true &&
        tracerDocument["glowWidth"]==originalTrail.glowWidth && tracerDocument["fadeOutTime"]==originalTrail.fadeOutTime);
    assert(editor.Save(level,live) && editor.Open(path,level) && !editor.Dirty());
    const auto& savedTracer=*live.Find("rifle")->tracer;
    assert(savedTracer.brightness==2.3f && savedTracer.width==.013f && savedTracer.trailLength==3.2f &&
        savedTracer.lifetime==.41f && savedTracer.coreColor.z==.7f && savedTracer.glowColor.x==.1f &&
        savedTracer.fadeOutTime==originalTrail.fadeOutTime && savedTracer.glowWidth==originalTrail.glowWidth);
    assert(!live.Find("pistol")->tracer && live.Find("smg")->tracer->brightness==savedSmgBrightness);

    // Render real ImGui frames without a GPU: catches table/child/tab stack errors.
    std::filesystem::create_directories("resources/Data");
    std::filesystem::copy_file(path,"resources/Data/weapons.json",std::filesystem::copy_options::overwrite_existing);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.DisplaySize={1280,800}; io.DeltaTime=1.0f/60; io.IniFilename=nullptr;
    unsigned char* pixels=nullptr; int width=0,height=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    WeaponEditorUI ui; ui.visible=true;
    for (int32_t i=0;i<3;++i) {
        ImGui::NewFrame(); assert(!ui.Draw(live,level,true)); ImGui::Render();
        if (i>0) assert(ImGui::GetDrawData()->TotalVtxCount>0);
    }
    int previews=0, muzzlePanels=0;
    const auto drawLightingWindow=[] {
        ImGui::SetNextWindowPos({901,14},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({365,550},ImGuiCond_FirstUseEver);
        ImGui::Begin("Lighting Editor");
        ImGui::End();
    };
    const auto drawShowroomEditor=[&] {
        ImGui::NewFrame();
        assert(!ui.Draw(live,level,true,[&] { ++previews; ImGui::TextUnformatted("3D scene texture"); },{}, {},
            [&](const WeaponDefinition& selected) {
                assert(&selected==ui.Selected() && selected.id=="pistol");
                ++muzzlePanels;
                ImGui::TextUnformatted("Muzzle effect controls");
            }));
        drawLightingWindow();
        ImGui::Render();
    };
    drawShowroomEditor(); drawShowroomEditor();
    assert(muzzlePanels==0);
    auto& tabBars=ImGui::GetCurrentContext()->TabBars;
    for (int32_t i=0;i<tabBars.GetMapSize();++i) {
        auto* tabBar=tabBars.TryGetMapData(i);
        if (!tabBar) continue;
        for (auto& tab:tabBar->Tabs) {
            if (std::string_view(ImGui::TabBarGetTabName(tabBar,&tab))==EditorLang::LabelMuzzleFlash()) {
                tabBar->NextSelectedTabId=tab.ID;
            }
        }
    }
    drawShowroomEditor();
    assert(previews==3 && muzzlePanels==1);
    const auto editorId=ImGui::FindWindowByName(EditorLang::LabelWeaponEditor())->ID;
    EditorLang::japanese=!EditorLang::japanese;
    ui.mode=WeaponEditorMode::Test;
    ImGui::NewFrame();
    assert(!ui.Draw(live,level,true,[&] { ++previews; }));
    drawLightingWindow();
    ImGui::Render(); assert(previews==3);
    ui.mode=WeaponEditorMode::Edit;
    drawShowroomEditor();
    assert(ImGui::FindWindowByName(EditorLang::LabelWeaponEditor())->ID==editorId);
    assert(muzzlePanels==2);
    assert(ImGui::IsWindowAbove(ImGui::FindWindowByName("Lighting Editor"),ImGui::FindWindowByName(EditorLang::LabelWeaponEditor())));
    // Test equips an owned draft copy: no save, no live definition replacement.
    const auto diskBeforeTest=ReadBytes(path);
    const float savedInterval=live.Find("pistol")->fireInterval;
    editor.entries[0].value.fireInterval=0.1f;
    runtime.Equip(editor.entries[0].value);
    assert(runtime.TryFire());
    runtime.Update(0.099f); assert(!runtime.TryFire());
    runtime.Update(0.002f); assert(runtime.TryFire());
    assert(editor.Dirty() && ReadBytes(path)==diskBeforeTest);
    assert(live.Find("pistol")->fireInterval==savedInterval);
    ImGui::DestroyContext();
    std::cout<<"Weapon Editor tests passed: view model scale 0.29 to 0.34, offset and rotation validation, preservation of shot effects and unknown fields, transactional save/reload, create/duplicate/delete, pickup and equip state.\n";
}
