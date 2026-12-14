#include "Bullet.h"
#include <cstdint>
#include "EnemyExplosion.h"
#include "TitleStartSequence.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

static bool Near(float a,float b) { return std::abs(a-b)<.001f; }
struct Target {
    EnemyParts parts=MakeEnemyParts({{-.5f,0,-.5f},{.5f,2.5f,.5f}});
    yanEngine::Matrix4x4 world=yanEngine::Matrix4x4::MakeIdentity4x4();
};
static StageCollider Wall(float z) {
    StageCollider c; c.local={{-5,-5,z},{5,5,z+.01f}}; return c;
}

static void TestTracers(const WeaponSystem& weapons) {
    for (const auto* id : {"Revolver", "auto_shotgun", "rifle", "burst_rifle"})
        assert(weapons.Find(id)->tracer && weapons.Find(id)->tracer->enabled);
    assert(!weapons.Find("pistol")->tracer);

    StageWorld world;
    const BulletTrace trace = [&](const yanEngine::Vector3& from, const yanEngine::Vector3& direction, float distance) {
        return TraceBulletPath(from, direction, distance, world, 0, {});
    };
    Bullet sample;
    sample.speed = 120;
    sample.tracer = BulletTracer{WeaponTracerSettings{}, {}, {.65f, 0, 0}};
    sample.tracer->settings.speed = 20;
    BulletSimulation flight;
    std::array<BulletTracerSegment, 2> segments;
    assert(flight.Spawn(sample) && !HasBulletTracer(flight.Bullets().front()));
    flight.Update(.04f, trace, {});
    const auto& flying = flight.Bullets().front();
    assert(Near(flying.position.z, 4.8f));
    assert(BuildBulletTracerSegments(flying, 0, world, segments) == 1);
    assert(Near(segments[0].tail.x, .65f) && Near(segments[0].head.z, .8f));
    assert(segments[0].head.x > 0 && segments[0].head.x < sample.tracer->muzzle.x);
    flight.Update(.07f, trace, {});
    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1);
    const auto expectedAt = [&](float at) {
        return sample.tracer->muzzle +
            (yanEngine::Vector3{0, 0, 100} - sample.tracer->muzzle) * (at / 100.0f);
    };
    assert(StageLength(segments[0].head - expectedAt(2.2f)) < .001f);
    StageCollider bridgeBlocker;
    bridgeBlocker.local = {{.40f, -.2f, .12f}, {.8f, .2f, .20f}};
    world.colliders = {bridgeBlocker};
    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1);
    assert(StageLength(segments[0].tail - sample.tracer->muzzle) < .001f && Near(segments[0].head.z, .12f));

    world.colliders.clear();
    flight.Update(.4f, trace, {});
    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 1);
    assert(Near(StageLength(segments[0].head - segments[0].tail), sample.tracer->settings.trailLength));
    assert(StageLength(segments[0].head - expectedAt(10.2f)) < .001f);
    const yanEngine::Vector3 sampleDirection =
        (yanEngine::Vector3{0, 0, 100} - sample.tracer->muzzle) *
        (1.0f / StageLength(yanEngine::Vector3{0, 0, 100} - sample.tracer->muzzle));
    assert(StageLength(segments[0].tail -
        (segments[0].head - sampleDirection * sample.tracer->settings.trailLength)) < .001f);
    world.colliders = {bridgeBlocker};
    // Once the trail has passed a wall, do not snap the streak backwards onto it.
    assert(BuildBulletTracerSegments(flight.Bullets().front(), 0, world, segments) == 0);

    world.colliders = {Wall(.78f)};
    // Manually spawned test tracers also need a known target for exact impact alignment.
    sample.tracer->visualTarget = yanEngine::Vector3{0, 0, .78f};
    flight.Clear();
    assert(flight.Spawn(sample));
    Bullet stopped;
    flight.Update(.04f, trace, [&](const Bullet& bullet, const BulletHit& hit) {
        assert(hit.wall && !bullet.active && Near(hit.position.z, .78f));
    }, [&](const Bullet& bullet) { stopped = bullet; });
    assert(flight.Bullets().empty() && BuildBulletTracerSegments(stopped, 0, world, segments) == 1);
    assert(StageLength(segments[0].head - stopped.position) < .001f);
    const float firstOpacity = segments[0].opacity;
    assert(BuildBulletTracerSegments(stopped, .025f, world, segments) == 1 && segments[0].opacity < firstOpacity);
    assert(StageLength(segments[0].tail - sample.tracer->muzzle) < .001f &&
        StageLength(segments[0].head - stopped.position) < .001f);
    assert(HasBulletTracer(stopped, .049f) && !HasBulletTracer(stopped, .051f));

    world.colliders.clear();
    // An enemy can be hit before the model's muzzle, even if the stage ray is clear.
    stopped.tracer->muzzle = {.1f, 0, 1.0f};
    assert(BuildBulletTracerSegments(stopped, 0, world, segments) == 0);

    // The first visible sample must come from the muzzle even if a slow frame
    // advances the gameplay bullet well beyond the length of the streak.
    flight.Clear();
    std::mt19937 rifleRandom(17);
    const auto rifleMuzzle = yanEngine::Vector3{.13f, -.08f, .64f};
    assert(flight.SpawnShot(*weapons.Find("rifle"), yanEngine::Matrix4x4::MakeIdentity4x4(), 0, rifleRandom,
        trace, nullptr, rifleMuzzle) == 1);
    flight.Update(.065f, trace, {});
    const auto& rifleBullet = flight.Bullets().front();
    assert(BuildBulletTracerSegments(rifleBullet, 0, world, segments) == 1);
    assert(StageLength(segments[0].tail - rifleMuzzle) < .001f);
    const auto& rifleStyle = rifleBullet.tracer->settings;
    assert(StageLength(segments[0].head - rifleMuzzle) <= rifleStyle.trailLength + .001f);
    const auto launchHead = segments[0].head;
    flight.Update(.016f, trace, {});
    assert(BuildBulletTracerSegments(rifleBullet, 0, world, segments) == 1);
    assert(Near(StageLength(segments[0].head - segments[0].tail), rifleStyle.trailLength));
    assert(std::abs(StageLength(segments[0].head - launchHead) - rifleStyle.speed * .016f) < .05f);
    flight.Update(.02f, trace, {});
    assert(BuildBulletTracerSegments(rifleBullet, 0, world, segments) == 1);
    const auto rifleVisualAxis = *rifleBullet.tracer->visualTarget - rifleMuzzle;
    const auto rifleVisualDirection = rifleVisualAxis * (1.0f / StageLength(rifleVisualAxis));
    assert(StageLength(segments[0].head - segments[0].tail - rifleVisualDirection * rifleStyle.trailLength) < .001f);
    flight.Clear();

    world.colliders = {Wall(6)};
    assert(flight.SpawnShot(*weapons.Find("rifle"), yanEngine::Matrix4x4::MakeIdentity4x4(), 0, rifleRandom,
        trace, nullptr, rifleMuzzle) == 1);
    flight.Update(.065f, trace, [](const Bullet&, const BulletHit& hit) { assert(hit.wall && Near(hit.position.z, 6)); },
        [&](const Bullet& bullet) { stopped = bullet; });
    assert(flight.Bullets().empty() && BuildBulletTracerSegments(stopped, 0, world, segments) == 1);
    assert(StageLength(segments[0].tail - rifleMuzzle) < .001f);
    const auto& stoppedTracer = *stopped.tracer;
    const float arrival = StageLength(stopped.position - stoppedTracer.origin) / stoppedTracer.settings.speed +
        stoppedTracer.launchDelay - stoppedTracer.age;
    assert(arrival > 0 && BuildBulletTracerSegments(stopped, arrival + .001f, world, segments) == 1);
    assert(StageLength(segments[0].head - stopped.position) < .001f);
    assert(!HasBulletTracer(stopped, arrival + stoppedTracer.settings.fadeOutTime + .001f));
    world.colliders.clear();

    // All points on the tracer must stay on the SAME straight line, including
    // across the old 1.5m merge point. No piecewise curve or steering is allowed.
    Bullet entering;
    entering.position = {0, 0, 8};
    entering.tracer = BulletTracer{WeaponTracerSettings{}, {}, {-.065f, .10f, .12f}};
    entering.tracer->visualTarget = yanEngine::Vector3{0, 0, 8};
    const yanEngine::Vector3 enteringRay = *entering.tracer->visualTarget - entering.tracer->muzzle;
    const yanEngine::Vector3 enteringUnit = enteringRay * (1.0f / StageLength(enteringRay));
    const auto atDistance = [&](float distance) {
        entering.tracer->age = distance / entering.tracer->settings.speed;
        assert(BuildBulletTracerSegments(entering, 0, world, segments) == 1);
        return segments[0].head;
    };
    for (float sampleDistance : {.20f, .80f, 1.32f, 1.62f, 2.50f, 4.0f}) {
        const yanEngine::Vector3 offset = atDistance(sampleDistance) - entering.tracer->muzzle;
        const float projected = StageDot(offset, enteringUnit);
        assert(StageLength(offset - enteringUnit * projected) < .0001f);
    }
    const auto before = atDistance(1.495f);
    const auto center = atDistance(1.500f);
    const auto after = atDistance(1.505f);
    assert(StageLength((center - before) - (after - center)) < .00002f);

    auto shotgun = *weapons.Find("auto_shotgun");
    auto disabled = shotgun;
    disabled.tracer->enabled = false;
    std::mt19937 first(63), second(63);
    BulletSimulation baseline;
    const auto muzzle = yanEngine::Vector3{.13f, -.08f, .64f};
    assert(flight.SpawnShot(shotgun, yanEngine::Matrix4x4::MakeIdentity4x4(), 0, first, trace, nullptr, muzzle) ==
        static_cast<size_t>(shotgun.pelletCount));
    assert(baseline.SpawnShot(disabled, yanEngine::Matrix4x4::MakeIdentity4x4(), 0, second, trace) ==
        static_cast<size_t>(shotgun.pelletCount));
    for (size_t i = 0; i < flight.Bullets().size(); ++i) {
        const auto& active = flight.Bullets()[i];
        const auto& plain = baseline.Bullets()[i];
        assert(active.tracer && StageLength(active.tracer->muzzle - muzzle) < .001f);
        assert(!plain.tracer && plain.hideSimpleVisual && active.speed == plain.speed && active.damage == plain.damage);
        assert(StageLength(active.direction - plain.direction) < .001f);
    }
    assert(StageLength(flight.Bullets()[0].direction - flight.Bullets()[1].direction) > .001f);
    flight.Update(.018f, trace, {});
    baseline.Update(.018f, trace, {});
    for (const auto& pellet : flight.Bullets()) {
        assert(BuildBulletTracerSegments(pellet, 0, world, segments) == 1);
        assert(StageLength(segments[0].tail - muzzle) < .001f);
    }
    flight.Update(.027f, trace, {});
    baseline.Update(.027f, trace, {});
    std::vector<yanEngine::Vector3> projectedHeads;
    for (size_t i = 0; i < flight.Bullets().size(); ++i) {
        const auto& pellet = flight.Bullets()[i];
        const auto& plain = baseline.Bullets()[i];
        assert(StageLength(pellet.position - plain.position) < .0001f);
        assert(pellet.remainingRange == plain.remainingRange && pellet.remainingLife == plain.remainingLife);
        assert(BuildBulletTracerSegments(pellet, 0, world, segments) == 1);
        assert(StageLength(segments[0].head - segments[0].tail) <= shotgun.tracer->trailLength + .001f);
        const auto& head = segments[0].head;
        assert(head.z > muzzle.z);
        projectedHeads.push_back({(head.x - muzzle.x) / (head.z - muzzle.z),
            (head.y - muzzle.y) / (head.z - muzzle.z), 0});
    }
    float separation = 0;
    for (const auto& a : projectedHeads)
        for (const auto& b : projectedHeads) separation = std::max(separation, StageLength(a - b));
    assert(separation > .01f); // Actual streak directions, not just simulated pellet directions.
    std::cout << "Tracer tests passed: muzzle launch, smooth join, gameplay-aligned tail, delayed first frame, cover clipping, exact impact and fade.\n";
}

int main() {
    StageWorld world;
    std::vector<Target> targets(1);
    targets[0].world=yanEngine::Matrix4x4::Translation({0,0,10});
    const BulletTrace trace=[&](const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float distance) {
        return TraceBulletPath(origin,direction,distance,world,targets.size(),
            [&](size_t i,const yanEngine::Vector3& start,const yanEngine::Vector3& unit,float range,EnemyPartHit& hit) {
                return RaycastEnemyParts(targets[i].parts,targets[i].world,start,unit,range,hit);
            });
    };
    int hitCount=0;
    const BulletImpact impact=[&](const Bullet& bullet,const BulletHit& hit) {
        if (!hit.wall) { ++hitCount; DamageEnemyPart(targets[hit.enemyIndex].parts,hit.part,bullet.damage); }
    };
    Bullet bullet; bullet.position={0,1.5f,0}; bullet.speed=10; bullet.damage=25;
    BulletSimulation simulation;
    assert(simulation.Spawn(bullet));
    simulation.Update(.5f,trace,impact);
    assert(hitCount==0 && Near(simulation.Bullets()[0].position.z,5));
    assert(Near(simulation.Bullets()[0].previousPosition.z,0));
    simulation.Update(.5f,trace,impact);
    assert(hitCount==1 && targets[0].parts[1].hp==75 && simulation.Bullets().empty());
    simulation.Update(1,trace,impact); assert(hitCount==1);
    // High-speed travel crosses the entire enemy in one update without tunnelling.
    bullet.speed=10000; assert(simulation.Spawn(bullet)); simulation.Update(.016f,trace,impact);
    assert(hitCount==2 && targets[0].parts[1].hp==50);
    // A thin wall wins and consumes the bullet before it can reach the enemy.
    world.colliders.push_back(Wall(5));
    assert(simulation.Spawn(bullet)); simulation.Update(.016f,trace,impact);
    assert(hitCount==2 && simulation.Bullets().empty());
    world.colliders.clear();
    // Enemy before wall still takes damage. Nearest enemy wins regardless of vector order.
    world.colliders.push_back(Wall(15));
    targets.push_back(Target{}); targets[1].world=yanEngine::Matrix4x4::Translation({0,0,5});
    assert(simulation.Spawn(bullet)); simulation.Update(.016f,trace,impact);
    assert(hitCount==3 && targets[1].parts[1].hp==75 && targets[0].parts[1].hp==50);
    world.colliders.clear(); targets.resize(1);
    // Wall and enemy at the exact same distance: wall wins, not iteration order.
    auto closest=trace(bullet.position,bullet.direction,100); assert(closest && !closest->wall);
    world.colliders.push_back(Wall(closest->distance));
    assert(trace(bullet.position,bullet.direction,100)->wall);
    world.colliders.clear();

    // Additional scene shootables use the same nearest-hit ordering as enemies.
    const BulletTrace startTarget=[](const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float range) -> std::optional<BulletHit> {
        float distance;
        if (!yanEngine::RaycastAABB(origin,direction,{{-1,0,4},{1,3,4.1f}},range,distance)) return {};
        BulletHit hit; hit.distance=distance; hit.position=origin+direction*distance;
        hit.wall=false; hit.targetIndex=7; return hit;
    };
    const auto customTrace=[&](const yanEngine::Vector3& origin,const yanEngine::Vector3& direction,float range) {
        return TraceBulletPath(origin,direction,range,world,targets.size(),
            [&](size_t i,const yanEngine::Vector3& o,const yanEngine::Vector3& d,float r,EnemyPartHit& hit) {
                return RaycastEnemyParts(targets[i].parts,targets[i].world,o,d,r,hit);
            },startTarget);
    };
    assert(customTrace({0,1.5f,0},{0,0,1},100)->targetIndex==7);
    world.colliders.push_back(Wall(4));
    assert(customTrace({0,1.5f,0},{0,0,1},100)->wall); // wall wins exact tie
    world.colliders.clear();
    targets[0].world=yanEngine::Matrix4x4::Translation({0,0,2});
    assert(customTrace({0,1.5f,0},{0,0,1},100)->targetIndex==std::numeric_limits<size_t>::max());
    targets[0].world=yanEngine::Matrix4x4::Translation({0,0,10});
    int startImpacts=0;
    assert(simulation.Spawn(bullet));
    simulation.Update(.016f,customTrace,[&](const Bullet&,const BulletHit& hit) { assert(hit.targetIndex==7); ++startImpacts; });
    assert(startImpacts==1 && simulation.Bullets().empty());
    simulation.Update(1,customTrace,[&](const Bullet&,const BulletHit&) { ++startImpacts; });
    assert(startImpacts==1);

    // Sweep each of the six real part boxes with rotation + nonuniform scale.
    targets[0]=Target{};
    targets[0].world=yanEngine::Matrix4x4::MakeAffineMatrix({2,1.3f,.8f},{0,.6f,0},{0,0,10});
    for (size_t i=0;i<targets[0].parts.size();++i) {
        const auto& part=targets[0].parts[i];
        const auto center=(part.bounds.min+part.bounds.max)*.5f;
        const auto from=StagePoint({-2,center.y,center.z},targets[0].world);
        const auto to=StagePoint(center,targets[0].world);
        Bullet aimed=bullet; aimed.position=from; aimed.direction=to-from; aimed.damage=5;
        assert(simulation.Spawn(aimed));
        simulation.Update(.016f,trace,[&](const Bullet& b,const BulletHit& hit) {
            assert(!hit.wall && hit.part==part.type && hit.enemyIndex==0);
            DamageEnemyPart(targets[0].parts,hit.part,b.damage);
        });
        assert(part.hp==part.maxHp-5 && simulation.Bullets().empty());
    }
    // Lifetime clips the final segment: it cannot reach a target beyond that segment.
    targets[0]=Target{}; targets[0].world=yanEngine::Matrix4x4::Translation({0,0,10});
    bullet.speed=10; bullet.remainingLife=.5f;
    assert(simulation.Spawn(bullet)); simulation.Update(2,trace,impact);
    assert(hitCount==3 && simulation.Bullets().empty());
    bullet.remainingLife=1; assert(simulation.Spawn(bullet)); simulation.Update(2,trace,impact);
    assert(hitCount==4 && simulation.Bullets().empty());
    bullet.remainingLife=3; bullet.remainingRange=5;
    assert(simulation.Spawn(bullet)); simulation.Update(2,trace,impact);
    assert(hitCount==4 && simulation.Bullets().empty());
    bullet.remainingRange=100;
    // Zero/invalid time cannot move or damage. A saved snapshot restores flight exactly.
    assert(simulation.Spawn(bullet)); const auto snapshot=simulation;
    simulation.Update(0,trace,impact); simulation.Update(-1,trace,impact);
    simulation.Update(std::numeric_limits<float>::quiet_NaN(),trace,impact);
    assert(simulation.Bullets()[0].position.z==0);
    simulation.Update(.2f,trace,impact); simulation=snapshot;
    assert(simulation.Bullets()[0].position.z==0);
    simulation.Clear();

    WeaponSystem weapons;
    assert(weapons.Load("../../resources/Data/weapons.json","../../resources/levels/fps_spawns.json"));
    std::mt19937 random(42);
    const auto camera=yanEngine::Matrix4x4::Translation({0,1.5f,0});
    auto pistol=*weapons.Find("pistol"); pistol.hipSpreadDegrees=pistol.adsSpreadDegrees=0;
    pistol.bulletSpeed=10;
    const int beforeShot=hitCount;
    BulletShotPose shotPose;
    assert(simulation.SpawnShot(pistol,camera,0,random,trace,&shotPose)==1);
    assert(hitCount==beforeShot && targets[0].parts[1].hp==75); // Camera aiming never deals damage.
    const auto spawned=simulation.Bullets()[0];
    assert(StageLength(shotPose.muzzle-spawned.position)<.001f);
    assert(StageLength(shotPose.direction-spawned.direction)<.001f);
    assert(Near(spawned.position.x,.2f) && Near(spawned.position.y,1.35f) && Near(spawned.position.z,.5f));
    const auto aim=trace({0,1.5f,0},{0,0,1},pistol.range)->position;
    assert(StageLength(spawned.position+spawned.direction*StageLength(aim-spawned.position)-aim)<.001f);
    simulation.Update(.1f,trace,impact); assert(hitCount==beforeShot);
    // Moving target leaves the flight path: no stored camera hit is used at impact.
    targets[0].world=yanEngine::Matrix4x4::Translation({10,0,10});
    simulation.Update(3,trace,impact); assert(hitCount==beforeShot && simulation.Bullets().empty());
    targets[0].world=yanEngine::Matrix4x4::Translation({0,0,10});

    const auto movedCamera=yanEngine::Matrix4x4::MakeAffineMatrix({1,1,1},{.15f,.7f,0},{3,2,-5});
    const BulletTrace unobstructed=[](const yanEngine::Vector3&,const yanEngine::Vector3&,float) -> std::optional<BulletHit> { return {}; };
    assert(simulation.SpawnShot(pistol,movedCamera,0,random,unobstructed,&shotPose)==1);
    assert(StageLength(shotPose.muzzle-StagePoint({.2f,-.15f,.5f},movedCamera))<.001f);
    assert(StageLength(shotPose.direction-simulation.Bullets()[0].direction)<.001f);
    simulation.Clear();

    WeaponRuntime shotgun; shotgun.Equip(*weapons.Find("shotgun"));
    const int ammo=shotgun.Magazine();
    assert(shotgun.Step(0,true,true,false)==1);
    assert(simulation.SpawnShot(shotgun.Definition(),camera,0,random,trace)==8);
    assert(shotgun.Magazine()==ammo-1 && simulation.Bullets().size()==8);
    bool spread=false;
    for (const auto& pellet:simulation.Bullets()) {
        assert(Near(StageLength(pellet.direction),1));
        spread=spread || StageLength(pellet.direction-simulation.Bullets()[0].direction)>.001f;
    }
    assert(spread); simulation.Clear();
    WeaponRuntime smg; smg.Equip(*weapons.Find("smg"));
    int shots=0;
    for (int32_t frame=0;frame<60;++frame) {
        const int fired=smg.Step(1.0f/60,frame==0,true,false); shots+=fired;
        for (int32_t shot=0;shot<fired;++shot)
            assert(simulation.SpawnShot(smg.Definition(),camera,0,random,trace)==1);
    }
    assert(shots>1 && simulation.Bullets().size()==static_cast<size_t>(shots));
    assert(smg.Magazine()==smg.Definition().magazineSize-shots); simulation.Clear();
    // Obstructed muzzle is moved to the near side, never beyond the wall.
    world.colliders.push_back(Wall(.2f));
    assert(simulation.SpawnShot(pistol,camera,1,random,trace)==1);
    assert(simulation.Bullets()[0].position.z<.2f);
    simulation.Update(1,trace,impact); assert(hitCount==beforeShot && simulation.Bullets().empty());
    world.colliders.clear(); targets.clear();
    // A bounded pool and automatic expiry keep sustained fire from accumulating forever.
    for (size_t i=0;i<BulletSimulation::kMaxBullets;++i) assert(simulation.Spawn(bullet));
    assert(!simulation.Spawn(bullet)); simulation.Update(5,trace,impact); assert(simulation.Bullets().empty());
    for (int32_t frame=0;frame<1000;++frame) {
        for (int32_t i=0;i<8;++i) assert(simulation.Spawn(bullet));
        simulation.Update(.1f,trace,impact);
        assert(simulation.Bullets().size()<=240);
    }
    simulation.Update(5,trace,impact); assert(simulation.Bullets().empty());
    // Optional JSON values keep older weapon files compatible; invalid edits are rejected.
    nlohmann::json json; std::ifstream("../../resources/Data/weapons.json")>>json;
    auto legacy=json; for(auto& item:legacy["weapons"]) { item.erase("bulletSpeed"); item.erase("bulletLifeTime"); }
    std::ofstream("bullet-weapons-test.json")<<legacy;
    assert(weapons.Load("bullet-weapons-test.json","../../resources/levels/fps_spawns.json"));
    assert(weapons.Find("pistol")->bulletSpeed==120 && weapons.Find("pistol")->bulletLifeTime==3);
    TestTracers(weapons);
    for (auto field:{"bulletSpeed","bulletLifeTime"}) for(auto value:{nlohmann::json(0),nlohmann::json(-1),nlohmann::json("bad")}) {
        auto bad=json; bad["weapons"][0][field]=value; std::ofstream("bullet-weapons-test.json")<<bad;
        assert(!weapons.Load("bullet-weapons-test.json","../../resources/levels/fps_spawns.json"));
    }
    for (const auto* field : {"speed", "width", "brightness", "trailLength", "lifetime", "glowWidth", "fadeOutTime", "coreColor", "glowColor"}) {
        auto bad = json;
        bad["weapons"][0]["tracer"][field] = 0;
        std::ofstream("bullet-weapons-test.json") << bad;
        assert(!weapons.Load("bullet-weapons-test.json","../../resources/levels/fps_spawns.json"));
        assert(weapons.Error().find("pistol.tracer") != std::string::npos);
    }
    std::cout<<"Bullet tests passed: delayed impact, high-speed sweeps, six parts, closest enemy/wall/ties, lifetime/range, rewind, muzzle convergence/obstruction, moving targets, shotgun 8/ammo 1, full-auto, bounded soak, JSON defaults/validation.\n";
}
