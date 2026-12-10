#include "Camera.h"
#include <cstdint>
#include "PlayerHitReaction.h"
#include "StageProjectile.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main() {
    PlayerHitReaction hit;
    assert(hit.CameraRoll()==0);
    assert(hit.AcceptHit(100,-1)==0);
    assert(hit.AcceptHit(100,std::numeric_limits<float>::quiet_NaN())==0);
    assert(hit.AcceptHit(0,15)==0);
    assert(hit.AcceptHit(100,15)==15);
    const float roll=hit.CameraRoll();
    assert(roll!=0);
    assert(hit.AcceptHit(85,50)==0 && hit.CameraRoll()==roll);
    hit.Advance(std::numeric_limits<float>::infinity());
    hit.Advance(-1);
    assert(hit.CameraRoll()==roll);
    hit.Advance(.08f);
    assert(std::abs(hit.CameraRoll())<std::abs(roll));
    const auto saved=hit;
    hit.Advance(.10f);
    assert(hit.CameraRoll()==0 && hit.AcceptHit(85,50)==0);
    hit.Advance(.16f);
    assert(hit.AcceptHit(85,50)==0);
    hit.Advance(.011f);
    assert(hit.AcceptHit(5,50)==5);
    assert(hit.CameraRoll()*roll<0);
    hit=saved;
    assert(hit.AcceptHit(85,50)==0);
    hit={};
    assert(hit.CameraRoll()==0 && hit.AcceptHit(100,50)==50);

    yanEngine::Camera camera;
    camera.SetTranslate({2,3,4});
    camera.SetRotate({.4f,-1.2f,.03f});
    camera.Update();
    const auto base=camera.GetWorldMatrix();
    camera.UpdateWithLocalRoll(roll);
    const auto reoriented=camera.GetWorldMatrix();
    for (int32_t column=0;column<4;++column) {
        assert(base.m[2][column]==reoriented.m[2][column]); // Forward/aim.
        assert(base.m[3][column]==reoriented.m[3][column]); // Eye.
    }
    assert(base.m[0][1]!=reoriented.m[0][1]);
    camera.Update();
    assert(base.m[0][1]==camera.GetWorldMatrix().m[0][1]);

    StageWorld world;
    for (bool hasStage : {false,true}) {
        for (bool firstOnly : {false,true}) {
            EnemyProjectileSystem projectiles;
            EnemyProjectile a,b;
            a.position={-1,1,0}; a.velocity={10,0,0}; a.damage=11;
            b.position={0,1,-1}; b.velocity={0,0,10}; b.damage=25;
            projectiles.Spawn(a);
            projectiles.Spawn(b);
            yanEngine::Vector3 direction{};
            const float damage=hasStage ? UpdateStageProjectiles(projectiles,.1f,{},world,&direction,firstOnly) :
                projectiles.Update(.1f,{},firstOnly);
            assert(damage==(firstOnly ? 11 : 36));
            if (hasStage) assert(firstOnly ? direction.x==10 : direction.z==10);
            assert(projectiles.Projectiles().empty());
        }
    }
    std::puts("Player hit reaction tests passed.");
}
