#include "WeaponSystem.h"
#include <cstdint>
#include "StageProgress.h"
#include "EnemyParts.h"
#include "StageWorld.h"
#include "PickupAim.h"
#include "WeaponReloadPose.h"
#include <nlohmann/json.hpp>
#include <cassert>
#include <fstream>
#include <iostream>
#include <limits>

using nlohmann::json;
static json Read(const char* path) { std::ifstream file(path); return json::parse(file); }
static void Save(const json& weapons, const json& level) {
    std::ofstream("weapon-test.json") << weapons;
    std::ofstream("weapon-level-test.json") << level;
}
static void TestShotEffects(const json& definitions, const json& level) {
    Save(definitions, level);
    WeaponSystem system;
    assert(system.Load("weapon-test.json", "weapon-level-test.json"));
    for (const auto* id : {"pistol", "shotgun"})
        assert(!system.Find(id)->shotEffects);
    for (const auto* id : {"smg", "Revolver", "auto_shotgun", "rifle", "burst_rifle"}) {
        const auto& effects = system.Find(id)->shotEffects;
        assert(effects && effects->muzzle.enabled && effects->recoil.backwardDistance > 0);
        const std::string_view weaponId{id};
        assert(effects->casing.enabled == (weaponId != "Revolver" && weaponId != "smg"));
    }
    assert(system.Find("smg")->tracer && system.Find("smg")->tracer->enabled);
    auto burst = *system.Find("burst_rifle");
    burst.burstCount = 4;
    burst.burstInterval = .07f;
    WeaponRuntime weapon;
    WeaponShotTimes shots;
    assert(weapon.Equip(burst));
    assert(weapon.Step(.02f, true, true, false, &shots) == 1);
    assert(shots.count == 1 && shots.elapsed[0] == .02f);
    assert(weapon.Step(.23f, false, false, false, &shots) == 3 && shots.count == 3);
    for (size_t i = 0; i < shots.count; ++i)
        assert(std::abs(shots.elapsed[i] - .07f * static_cast<float>(i + 1)) < 1e-5f);
    assert(weapon.Step(0, true, true, false, &shots) == 0 && shots.count == 0);
    burst.burstInterval = 0;
    assert(weapon.Equip(burst));
    assert(weapon.Step(.02f, true, true, false, &shots) == 4 && shots.count == 4);
    for (size_t i = 0; i < shots.count; ++i) assert(shots.elapsed[i] == .02f);

    auto invalid = definitions;
    invalid["weapons"][0]["shotEffects"]["muzzleFlash"]["direction"] = {0, 0, 0};
    Save(invalid, level);
    assert(!system.Load("weapon-test.json", "weapon-level-test.json"));
    assert(system.Error().find("pistol.shotEffects") != std::string::npos && system.Find("rifle")->shotEffects);
    std::cout << "Shot effects tests passed: legacy settings, five presets, burst timing, rejected shots and invalid direction.\n";
}
static void TestCrosshairKick(const json& definitions, const json& level) {
    Save(definitions, level);
    WeaponSystem system;
    assert(system.Load("weapon-test.json", "weapon-level-test.json"));
    WeaponRuntime weapon;
    WeaponShotTimes shots;
    const auto near = [](float a, float b) { return std::abs(a - b) < .001f; };

    auto revolver = *system.Find("Revolver");
    revolver.magazineSize = 1;
    assert(weapon.Equip(revolver));
    assert(weapon.Step(0, true, true, false, &shots) == 1);
    const float single = AdvanceWeaponCrosshairKick(0, revolver.crosshairKick, 0, shots);
    assert(near(single, 24.0f));
    assert(weapon.Step(revolver.crosshairKick.recoveryHalfLifeSeconds, true, true, false, &shots) == 0);
    assert(near(AdvanceWeaponCrosshairKick(single, revolver.crosshairKick,
        revolver.crosshairKick.recoveryHalfLifeSeconds, shots), 12.0f));
    assert(weapon.Step(1.0f, true, true, false, &shots) == 0 && shots.count == 0);

    const auto& autoShotgun = *system.Find("auto_shotgun");
    assert(autoShotgun.pelletCount == 6 && weapon.Equip(autoShotgun));
    assert(weapon.Step(0, true, true, false, &shots) == 1);
    float automatic = AdvanceWeaponCrosshairKick(0, autoShotgun.crosshairKick, 0, shots);
    assert(near(automatic, 18.0f));
    for (int32_t i = 0; i < 3; ++i) {
        assert(weapon.Step(autoShotgun.fireInterval, false, true, false, &shots) == 1);
        const float next = AdvanceWeaponCrosshairKick(automatic, autoShotgun.crosshairKick,
            autoShotgun.fireInterval, shots);
        assert(next > automatic && next <= autoShotgun.crosshairKick.maxExtraGapPixels);
        automatic = next;
    }
    assert(weapon.Step(1.0f, false, false, false, &shots) == 0);
    assert(AdvanceWeaponCrosshairKick(automatic, autoShotgun.crosshairKick, 1.0f, shots) < 2.0f);

    const auto& rifle = *system.Find("rifle");
    assert(rifle.crosshairKick.gapPerShotPixels < autoShotgun.crosshairKick.gapPerShotPixels);
    const auto& burst = *system.Find("burst_rifle");
    assert(weapon.Equip(burst) && weapon.Step(0, true, true, false, &shots) == 1);
    const float first = AdvanceWeaponCrosshairKick(0, burst.crosshairKick, 0, shots);
    assert(weapon.Step(.2f, false, false, false, &shots) == 2);
    const float oneFrame = AdvanceWeaponCrosshairKick(first, burst.crosshairKick, .2f, shots);

    assert(weapon.Equip(burst) && weapon.Step(0, true, true, false, &shots) == 1);
    float splitFrames = first;
    for (int32_t i = 0; i < 2; ++i) {
        assert(weapon.Step(.07f, false, false, false, &shots) == 1);
        const float next = AdvanceWeaponCrosshairKick(splitFrames, burst.crosshairKick, .07f, shots);
        assert(next > splitFrames);
        splitFrames = next;
    }
    assert(weapon.Step(.06f, false, false, false, &shots) == 0);
    splitFrames = AdvanceWeaponCrosshairKick(splitFrames, burst.crosshairKick, .06f, shots);
    assert(near(oneFrame, splitFrames));

    const auto& legacy = system.Find("pistol")->crosshairKick;
    assert(near(legacy.gapPerShotPixels, WeaponCrosshairKickSettings{}.gapPerShotPixels));
    auto invalid = definitions;
    invalid["weapons"][0]["crosshairKick"]["recoveryHalfLifeSeconds"] = 0;
    Save(invalid, level);
    assert(!system.Load("weapon-test.json", "weapon-level-test.json"));
    std::cout << "Crosshair kick tests passed: presets, dry fire, per-trigger pellets, automatic accumulation and frame-independent burst timing.\n";
}

static void TestReusableDrops(const json& definitions) {
    const json level={{"weaponSpawnPoints",json::array({
        {{"id","source"},{"position",{0,.25f,0}},{"weaponPool",{"smg"}}}})}};
    Save(definitions,level); WeaponSystem system;
    assert(system.Load("weapon-test.json","weapon-level-test.json",WeaponRandomSettings{true,42}));
    StageWorld world; world.playerGravity=true;
    StageCollider floor; floor.local={{-10,-.5f,-10},{10,0,10}}; floor.UpdateMatrices(); world.colliders.push_back(floor);
    WeaponRuntime held; assert(held.Equip(*system.Find("rifle")));
    for (int32_t i=0;i<5;++i) { assert(held.TryFire()); held.Update(1); }
    assert(held.StartReload()); held.Update(100);
    for (int32_t i=0;i<3;++i) { assert(held.TryFire()); held.Update(1); }
    assert(held.StartReload()); held.Update(.01f);
    const int magazine=held.Magazine(),reserve=held.Reserve();
    assert(system.TryPickup({},held,&world));
    assert(held.Definition().id=="smg" && system.Pickups().size()==2);
    const auto dropped=system.Pickups()[1];
    assert(dropped.savedWeapon && dropped.weaponId=="rifle" && dropped.savedWeapon->Magazine()==magazine && dropped.savedWeapon->Reserve()==reserve);
    assert(!dropped.savedWeapon->Reloading() && dropped.savedWeapon->ReloadRemaining()==0);
    assert(held.TryFire() && held.StartReload());
    held.Update(100);
    assert(held.Reserve()<held.Definition().reserveAmmo);
    for (int32_t i=0;i<12;++i) {
        assert(held.TryFire() && held.StartReload());
        const auto reload=held.ReloadRemaining(),cooldown=held.Cooldown();
        assert(system.Nearest({})==0 && system.TryPickup({},held,&world));
        assert(system.Pickups().size()==2);
        assert(system.Pickups()[0].visible && !system.Pickups()[0].pickedUp && !system.Pickups()[0].savedWeapon);
        assert(system.Pickups()[0].weaponId=="smg" && held.Magazine()==held.Definition().magazineSize);
        assert(held.Reserve()==held.Definition().reserveAmmo && held.Reloading());
        assert(held.ReloadRemaining()==reload && held.Cooldown()==cooldown);
        held.Update(100);
    }
    const auto count=system.Pickups().size();
    assert(dropped.dropMotion && dropped.dropMotion->active && dropped.position.y>.8f);
    for (int32_t frame=0; frame<180; ++frame) system.UpdateDrops(1.0f/60, &world);
    const auto resting=system.Pickups()[1].position;
    const auto feet=yanEngine::Vector3{resting.x,0,resting.z};
    StageWorld voidWorld; voidWorld.playerGravity=true;
    auto duplicate=system;
    auto customRifle=*system.Find("rifle");
    customRifle.damage+=1;
    WeaponRuntime same; assert(same.Equip(customRifle) && same.TryFire());
    assert(duplicate.Nearest(feet)==1 && duplicate.TryPickup(feet,same,&voidWorld));
    assert(duplicate.Pickups().size()==count && !duplicate.Pickups()[1].visible && duplicate.Pickups()[1].pickedUp);
    assert(same.Definition().damage==customRifle.damage && same.Magazine()==customRifle.magazineSize);
    assert(same.Reserve()==customRifle.reserveAmmo && same.Cooldown()==customRifle.fireInterval);
    assert(system.Nearest(feet)==1 && system.TryPickup(feet,held,&world));
    assert(held.Definition().id=="rifle" && held.Magazine()==magazine && held.Reserve()==reserve);
    assert(system.Pickups().size()==count && system.Pickups()[1].savedWeapon->Definition().id=="smg");
    assert(held.Update(100)==0 && held.Magazine()==magazine && held.Reserve()==reserve);
    auto snapshot=system;
    assert(system.ReloadForEditor("weapon-test.json","weapon-level-test.json"));
    assert(system.Pickups().size()==count && system.Pickups()[1].spawnPointId==snapshot.Pickups()[1].spawnPointId);
    held={}; const auto loose=system.Pickups()[1];
    assert(loose.dropMotion->active && system.Nearest(loose.position)==1);
    assert(system.TryPickup(loose.position,held,&world));
    assert(!system.Pickups()[1].visible && system.Pickups()[1].pickedUp && snapshot.Pickups()[1].visible);
    const auto size=system.Pickups().size();
    assert(held.Equip(*system.Find("rifle")));
    assert(system.TryPickup({},held,&world) && system.Pickups().size()==size && system.Pickups()[1].visible);
    system.ResetPickups(); assert(system.Pickups().size()==1 && system.Pickups()[0].visible && system.ActualSeed()==42);
    for (const char* id:{"burst_rifle","pump_shotgun","pistol"}) {
        system.ResetPickups(); assert(held.Equip(*system.Find(id)) && held.TryFire());
        if (held.Definition().reloadMode==WeaponReloadMode::kPerRound) {
            held.Update(1); assert(held.StartReload()); held.Update(held.Definition().reloadStartTime*.5f);
        }
        const auto ammo=held.Magazine(),stock=held.Reserve();
        assert(system.TryPickup({},held,&world));
        auto droppedWeapon=*system.Pickups()[1].savedWeapon;
        assert(droppedWeapon.BurstRemaining()==0 && !droppedWeapon.Reloading());
        assert(droppedWeapon.Update(100)==0 && droppedWeapon.Magazine()==ammo && droppedWeapon.Reserve()==stock);
        assert(droppedWeapon.InfiniteReserveAmmo()==system.Find(id)->infiniteReserveAmmo);
    }
    system.ResetPickups(); auto empty=*system.Find("rifle"); empty.magazineSize=empty.ammoPerShot; empty.reserveAmmo=0;
    assert(held.Equip(empty) && held.TryFire() && held.Magazine()==0);
    assert(system.TryPickup({},held,&world));
    assert(system.Pickups()[1].savedWeapon->Magazine()==0 && system.Pickups()[1].savedWeapon->Reserve()==0);
    // Nearby wall: a preferred drop must stay in front of it, on this floor.
    StageCollider wall; wall.local={{.6f,0,-3},{.8f,3,3}}; wall.UpdateMatrices(); world.colliders.push_back(wall);
    system.ResetPickups(); assert(held.Equip(*system.Find("rifle")) && system.TryPickup({},held,&world));
    for (int32_t frame=0; frame<180; ++frame) {
        system.UpdateDrops(1.0f/60, &world);
        const auto& motion=*system.Pickups()[1].dropMotion;
        assert(motion.position.x + motion.radius <= .601f);
    }
    // Unsafe floorless exchange is atomic and retains the equipped ammunition.
    system.ResetPickups(); assert(held.Equip(*system.Find("rifle")) && held.TryFire());
    const auto before=held; assert(!system.TryPickup({},held,&voidWorld));
    assert(system.Pickups().size()==1 && held.Definition().id==before.Definition().id && held.Magazine()==before.Magazine());
    std::cout<<"Reusable pickup/drop tests passed: unlimited sources, same-ID ammo reset without drops, exact magazine/reserve, empty weapon, infinite reserve, reload/burst on exchange, slot reuse, reset/editor/snapshot, floor/wall safety and atomic failure.\n";
}
static void TestDropRelocation(const json& definitions) {
    const json level={{"weaponSpawnPoints",json::array({
        {{"id","smg-source"},{"position",{0,.25f,0}},{"weaponPool",{"smg"}}},
        {{"id","revolver-source"},{"position",{8,.25f,0}},{"weaponPool",{"Revolver"}}}
    })}};
    Save(definitions,level);
    WeaponSystem system;
    assert(system.Load("weapon-test.json","weapon-level-test.json"));
    StageWorld world; world.playerGravity=true;
    StageCollider floor; floor.local={{-10,-.5f,-10},{20,0,10}}; floor.UpdateMatrices();
    world.colliders.push_back(floor);
    WeaponRuntime held;
    assert(held.Equip(*system.Find("Revolver")));
    assert(system.TryPickup({},held,&world) && held.Definition().id=="smg");
    assert(system.TryPickup({8,0,0},held,&world) && held.Definition().id=="Revolver");
    assert(system.Pickups().size()==4);
    const auto firstRevolver=system.Pickups()[2];
    const auto firstSmg=system.Pickups()[3];
    assert(firstRevolver.weaponId=="Revolver" && firstSmg.weaponId=="smg");

    assert(system.TryPickup({-.5f,0,0},held,&world) && held.Definition().id=="smg");
    assert(system.Pickups().size()==4 && system.Pickups()[2].spawnPointId==firstRevolver.spawnPointId);
    assert(StageLength(system.Pickups()[2].position-firstRevolver.position)>.4f);
    assert(system.Pickups()[2].dropMotion->active);
    assert(held.TryFire() && held.StartReload());
    held.Update(100);
    assert(held.TryFire());
    const int magazine=held.Magazine(),reserve=held.Reserve();
    const yanEngine::Vector3 nextDrop{7.5f,0,0};
    StageWorld voidWorld; voidWorld.playerGravity=true;
    assert(!system.TryPickup(nextDrop,held,&voidWorld));
    assert(system.Pickups().size()==4 && StageLength(system.Pickups()[3].position-firstSmg.position)==0);
    assert(held.Definition().id=="smg" && held.Magazine()==magazine && held.Reserve()==reserve);
    assert(system.TryPickup(nextDrop,held,&world,.5f) && held.Definition().id=="Revolver");
    assert(system.Pickups().size()==4);
    const auto relocatedSmg=system.Pickups()[3];
    assert(relocatedSmg.spawnPointId==firstSmg.spawnPointId && relocatedSmg.rotation.y==.5f);
    assert(StageLength(relocatedSmg.position-firstSmg.position)>.3f);
    assert(relocatedSmg.dropMotion->active);
    assert(relocatedSmg.savedWeapon && relocatedSmg.savedWeapon->Magazine()==magazine && relocatedSmg.savedWeapon->Reserve()==reserve);
    auto airborneSystem=system;
    auto airborneHeld=held;
    assert(airborneSystem.Nearest(relocatedSmg.position)==3);
    assert(airborneSystem.TryPickup(relocatedSmg.position,airborneHeld,&world));
    assert(airborneHeld.Definition().id=="smg" && airborneHeld.Magazine()==magazine && airborneHeld.Reserve()==reserve);

    // Exchanging with an existing drop must consume that pickup even if the
    // outgoing weapon can reuse a different drop's slot.
    for (int32_t frame=0; frame<180; ++frame) system.UpdateDrops(1.0f/60, &world);
    assert(!system.Pickups()[3].dropMotion->active);
    const auto smgPosition=system.Pickups()[3].position;
    const yanEngine::Vector3 smgFeet{smgPosition.x,0,smgPosition.z};
    assert(system.Nearest(smgFeet)==3 && system.TryPickup(smgFeet,held,&world));
    assert(held.Definition().id=="smg" && held.Magazine()==magazine && held.Reserve()==reserve);
    assert(!system.Pickups()[3].visible && system.Pickups()[3].pickedUp);
    assert(system.Pickups()[2].spawnPointId==firstRevolver.spawnPointId && system.Pickups()[2].position.x>smgFeet.x);
    for (int32_t i=0;i<12;++i) {
        assert(system.TryPickup({8,0,0},held,&world) && system.TryPickup({},held,&world));
        assert(system.Pickups().size()==4 && system.Pickups()[2].visible && system.Pickups()[3].visible);
    }
    assert(system.Pickups()[0].visible && !system.Pickups()[0].savedWeapon && system.Pickups()[0].position.x==0);
    assert(system.Pickups()[1].visible && !system.Pickups()[1].savedWeapon && system.Pickups()[1].position.x==8);
    std::cout<<"Drop relocation tests passed: Revolver/SMG swaps, current ammo and transform, unsafe drop, ground exchange and unchanged stage sources.\n";
}
static void TestDropMotion(const WeaponSystem& system) {
    const auto addBox=[](StageWorld& world, const yanEngine::AABB& box) {
        StageCollider collider;
        collider.local=box;
        collider.UpdateMatrices();
        world.colliders.push_back(collider);
    };
    StageWorld flat;
    flat.playerGravity=true;
    addBox(flat, {{-8,-.25f,-8},{8,0,8}});
    const auto& revolver=*system.Find("Revolver");
    const auto run=[&](const WeaponDefinition& weapon, int fps) {
        auto drop=WeaponDropMotion::Start(weapon, {}, 0, 1.1f, &flat);
        assert(drop && drop->position.y>1 && drop->velocity.x>0 && drop->velocity.z>0);
        bool falling=false, bounced=false, rolled=false;
        for (int32_t frame=0; frame<fps*3; ++frame) {
            drop->Update(1.0f/static_cast<float>(fps), weapon.drop, &flat);
            assert(drop->GroundPose().position.y>=-.003f);
            falling|=drop->velocity.y<-.5f;
            bounced|=falling && drop->velocity.y>.1f;
            rolled|=drop->rotation.y>.1f;
        }
        assert(bounced && rolled && !drop->active);
        assert(drop->rotation.x==0 && drop->rotation.z==0 && StageLength(drop->velocity)==0);
        assert(std::abs(drop->GroundPose().position.y)<.005f);
        const auto stopped=drop->position;
        drop->Update(1, weapon.drop, &flat);
        assert(StageLength(drop->position-stopped)==0);
        return *drop;
    };
    for (const auto* weapon : {&revolver,system.Find("smg")}) {
        const auto baseline=run(*weapon,60);
        for (int32_t fps : {30,144}) {
            const auto actual=run(*weapon,fps);
            assert(StageLength(actual.position-baseline.position)<.005f);
            assert(StageLength(actual.rotation-baseline.rotation)<.005f);
        }
    }

    StageWorld stairs;
    stairs.playerGravity=true;
    addBox(stairs,{{-3,-.25f,-3},{3,0,.15f}});
    addBox(stairs,{{-3,-.55f,.15f},{3,-.3f,.65f}});
    addBox(stairs,{{-3,-.85f,.65f},{3,-.6f,1.15f}});
    addBox(stairs,{{-3,-1.25f,1.15f},{3,-1,6}});
    auto testWeapon=revolver;
    testWeapon.drop.initialVelocity={0,0,2.4f};
    auto stairDrop=WeaponDropMotion::Start(testWeapon, {}, 0, .65f, &stairs);
    assert(stairDrop);
    for (int32_t frame=0; frame<360; ++frame) stairDrop->Update(1.0f/144, testWeapon.drop, &stairs);
    assert(!stairDrop->active && stairDrop->position.z>1.15f);
    assert(stairDrop->GroundPose().position.y<-.59f && stairDrop->GroundPose().position.y>=-1.005f);

    const auto& smg=*system.Find("smg");
    auto smgStairDrop=WeaponDropMotion::Start(smg, {}, 0, 1.1f, &stairs);
    assert(smgStairDrop);
    for (int32_t frame=0; frame<720; ++frame) smgStairDrop->Update(1.0f/144,smg.drop,&stairs);
    assert(!smgStairDrop->active && smgStairDrop->GroundPose().position.y<-.295f);

    for (const char* id : {"smg","Revolver","rifle","burst_rifle","auto_shotgun"}) {
        const auto& definition=*system.Find(id);
        assert(definition.groundModel.collisionSize && definition.shotEffects);
        const auto path=std::string("../../resources/weapons/")+id+"/"+id+".gltf";
        const auto asset=json::parse(std::ifstream(path));
        yanEngine::AABB bounds{{100,100,100},{-100,-100,-100}};
        for (const auto& mesh : asset["meshes"]) for (const auto& primitive : mesh["primitives"]) {
            const auto& position=asset["accessors"][primitive["attributes"]["POSITION"].get<size_t>()];
            bounds.min={std::min(bounds.min.x, position["min"][0].get<float>()),
                std::min(bounds.min.y, position["min"][1].get<float>()),
                std::min(bounds.min.z, position["min"][2].get<float>())};
            bounds.max={std::max(bounds.max.x, position["max"][0].get<float>()),
                std::max(bounds.max.y, position["max"][1].get<float>()),
                std::max(bounds.max.z, position["max"][2].get<float>())};
        }
        const auto pose=PlaceWeaponOnGround({2,.9f,3},{0,.7f,0},flat,0);
        const auto model=WeaponGroundModelWorld(bounds,definition.groundModel,pose);
        const auto rest=yanEngine::TransformAABB(bounds,model);
        assert(std::abs(rest.min.y-definition.groundModel.contactOffset)<.001f);
        assert(rest.max.y-rest.min.y<.17f);
        assert(std::abs((rest.max.x+rest.min.x)*.5f-2)<.001f);
        assert(std::abs((rest.max.z+rest.min.z)*.5f-3)<.001f);
    }
    assert(!system.Find("pistol")->groundModel.collisionSize);
    std::cout<<"Ground weapons passed: five asset bounds, bounce, spin, stairs, sleep and 30/60/144 FPS.\n";
}

static void TestInfiniteReserve(const WeaponSystem& system) {
    for (const auto& source:system.Definitions()) if (source.slot==WeaponSlot::kSub) {
        assert(source.infiniteReserveAmmo);
        auto definition=source; definition.reserveAmmo=definition.maxReserveAmmo=0;
        WeaponRuntime weapon; assert(weapon.Equip(definition));
        assert(weapon.InfiniteReserveAmmo() && !weapon.InfiniteAmmo());
        for (int32_t cycle=0;cycle<4;++cycle) {
            int shots=0;
            while (weapon.Magazine()>=definition.ammoPerShot) {
                assert(weapon.TryFire()); ++shots; shots+=weapon.Update(10);
            }
            assert(shots==definition.magazineSize/definition.ammoPerShot && !weapon.TryFire());
            assert(weapon.StartReload());
            if (definition.reloadMode==WeaponReloadMode::kMagazine && definition.reloadTime>.01f) {
                weapon.Update(.001f); assert(weapon.Magazine()==0 && weapon.Reloading());
            }
            weapon.Update(10000);
            assert(!weapon.Reloading() && weapon.Magazine()==definition.magazineSize && weapon.Reserve()==0);
        }
        assert(weapon.Equip(*system.Find("smg")) && !weapon.InfiniteReserveAmmo());
    }
    std::cout<<"Infinite reserve passed: all Sub weapons, finite magazines/dry fire, timed magazine/per-round reloads, zero reserves, repeated refills and finite Main equip.\n";
}
static void TestInfiniteAmmo(const WeaponSystem& system) {
    WeaponRuntime weapon;
    for (const char* id : {"pistol","smg","burst_rifle","pump_shotgun"}) {
        auto definition = *system.Find(id);
        definition.magazineSize = definition.ammoPerShot;
        definition.reserveAmmo = 0;
        weapon.Equip(definition);
        assert(!weapon.InfiniteAmmo());
        weapon.SetInfiniteAmmo(true);
        for (int32_t i=0; i<100; ++i) {
            assert(weapon.Step(1,true,true,true)==1);
            const int extra = weapon.Step(1,false,false,false);
            assert(extra==(definition.fireMode==WeaponFireMode::kBurst ? definition.burstCount-1 : 0));
            assert(weapon.Magazine()==definition.magazineSize && weapon.Reserve()==0 && !weapon.Reloading());
        }
        assert(!weapon.StartReload());
        weapon.Equip(definition); // New game/equip returns to finite ammunition.
        assert(!weapon.InfiniteAmmo() && weapon.TryFire());
        weapon.Update(10);
        assert(!weapon.TryFire() && weapon.Magazine()==0);
    }
    weapon.Equip(*system.Find("pistol"));
    assert(weapon.TryFire() && weapon.StartReload());
    const auto cooldown = weapon.Cooldown();
    weapon.SetInfiniteAmmo(true);
    assert(!weapon.Reloading() && weapon.ReloadRemaining()==0 && weapon.Cooldown()==cooldown);
    assert(!weapon.TryFire()); // Unlimited ammo must still respect fire cadence.
    weapon.Update(1);
    assert(weapon.TryFire());
    std::cout << "Infinite ammo tests passed: repeated semi/full/burst/per-round shots, reload suppression, cadence, finite equip reset.\n";
}
static void TestExtendedModes(const WeaponSystem& system) {
    const auto pistol=*system.Find("pistol");
    const auto smg=*system.Find("smg");
    const auto burst=*system.Find("burst_rifle");
    const auto pump=*system.Find("pump_shotgun");
    const auto automatic=*system.Find("auto_shotgun");
    assert(pump.reloadMode==WeaponReloadMode::kPerRound && pump.pelletCount==8);
    assert(automatic.fireMode==WeaponFireMode::kFullAuto && automatic.pelletCount==6);
    assert(burst.fireMode==WeaponFireMode::kBurst && burst.burstCount==3);
    WeaponRuntime weapon;
    weapon.Equip(pistol);
    assert(weapon.Step(0,true,true,false)==1);
    assert(weapon.Step(1,false,true,false)==0); // SemiAuto held
    assert(weapon.Step(0,true,true,false)==1);
    weapon.Equip(smg);
    assert(weapon.Step(0,true,true,false)==1);
    assert(weapon.Step(.04f,false,true,false)==0);
    assert(weapon.Step(.04f,false,true,false)==1);
    assert(weapon.Step(1,false,false,false)==0);
    weapon.Equip(burst);
    assert(weapon.Step(0,true,true,false)==1 && weapon.BurstRemaining()==2);
    assert(weapon.Step(.03f,true,true,false)==0); // spam cannot overlap
    assert(weapon.Step(.04f,false,false,false)==1 && weapon.BurstRemaining()==1);
    assert(weapon.Step(.07f,false,false,false)==1 && weapon.BurstRemaining()==0);
    assert(weapon.Magazine()==27 && std::abs(weapon.Cooldown()-.45)<1e-5);
    assert(weapon.Step(.44f,true,true,false)==0);
    assert(weapon.Step(.02f,false,true,false)==0); // held does not start a burst
    assert(weapon.Step(0,true,true,false)==1);
    weapon.CancelBurst(); assert(weapon.BurstRemaining()==0 && weapon.Update(1)==0);
    auto scarce=burst; scarce.magazineSize=5; scarce.ammoPerShot=2;
    weapon.Equip(scarce);
    assert(weapon.Step(0,true,true,false)==1);
    assert(weapon.Step(.07f,false,false,false)==1);
    assert(weapon.Magazine()==1 && weapon.BurstRemaining()==0);
    assert(weapon.Step(1,true,true,false)==0);
    auto instant=burst; instant.burstInterval=0;
    weapon.Equip(instant);
    assert(weapon.Step(0,true,true,false)==3 && weapon.Magazine()==27);
    // Burst scheduling and final cooldown agree across different frame rates.
    for (float dt : {1.0f/30,1.0f/144}) {
        weapon.Equip(burst);
        int shots=weapon.Step(0,true,true,false);
        float elapsed=0;
        while (elapsed<.3f) { shots+=weapon.Step(dt,false,false,false); elapsed+=dt; }
        assert(shots==3 && std::abs(weapon.Cooldown()-(.14+.45-elapsed))<1e-5);
    }
    auto emptyPump=pump; emptyPump.magazineSize=2; emptyPump.reserveAmmo=3;
    weapon.Equip(emptyPump);
    assert(weapon.TryFire()); weapon.Update(1); assert(weapon.TryFire()); weapon.Update(1);
    assert(weapon.Magazine()==0 && weapon.StartReload());
    assert(weapon.ReloadState()==WeaponReloadState::kStarting && !weapon.TryFire());
    weapon.Update(.24f); assert(weapon.Magazine()==0);
    weapon.Update(.01f); assert(weapon.Magazine()==1 && weapon.Reserve()==2);
    assert(weapon.ReloadState()==WeaponReloadState::kInsertingRound);
    weapon.Update(.55f); assert(weapon.Magazine()==2 && weapon.Reserve()==1);
    assert(weapon.ReloadState()==WeaponReloadState::kFinishing);
    weapon.Update(.29f); assert(weapon.Reloading());
    weapon.Update(.01f); assert(!weapon.Reloading() && !weapon.StartReload());
    weapon.Equip(pump);
    for (int32_t i=0;i<6;++i) { assert(weapon.TryFire()); weapon.Update(1); }
    assert(weapon.Magazine()==2 && weapon.StartReload());
    weapon.Update(.8f); assert(weapon.Magazine()==4);
    assert(weapon.TryFire()); assert(weapon.Magazine()==3 && !weapon.Reloading());
    const auto reserve=weapon.Reserve(); weapon.Update(10); assert(weapon.Reserve()==reserve);
    auto locked=pump; locked.reloadCanInterrupt=false;
    weapon.Equip(locked); assert(weapon.TryFire()); weapon.Update(1); assert(weapon.StartReload());
    assert(!weapon.TryFire()); weapon.Update(.25f); assert(!weapon.TryFire());
    weapon.Update(.3f); assert(weapon.TryFire());
    auto lowReserve=pump; lowReserve.reserveAmmo=1;
    weapon.Equip(lowReserve); assert(weapon.TryFire()); weapon.Update(1); assert(weapon.TryFire()); weapon.Update(1);
    assert(weapon.StartReload()); weapon.Update(.25f);
    assert(weapon.Reserve()==0 && weapon.Magazine()==7 && weapon.ReloadState()==WeaponReloadState::kFinishing);
    weapon.Update(.3f); assert(!weapon.Reloading() && !weapon.StartReload());
    auto zero=pump; zero.reloadStartTime=zero.reloadPerRoundTime=zero.reloadEndTime=0;
    weapon.Equip(zero); assert(weapon.TryFire()); assert(weapon.StartReload());
    assert(!weapon.Reloading() && weapon.Magazine()==8 && weapon.Reserve()==39);
    // Eight generated rays, one ammo payment; change ammo cost without changing pellet count.
    weapon.Equip(pump);
    std::mt19937 random(1);
    int rays=0;
    for (int32_t shots=weapon.Step(0,true,true,false); shots>0; --shots)
        for (int32_t pellet=0; pellet<weapon.Definition().pelletCount; ++pellet) {
            const auto direction=WeaponPelletDirection({0,0,1},{1,0,0},{0,1,0},pump.hipSpreadDegrees,random);
            assert(direction.z>0); ++rays;
        }
    assert(rays==8 && weapon.Magazine()==7);
    auto doubleShot=pump; doubleShot.ammoPerShot=2;
    weapon.Equip(doubleShot); assert(weapon.Step(0,true,true,false)==1 && weapon.Magazine()==6 && weapon.Definition().pelletCount==8);
    weapon.Equip(burst); assert(weapon.Step(0,true,true,false)==1);
    weapon.Equip(pistol); assert(weapon.BurstRemaining()==0 && weapon.BurstTimer()==0 && weapon.Cooldown()==0 && !weapon.Reloading());
    assert(weapon.Update(1)==0 && weapon.Magazine()==12);
    weapon.Equip(pump); assert(weapon.TryFire()); assert(weapon.StartReload());
    weapon.Equip(smg); assert(weapon.ReloadState()==WeaponReloadState::kNone && weapon.ReloadRemaining()==0 && weapon.Cooldown()==0);
    WeaponSystem pickups=system;
    weapon.Equip(burst); assert(weapon.Step(0,true,true,false)==1);
    assert(pickups.TryPickup(pickups.Pickups()[0].position,weapon));
    assert(weapon.BurstRemaining()==0 && weapon.Cooldown()==0 && weapon.BurstTimer()==0);
    weapon.Equip(pump); assert(weapon.TryFire()); assert(weapon.StartReload());
    assert(pickups.TryPickup(pickups.Pickups()[1].position,weapon));
    assert(!weapon.Reloading() && weapon.ReloadRemaining()==0 && weapon.Cooldown()==0);
    const int freshMagazine=weapon.Magazine();
    assert(weapon.Update(5)==0 && weapon.Magazine()==freshMagazine);
    // Stage clear leaves the entire runtime untouched; no Step call after Cleared.
    weapon.Equip(burst); assert(weapon.Step(0,true,true,false)==1);
    const int remaining=weapon.BurstRemaining(); const auto timer=weapon.BurstTimer();
    StageProgress stage; assert(stage.LoadGoals("../../resources/levels/fps_spawns.json"));
    assert(stage.Update(0,{3,0,52}));
    if (stage.IsPlaying()) weapon.Step(1,false,false,false);
    assert(weapon.BurstRemaining()==remaining && weapon.BurstTimer()==timer);
    std::cout << "Extended weapon tests passed: Semi/Full/Burst, burst timing and exhaustion, ammo/pellet independence, PerRound phases, interruption, reserve/full stop, zero timings, equip reset, stage freeze.\n";
}
static void TestSpawnFilters(const json& definitions, const json& level) {
    WeaponSystem system;
    const auto load=[&](const json& data, const json& map) {
        Save(data,map);
        return system.Load("weapon-test.json","weapon-level-test.json",WeaponRandomSettings{true,42});
    };
    auto map=level;
    map["weaponSpawnPoints"]=json::array({{{"id","filtered"},{"position",{0,0,0}},
        {"filter",{{"slot","Sub"},{"minRarity",1},{"maxRarity",2}}}}});
    assert(load(definitions,map));
    assert(system.Pickups()[0].weaponId=="pistol");
    WeaponRuntime runtime;
    assert(system.TryPickup({0,0,0},runtime));
    assert(runtime.Definition().slot==WeaponSlot::kSub && runtime.Definition().rarity==1);
    assert(runtime.Definition().type=="Pistol" && runtime.TryFire());

    // 種類から枠を推論しない。PistolでもデータでMainを指定できる。
    auto data=definitions;
    data["weapons"][0]["slot"]="Main";
    map["weaponSpawnPoints"][0]["filter"]={{"slot","Main"},{"types",{"Pistol"}}};
    assert(load(data,map) && system.Pickups()[0].weaponId=="pistol");
    for (int32_t rarity=1; rarity<=5; ++rarity) {
        data["weapons"][0]["rarity"]=rarity;
        map["weaponSpawnPoints"][0]["filter"]["minRarity"]=rarity;
        map["weaponSpawnPoints"][0]["filter"]["maxRarity"]=rarity;
        assert(load(data,map));
        assert(system.Find("pistol")->damage==definitions["weapons"][0]["damage"].get<float>());
    }
    map["weaponSpawnPoints"][0]["filter"]={{"slot","Main"},{"minRarity",3},{"maxRarity",4},{"types",{"Shotgun"}}};
    assert(load(definitions,map));
    assert(system.Points()[0].weaponPool.size()==2);
    for (const auto& entry : system.Points()[0].weaponPool) {
        const auto* weapon=system.Find(entry.id);
        assert(weapon->type=="Shotgun" && weapon->rarity>=3 && weapon->rarity<=4);
    }
    // 既存poolの重みを維持しつつ、条件外の高weight武器を除外する。
    map["weaponSpawnPoints"][0]["filter"]={{"slot","Main"},{"minRarity",2},{"maxRarity",3}};
    map["weaponSpawnPoints"][0]["weaponPool"]={
        {{"id","pistol"},{"weight",1000000}},{{"id","smg"},{"weight",1}},{{"id","rifle"},{"weight",9}},{{"id","shotgun"},{"weight",0}}};
    const auto point=map["weaponSpawnPoints"][0];
    map["weaponSpawnPoints"]=json::array();
    for (int32_t i=0;i<1000;++i) {
        auto copy=point; copy["id"]="weighted_"+std::to_string(i);
        map["weaponSpawnPoints"].push_back(copy);
    }
    assert(load(definitions,map));
    const auto first=system.Pickups();
    int rifles=0;
    for (const auto& pickup : first) {
        assert(pickup.weaponId=="smg" || pickup.weaponId=="rifle");
        rifles+=pickup.weaponId=="rifle";
    }
    assert(rifles>820 && rifles<980);
    assert(load(definitions,map));
    for (size_t i=0;i<first.size();++i) assert(first[i].weaponId==system.Pickups()[i].weaponId);

    // 新フィールドを持たないデータと旧poolは、同じSeedで従来と同じ候補順・結果になる。
    assert(load(definitions,level));
    const auto existing=system.Pickups();
    data=definitions;
    for (auto& weapon : data["weapons"]) for (auto key : {"type","slot","rarity","weight"}) weapon.erase(key);
    assert(load(data,level));
    assert(system.Find("pistol")->slot==WeaponSlot::kMain && system.Find("pistol")->rarity==1);
    assert(system.Find("pistol")->type=="Unknown");
    for (size_t i=0;i<existing.size();++i) assert(existing[i].weaponId==system.Pickups()[i].weaponId);

    // 全武器からの抽選では定義側weightを使う。
    data=definitions;
    for (auto& weapon : data["weapons"]) weapon["weight"]=weapon["id"]=="smg" ? 1 : 0;
    map["weaponSpawnPoints"]=json::array({{{"id","filtered"},{"position",{0,0,0}}}});
    assert(load(data,map) && system.Pickups()[0].weaponId=="smg");
    const auto reject=[&](const json& badData, const json& badMap) {
        assert(!load(badData,badMap) && !system.Error().empty());
        assert(system.Pickups()[0].weaponId=="smg"); // 失敗時は最後の有効な状態を保持する。
    };
    for (const auto& value : {json(0),json(6),json(1.5),json("2"),json(nullptr)}) {
        auto bad=definitions; bad["weapons"][0]["rarity"]=value; reject(bad,map);
    }
    for (const auto& value : {json(-1),json(1e10),json("1"),json(nullptr)}) {
        auto bad=definitions; bad["weapons"][0]["weight"]=value; reject(bad,map);
    }
    auto bad=definitions; bad["weapons"][0]["slot"]="Other"; reject(bad,map);
    bad=definitions; bad["weapons"][0]["type"]=""; reject(bad,map);
    for (const auto& filter : {
        json{{"minRarity",0}},json{{"maxRarity",6}},json{{"minRarity",3},{"maxRarity",2}},
        json{{"minRarity",1.5}},json{{"slot","Other"}},json{{"types","Shotgun"}},
        json{{"types",{""}}},json{{"minRairty",3}},json{{"slot","Sub"},{"minRarity",5}},
        json{{"types",{"MissingType"}}},json(nullptr)}) {
        auto badMap=map; badMap["weaponSpawnPoints"][0]["filter"]=filter; reject(definitions,badMap);
        assert(system.Error().find("filtered")!=std::string::npos);
    }
    auto badMap=map;
    badMap["weaponSpawnPoints"][0]["filter"]={{"slot","Sub"}};
    reject(data,badMap); // 条件一致がweight=0だけでも抽選しない。
    assert(load(definitions,map) && system.Error().empty());
}

static void TestAimedPickup() {
    StageWorld world;
    constexpr AimedPickup nearWeapon{PickupKind::Weapon,0};
    constexpr AimedPickup farWeapon{PickupKind::Weapon,1};
    constexpr AimedPickup throwable{PickupKind::Throwable,0};
    const yanEngine::AABB small{{-.1f,-.05f,-.1f},{.1f,.05f,.1f}};
    const yanEngine::Vector3 eye{0,1.6f,0};
    const yanEngine::Vector3 forward{0,0,1};
    const yanEngine::Vector3 farther{0,.1f,1.2f};
    PickupAim lookingDown(world,eye,farther-eye);
    lookingDown.Consider(nearWeapon,small,yanEngine::Matrix4x4::Translation({.3f,.1f,.1f}));
    lookingDown.Consider(farWeapon,small,yanEngine::Matrix4x4::Translation(farther));
    assert(lookingDown.Target()==farWeapon);

    PickupAim crowded(world,eye,forward);
    crowded.Consider(nearWeapon,small,yanEngine::Matrix4x4::Translation({.125f,1.6f,.9f}));
    assert(crowded.Target()==nearWeapon); // A narrow miss is still reachable.
    crowded.Consider(farWeapon,small,yanEngine::Matrix4x4::Translation({0,1.6f,1.2f}));
    assert(crowded.Target()==farWeapon); // Direct aim beats the closer padded overlap.
    crowded.Consider(throwable,small,yanEngine::Matrix4x4::Translation({0,1.6f,1.1f}));
    assert(crowded.Target()==throwable); // Weapons and throwables share the same depth comparison.

    const yanEngine::AABB longBox{{-.04f,-.05f,-.4f},{.04f,.05f,.4f}};
    const yanEngine::Vector3 offset{.3f,1.6f,1.2f};
    PickupAim rotated(world,eye,forward);
    rotated.Consider(nearWeapon,longBox,yanEngine::Matrix4x4::Translation(offset));
    assert(!rotated.Target());
    rotated.Consider(nearWeapon,longBox,yanEngine::Matrix4x4::RotateY(1.5707963f)*yanEngine::Matrix4x4::Translation(offset));
    assert(rotated.Target()==nearWeapon);

    const auto outOfRange=yanEngine::Matrix4x4::Translation({0,1.6f,2.33f});
    PickupAim normalRange(world,eye,forward);
    normalRange.Consider(farWeapon,small,outOfRange);
    assert(!normalRange.Target());
    PickupAim extendedRange(world,eye,forward,2.5f);
    extendedRange.Consider(farWeapon,small,outOfRange);
    assert(extendedRange.Target()==farWeapon);

    StageCollider wall;
    wall.local={{-1,0,.995f},{1,3,1.005f}};
    world.colliders.push_back(wall);
    PickupAim behindWall(world,eye,forward);
    const yanEngine::AABB thin{{-.1f,-.05f,-.012f},{.1f,.05f,.012f}};
    behindWall.Consider(nearWeapon,thin,yanEngine::Matrix4x4::Translation({0,1.6f,1.024f}));
    behindWall.Consider(farWeapon,thin,yanEngine::Matrix4x4::Translation({.125f,1.6f,1.024f}));
    assert(!behindWall.Target()); // Even a padded box extending through the wall stays blocked.

    StageCollider floor;
    floor.local={{-2,-.1f,-2},{2,0,2}};
    world.colliders={floor};
    PickupAim belowFloor(world,eye,{0,-1,0});
    belowFloor.Consider(nearWeapon,small,yanEngine::Matrix4x4::Translation({0,-.2f,0}));
    assert(!belowFloor.Target());
    belowFloor.Consider(farWeapon,small,yanEngine::Matrix4x4::Translation({0,.05f,0}));
    assert(belowFloor.Target()==farWeapon); // Looking straight down works on the floor underfoot.
}

static void TestWeaponReloadMotion() {
    const std::string root="../../resources/";
    WeaponSystem weapons;
    assert(weapons.Load(root+"Data/weapons.json",root+"levels/fps_spawns.json"));
    const auto& rifle=*weapons.Find("rifle");
    const auto& motion=*rifle.reloadMotion;
    for (const auto* id:{"rifle","burst_rifle","smg","auto_shotgun"}) {
        const auto& definition=*weapons.Find(id);
        assert(definition.reloadMotion && !definition.reloadMotion->movingMeshPrefix.empty());
        for (const int fps:{30,60,144}) {
            WeaponRuntime runtime;
            assert(runtime.Equip(definition) && runtime.TryFire());
            for (int32_t round=0;round<2;++round) {
                assert(runtime.StartReload() && runtime.ReloadMotionProgress()==0 && !runtime.StartReload());
                int updates=0;
                const auto elapsed=definition.reloadTime*.75f;
                const float dt=1.f/static_cast<float>(fps);
                while (static_cast<float>(updates+1)*dt<elapsed) { runtime.Update(dt); ++updates; }
                runtime.Update(elapsed-static_cast<float>(updates)*dt);
                assert(std::abs(runtime.ReloadMotionProgress()-.75f)<.0001f);
                assert(runtime.Magazine()==definition.magazineSize-1);
                const auto pose=SampleWeaponReload(*definition.reloadMotion,runtime.ReloadPlayback());
                assert(pose.partVisible && pose.leftHandBlend==1);
                runtime.Update(definition.reloadTime-elapsed+.0001f);
                assert(!runtime.Reloading() && runtime.ReloadMotionProgress()==0 && runtime.Magazine()==definition.magazineSize);
                assert(runtime.TryFire());
            }
            assert(runtime.StartReload());
            runtime.Update(.5f);
            runtime.PrepareForDrop();
            assert(runtime.ReloadMotionProgress()==0 && runtime.Magazine()==definition.magazineSize-1 && runtime.Reserve()==definition.reserveAmmo-2);
        }
    }
    assert(!SampleWeaponReload(motion,.56f).partVisible);
    assert(SampleWeaponReload(motion,0).partVisible && SampleWeaponReload(motion,1).partVisible);
    auto perRound=rifle;
    perRound.reloadMode=WeaponReloadMode::kPerRound;
    perRound.reloadStartTime=.2f; perRound.reloadPerRoundTime=.3f; perRound.reloadEndTime=.4f;
    WeaponRuntime staged;
    assert(staged.Equip(perRound) && staged.TryFire());
    staged.Update(1);
    assert(staged.TryFire() && staged.StartReload());
    staged.Update(.2f);
    assert(staged.ReloadState()==WeaponReloadState::kInsertingRound && std::abs(staged.ReloadMotionProgress()-2.f/9)<.0001f);
    staged.Update(.3f);
    assert(staged.ReloadState()==WeaponReloadState::kFinishing && std::abs(staged.ReloadMotionProgress()-5.f/9)<.0001f);
    staged.Update(.4f);
    assert(!staged.Reloading() && staged.ReloadMotionProgress()==0);
    // White arm profile, as used in the editor. Test unsaved transforms
    // against the actual fitting data, including the per-round rig.
    using V=yanEngine::Vector3;
    assert(StageLength(ArmRootShift({0,0,.2f},.4f,{0,0,.3f},.4f))==0);
    assert(StageLength(ArmRootShift({0,0,10},.4f,{0,0,10},.4f))<=.55001f);
    const auto shared=ArmRootShift({-.3f,0,.6f},.4f,{.3f,0,.6f},.4f);
    assert(std::abs(shared.z-(.6f-std::sqrt(.07f)))<.0001f);
    for (const auto* id:{"rifle","burst_rifle","smg","auto_shotgun","Revolver"}) {
        const auto& def=*weapons.Find(id);
        const auto& fit=def.reloadMotion->FittingFor("white");
        const auto& view=*def.shotEffects;
        const float upper=.273f*.895f*fit.armScale, lower=.331f*.895f*fit.armScale;
        const float limit=upper+lower-.002f;
        const V shoulders[]={V{.221f,-.297f,.082f}+fit.rightShoulderOffset,
                             V{-.149f,-.291f,.13f}+fit.leftShoulderOffset};
        for (const auto axis:{V{1,0,0},V{0,1,0},V{0,0,1}}) {
            for (float factor:{.8f,1.f,1.2f}) {
                const float scale=view.modelScale*factor;
                const auto model=yanEngine::Matrix4x4::MakeAffineMatrix({scale,scale,scale},
                    view.modelRotationDegrees*(std::numbers::pi_v<float>/180.f)+axis*(factor-1),
                    view.viewOffset+axis*.15f);
                const V goals[]={StagePoint(fit.rightGrip.position,model),StagePoint(fit.leftSupport.position,model)};
                const auto shift=ArmRootShift(goals[0]-shoulders[0],limit,goals[1]-shoulders[1],limit);
                for (int i=0;i<2;++i) {
                    const auto arm=SolveArmIK(shoulders[i]+shift,goals[i],i?fit.leftElbow:fit.rightElbow,upper,lower);
                    assert(StageLength(arm.wrist-goals[i])<.0001f);
                    assert(std::abs(StageLength(arm.elbow-arm.shoulder)-upper)<.0001f);
                    assert(std::abs(StageLength(arm.wrist-arm.elbow)-lower)<.0001f);
                }
            }
        }
    }
    const auto degenerate=SolveArmIK({}, {0,0,2}, {0,0,1}, .30f, .27f);
    assert(std::abs(StageLength(degenerate.elbow)-.30f)<.0001f);
    assert(std::abs(StageLength(degenerate.wrist-degenerate.elbow)-.27f)<.0001f);
    assert(StageLength(degenerate.wrist)<.57f);
    const auto left=SolveArmIK({}, {0,0,.4f}, {-1,0,0}, .30f, .27f);
    const auto right=SolveArmIK({}, {0,0,.4f}, {1,0,0}, .30f, .27f);
    assert(left.elbow.x<0 && right.elbow.x>0);
    auto invalid=rifle;
    invalid.reloadMotion->keys[1].time=0;
    assert(!ValidateWeaponReloadMotion(invalid).empty());
    const auto& revolver=*weapons.Find("Revolver");
    assert(revolver.reloadMode==WeaponReloadMode::kPerRound && revolver.reloadMotion);
    const auto& cylinder=*revolver.reloadMotion;
    const auto seat=SampleWeaponReload(cylinder,{0,WeaponReloadState::kStarting,1});
    const auto insertStart=SampleWeaponReload(cylinder,{0,WeaponReloadState::kInsertingRound,0});
    const auto insertEnd=SampleWeaponReload(cylinder,{0,WeaponReloadState::kInsertingRound,1});
    const auto closeStart=SampleWeaponReload(cylinder,{0,WeaponReloadState::kFinishing,0});
    assert(seat.leftHandBlend==1 && StageLength(seat.part.position)>.01f);
    for (const auto& join:{insertStart,insertEnd,closeStart}) {
        assert(StageLength(join.part.position-seat.part.position)<1e-6f && join.leftHandBlend==seat.leftHandBlend);
        assert(StageLength(join.leftHandOffset-seat.leftHandOffset)<1e-6f);
    }
    for (const int fps:{30,60,144}) {
        WeaponRuntime runtime;
        assert(runtime.Equip(revolver));
        for (int32_t i=0;i<3;++i) { assert(runtime.TryFire()); runtime.Update(revolver.fireInterval); }
        assert(runtime.StartReload());
        const double dt=1.0/fps;
        const double elapsedToReady=revolver.reloadStartTime+2.0*revolver.reloadPerRoundTime+revolver.reloadEndTime;
        double elapsed=0;
        while (elapsed<elapsedToReady+.001) {
            runtime.Update(static_cast<float>(dt));
            elapsed+=dt;
            const int rounds=(elapsed+1e-7>=revolver.reloadStartTime)+(elapsed+1e-7>=revolver.reloadStartTime+revolver.reloadPerRoundTime)+
                (elapsed+1e-7>=revolver.reloadStartTime+2.0*revolver.reloadPerRoundTime);
            assert(runtime.Magazine()==revolver.magazineSize-3+rounds);
            if (runtime.ReloadState()==WeaponReloadState::kInsertingRound) {
                const auto playback=runtime.ReloadPlayback();
                const auto pose=SampleWeaponReload(cylinder,playback);
                assert(pose.leftHandBlend==1 && pose.partVisible);
                if (playback.phaseProgress>.4f && playback.phaseProgress<.6f)
                    assert(StageLength(pose.leftHandOffset)>.09f);
            }
        }
        assert(!runtime.Reloading() && runtime.Magazine()==revolver.magazineSize);
        assert(runtime.TryFire() && runtime.StartReload());
        runtime.Update(revolver.reloadStartTime+.02f);
        assert(runtime.ReloadState()==WeaponReloadState::kFinishing && runtime.TryFire());
        const auto held=SampleWeaponReload(cylinder,runtime.ReloadPlayback());
        assert(!runtime.Reloading() && held.leftHandBlend==0 && StageLength(held.part.position)==0 && held.partVisible);
    }
    assert(!weapons.Find("pistol")->reloadMotion && !weapons.Find("pump_shotgun")->reloadMotion);
    std::cout<<"Reload motion passed: synchronized timeline at 30/60/144 FPS, repeat/replacement, IK limits and legacy definitions.\n";
}

int main() {
    TestWeaponReloadMotion();
    TestAimedPickup();
    const auto definitions=Read("../../resources/Data/weapons.json");
    const auto level=Read("../../resources/levels/fps_spawns.json");
    TestShotEffects(definitions, level);
    TestCrosshairKick(definitions, level);
    WeaponSystem system;
    assert(system.Load("../../resources/Data/weapons.json","../../resources/levels/fps_spawns.json",WeaponRandomSettings{true,12345}));
    assert(system.Points().size()==3 && system.InitialWeapon()==nullptr && definitions.at("initialWeapon")=="");
    WeaponRuntime unarmed;
    assert(unarmed.Step(1,true,true,true)==0 && !unarmed.StartReload() && unarmed.Definition().id.empty());
    TestInfiniteReserve(system);
    TestExtendedModes(system);
    TestInfiniteAmmo(system);
    TestReusableDrops(definitions);
    TestDropRelocation(definitions);
    TestDropMotion(system);
    // Filter assertions use a fixed seven-weapon catalog; editor-created weapons
    // must not change the number or identity of random candidates in this fixture.
    auto filterDefinitions=definitions;
    const std::array<std::string,7> filterIds{"pistol","smg","rifle","shotgun","pump_shotgun","auto_shotgun","burst_rifle"};
    auto& filterWeapons=filterDefinitions["weapons"];
    filterWeapons.erase(std::remove_if(filterWeapons.begin(),filterWeapons.end(),[&](const auto& value) {
        return std::find(filterIds.begin(),filterIds.end(),value.at("id").template get<std::string>())==filterIds.end();
    }),filterWeapons.end());
    filterDefinitions["initialWeapon"]="pistol";
    TestSpawnFilters(filterDefinitions,level);
    auto pistol = *system.Find("pistol");
    pistol.infiniteReserveAmmo=false; // Keep legacy finite-ammo checks explicit.
    const auto smg = *system.Find("smg");
    const auto rifle = *system.Find("rifle");
    const auto shotgun = *system.Find("shotgun");

    {
        // FireMode
        assert(pistol.fireMode == WeaponFireMode::kSemiAuto);
        assert(smg.fireMode == WeaponFireMode::kFullAuto);
        assert(rifle.fireMode == WeaponFireMode::kFullAuto);
        assert(shotgun.fireMode == WeaponFireMode::kSemiAuto);

        // SemiAuto:
        // 押した瞬間だけ発射要求
        assert(WeaponWantsFire(
            WeaponFireMode::kSemiAuto,
            true,
            true));

        // 長押しだけでは次弾を撃たない
        assert(!WeaponWantsFire(
            WeaponFireMode::kSemiAuto,
            false,
            true));

        // FullAuto:
        // 最初のクリックでも撃つ
        assert(WeaponWantsFire(
            WeaponFireMode::kFullAuto,
            true,
            true));

        // クリックTriggerがなくても長押し中なら撃つ
        assert(WeaponWantsFire(
            WeaponFireMode::kFullAuto,
            false,
            true));

        // 離したら撃たない
        assert(!WeaponWantsFire(
            WeaponFireMode::kFullAuto,
            false,
            false));

        // The live catalog can be tuned independently of the loader and runtime.
        for (const auto* weapon : {static_cast<const WeaponDefinition*>(&pistol), &smg, &rifle, &shotgun}) {
            const auto& catalog=definitions.at("weapons");
            const auto entry=std::find_if(catalog.begin(),catalog.end(),[&](const auto& row) { return row["id"]==weapon->id; });
            assert(entry!=catalog.end());
            assert(weapon->adsFovDegrees==entry->at("adsFov").get<float>());
            assert(weapon->adsSensitivityMultiplier==entry->at("adsSensitivityMultiplier").get<float>());
        }

        // ADS時のSpreadはHipより狭い
        assert(pistol.adsSpreadDegrees <= pistol.hipSpreadDegrees);
        assert(smg.adsSpreadDegrees <= smg.hipSpreadDegrees);
        assert(rifle.adsSpreadDegrees <= rifle.hipSpreadDegrees);
        assert(shotgun.adsSpreadDegrees <= shotgun.hipSpreadDegrees);
    }

    {
        WeaponRuntime weapon;
        assert(!weapon.TryFire() && !weapon.StartReload());
        weapon.Equip(pistol);
        assert(weapon.Magazine()==12 && weapon.Reserve()==60);
        assert(!weapon.StartReload());
        int shots=0;
        for (int32_t i=0; i<12; ++i) {
            if (weapon.TryFire()) ++shots;
            assert(!weapon.TryFire());
            weapon.Update(.125f); assert(!weapon.TryFire());
            weapon.Update(.125f);
        }
        assert(shots==12 && weapon.Magazine()==0 && !weapon.TryFire());
        assert(weapon.StartReload() && !weapon.StartReload() && !weapon.TryFire());
        weapon.Update(1); assert(weapon.Reloading() && weapon.Magazine()==0 && weapon.Reserve()==60);
        weapon.Update(.5f); assert(!weapon.Reloading() && weapon.Magazine()==12 && weapon.Reserve()==48);
        assert(weapon.TryFire());
        assert(weapon.StartReload());
        weapon.Equip(smg); // drops old weapon and cancels reload/cooldown
        assert(!weapon.Reloading() && weapon.Cooldown()==0 && weapon.Magazine()==30 && weapon.Reserve()==120);
        assert(weapon.TryFire()); weapon.Update(.08f); assert(weapon.TryFire());
        WeaponRuntime other; other.Equip(smg); assert(other.Magazine()==30);
    }
    {
        auto scarce=smg; scarce.reserveAmmo=10;
        WeaponRuntime weapon; weapon.Equip(scarce);
        for (int32_t i=0;i<25;++i) { assert(weapon.TryFire()); weapon.Update(1); }
        assert(weapon.Magazine()==5 && weapon.StartReload());
        weapon.Update(2); assert(weapon.Magazine()==15 && weapon.Reserve()==0 && !weapon.StartReload());
        auto quick=pistol; quick.reloadTime=0;
        weapon.Equip(quick); assert(weapon.TryFire()); assert(weapon.StartReload());
        assert(!weapon.Reloading() && weapon.Magazine()==12 && weapon.Reserve()==59);
        const double cooldown=weapon.Cooldown();
        weapon.Update(-1); weapon.Update(std::numeric_limits<float>::quiet_NaN());
        assert(weapon.Cooldown()==cooldown);
    }
    {
        const auto selection=system.Pickups();
        WeaponRuntime weapon; weapon.Equip(pistol);
        assert(!system.TryPickup({100,0,100},weapon));
        for (size_t i=0;i<selection.size();++i) {
            assert(system.Nearest(selection[i].position)==i);
            assert(system.TryPickup(selection[i].position,weapon));
            assert(weapon.Definition().id==selection[i].weaponId);
            assert(system.Pickups()[i].visible && !system.Pickups()[i].pickedUp);
            assert(system.TryPickup(selection[i].position,weapon));
        }
        assert(system.Load("../../resources/Data/weapons.json","../../resources/levels/fps_spawns.json",WeaponRandomSettings{true,12345}));
        for (size_t i=0;i<selection.size();++i) {
            assert(system.Pickups()[i].weaponId==selection[i].weaponId);
            assert(system.Pickups()[i].visible && !system.Pickups()[i].pickedUp);
            bool member=false;
            for (const auto& entry:system.Points()[i].weaponPool) member |= entry.id==selection[i].weaponId;
            assert(member);
        }
    }
    {
        auto map=level;
        map["weaponSpawnPoints"][0]["position"]={1,0,0};
        map["weaponSpawnPoints"][1]["position"]={.5,0,0};
        map["weaponSpawnPoints"][2]["position"]={.5,0,0};
        map["weaponSpawnPoints"][0]["weaponPool"]={{{"id","pistol"},{"weight",0}},{{"id","smg"},{"weight",1}}};
        Save(definitions,map); assert(system.Load("weapon-test.json","weapon-level-test.json"));
        assert(system.Pickups()[0].weaponId=="smg");
        assert(system.Nearest({0,0,0})==1); // nearest, stable tie resolution
        WeaponRuntime weapon; assert(system.TryPickup({0,0,0},weapon));
        assert(system.Nearest({0,0,0})==1); // The reusable source remains available.
        map.erase("weaponSpawnPoints"); Save(definitions,map);
        assert(system.Load("weapon-test.json","weapon-level-test.json") && system.Pickups().empty());
    }
    {
        std::mt19937 random(42);
        const yanEngine::Vector3 forward{0,0,1}, right{1,0,0}, up{0,1,0};
        for (int32_t i=0;i<100;++i) {
            const auto ray=WeaponPelletDirection(forward,right,up,shotgun.hipSpreadDegrees,random);
            assert(std::abs(ray.x*ray.x+ray.y*ray.y+ray.z*ray.z-1)<1e-5f);
            assert(ray.z>=std::cos(shotgun.hipSpreadDegrees *.01745329252f)-1e-5f);
        }
        const auto straight=WeaponPelletDirection(forward,right,up,0,random);
        assert(straight.x==0 && straight.y==0 && straight.z==1);
        WeaponRuntime weapon; weapon.Equip(shotgun);
        assert(weapon.TryFire());
        assert(weapon.Magazine()==7 && shotgun.pelletCount==8); // eight rays cost one shell
        const yanEngine::AABB bounds{{-.38f,.016f,-1.02f},{.22f,2.482f,1.02f}};
        auto parts=MakeEnemyParts(bounds);
        const auto& arm=parts[3];
        const auto center=(arm.bounds.min+arm.bounds.max)*.5f;
        EnemyPartHit hit;
        assert(!RaycastEnemyParts(parts,yanEngine::Matrix4x4::MakeIdentity4x4(),{bounds.min.x-2,center.y,center.z},{1,0,0},1,hit));
        assert(RaycastEnemyParts(parts,yanEngine::Matrix4x4::MakeIdentity4x4(),{bounds.min.x-2,center.y,center.z},{1,0,0},pistol.range,hit));
        assert(DamageEnemyPart(parts,hit.part,pistol.damage)==25 && arm.hp==35);
        assert(DamageEnemyPart(parts,hit.part,smg.damage)==15 && arm.hp==20);
    }
    {
        Save(definitions,level);
        StageProgress stage; assert(stage.LoadGoals("weapon-level-test.json"));
        assert(system.Load("weapon-test.json","weapon-level-test.json"));
        WeaponRuntime weapon; weapon.Equip(pistol); assert(weapon.TryFire()); assert(weapon.StartReload());
        assert(stage.Update(1,{3,0,52}));
        const auto frozenReload=weapon.ReloadRemaining();
        int shots=0;
        if (stage.IsPlaying()) {
            weapon.Update(100);
            system.TryPickup(system.Pickups()[0].position,weapon);
            weapon.StartReload();
            if (weapon.TryFire()) ++shots;
        }
        assert(shots==0 && weapon.Magazine()==11 && weapon.ReloadRemaining()==frozenReload);
        assert(system.Pickups()[0].visible);
    }
    {
        const auto reject=[&](json data,json map) {
            Save(data,map);
            assert(!system.Load("weapon-test.json","weapon-level-test.json"));
            assert(!system.Error().empty() && system.Points().size()==3);
        };
        auto data=definitions; 
        data["weapons"][0]["magazineSize"]=0; 
        reject(data,level);

        data = definitions;
        data["weapons"][0]["fireMode"] = "Unknown";
        reject(data, level);

        data = definitions;
        data["weapons"][0]["adsFov"] = 0;
        reject(data, level);

        data = definitions;
        data["weapons"][0]["adsTransitionTime"] = 0;
        reject(data, level);

        data = definitions;
        data["weapons"][0]["adsSensitivityMultiplier"] = 0;
        reject(data, level);

        data = definitions;
        data["weapons"][0]["hipSpreadDegrees"] = -1;
        reject(data, level);

        data = definitions;
        data["weapons"][0]["adsSpreadDegrees"] = -1;
        reject(data, level);

        data=definitions; data["weapons"][0]["fireInterval"]=-1; reject(data,level);
        data=definitions; data["weapons"][0]["reloadTime"]=-1; reject(data,level);
        data=definitions; data["weapons"][0]["magazineSize"]=1.5; reject(data,level);
        data=definitions; data["weapons"][0]["pelletCount"]=100; reject(data,level);
        data=definitions; data["weapons"][1]["id"]="pistol"; reject(data,level);
        for (const auto* field : {"ammoPerShot","pelletCount","burstCount","magazineSize"}) {
            data=definitions; data["weapons"][0][field]=0; reject(data,level);
            data=definitions; data["weapons"][0][field]=-1; reject(data,level);
        }
        for (const auto* field : {"burstInterval","reloadTime","reloadStartTime","reloadPerRoundTime","reloadEndTime"}) {
            data=definitions; data["weapons"][0][field]=-1; reject(data,level);
        }
        data=definitions; data["weapons"][0]["reloadMode"]="Unknown"; reject(data,level);

        auto map=level; 
        map["weaponSpawnPoints"][0]["weaponPool"]={"missing"};
        reject(definitions,map);

        map=level; map["weaponSpawnPoints"][0]["weaponPool"]=json::array(); reject(definitions,map);
        map=level; map["weaponSpawnPoints"][0]["weaponPool"]={{{"id","pistol"},{"weight",0}}}; reject(definitions,map);
        map=level; map["weaponSpawnPoints"][0]["weaponPool"]={{{"id","pistol"},{"weight",-1}}}; reject(definitions,map);
        map=level; map["weaponSpawnPoints"][1]["id"]="WeaponSpawn_01"; reject(definitions,map);
        map=level; map["weaponRandom"]["seed"]=-1; reject(definitions,map);
    }
    std::cout << "Weapon tests passed: ammo, dry fire, cooldown, reload/partial/empty reserve, equip cancellation, independent state, nearest/ties, reusable sources and saved-ammo drops, fixed-seed restart, weighted pools, legacy level, pellets/cone, fire modes, ADS config, weapon damage/range through part raycasts, cleared-stage freeze, invalid data.\n";
}
