// Included from GameScene.cpp; uses the existing scene, projectile and pool lifetime.
namespace {
using SpecialKind=EnemySpecial::Kind;
using SpecialPhase=EnemySpecial::Phase;
using SpecialVec=yanEngine::Vector3;
constexpr char kShooterAlarm[]="phase2_shooter_alarm";
constexpr float kQuarterTurn=1.57079632679f;
SpecialVec SpecialXZ(SpecialVec v,SpecialVec fallback={-1,0,0}) {
    const float length=std::hypot(v.x,v.z);
    return length>1e-4f ? SpecialVec{v.x/length,0,v.z/length} : fallback;
}
SpecialVec SpecialForward(const Enemy& enemy) {
    const auto yaw=enemy.GetRotation().y;
    return {-std::cos(yaw),0,std::sin(yaw)};
}
bool SpecialLine(const StageWorld& world,SpecialVec from,SpecialVec to) {
    const auto d=to-from; const auto length=StageLength(d);
    StageHit hit{};
    return length<.08f || !world.Raycast(from,d,length-.045f,hit);
}
float SpecialSegmentDistance(SpecialVec from,SpecialVec to,SpecialVec point) {
    const SpecialVec delta{to.x-from.x,0,to.z-from.z};
    const SpecialVec offset{point.x-from.x,0,point.z-from.z};
    const float squared=StageDot(delta,delta);
    const float progress=squared>1e-6f ? std::clamp(StageDot(delta,offset)/squared,0.f,1.f) : 0;
    return StageLength(offset-delta*progress);
}
}

Enemy* GameScene::EnemyBySpawnId(uint64_t id) const {
    for (auto* enemy:enemies_) if (enemy->GetSpawnId()==id) return enemy;
    return nullptr;
}

void GameScene::ClearEnemySpecial() {
    specialWorld_={};
    activeFluidVisuals_=0;
    if (specialAudio_) specialAudio_->StopAll();
    player_.ClearFastStatus();
}

void GameScene::AdvanceSpecialCombat(yanEngine::Input& input,float dt,bool controls) {
    auto& s=specialWorld_;
    std::erase_if(s.states,[&](const auto& item) {
        const auto* enemy=EnemyBySpawnId(item.first);
        return !enemy || enemy->IsDead();
    });
    for (auto& [id,runtime]:s.states) runtime.fluidSlowTime=std::max(0.f,runtime.fluidSlowTime-dt);
    for (auto& drop:s.drops) {
        drop.position=drop.position+drop.velocity*dt;
        drop.velocity.y-=12.f*dt;
        drop.time-=dt;
    }
    std::erase_if(s.drops,[](const auto& drop){return drop.time<=0;});
    if (!s.grabber) return;
    const auto* heldBy=EnemyBySpawnId(*s.grabber);
    if (player_.IsDead() || !heldBy || heldBy->IsDead()) {
        player_.ReleaseFastGrab(); s.grabber.reset(); s.escapePresses=s.escapeTarget=0;
    } else if (controls && s.escapePresses<s.escapeTarget && input.IsKeyTrigger(DIK_SPACE)) {
        ++s.escapePresses;
    }
}

void GameScene::LaunchShooterAlarm(Enemy& source,const EnemySpecialSettings& settings) {
    auto& alarms=specialWorld_.alarms;
    if (!enemyDefinitions_.Find(kShooterAlarm) || alarms.size()>=static_cast<size_t>(settings.alarmGlobalCap) ||
        std::ranges::any_of(alarms,[&](const auto& alarm) {return alarm.owner==source.GetSpawnId();}))
        return;
    const auto center=source.SpecialPartCenter("Head");
    if (!source.SpecialRemovePart("Head")) return;
    // The visual eyes ride the thrown head; the belly eye stays on the owner.
    source.SpecialRemovePart("eye_l");
    source.SpecialRemovePart("eye_r");
    const auto feet=player_.GetTransform().translate;
    const auto unit=SpecialXZ(feet-center,SpecialForward(source));
    const float range=std::min(EnemyAI::DistanceXZ(center,feet)*(.68f+.27f*source.AttackDamageMultiplier()),settings.rules.shooterThrowRange);
    const SpecialVec target{center.x+unit.x*range,feet.y,center.z+unit.z*range};
    ShooterAlarm alarm;
    alarm.id=nextEnemyId_++;
    alarm.owner=source.GetSpawnId();
    alarm.origin={center.x,center.y-.32f,center.z}; alarm.target=target;
    alarm.settings=settings; alarm.remaining=settings.alarmLife;
    alarm.nextWave=settings.alarmInterval;
    alarms.push_back(std::move(alarm));
}

void GameScene::UpdateShooterAlarms(float dt) {
    if (showroom_ && freezeEnemies_) return;
    auto& world=level_.EditCollision();
    const auto feet=player_.GetTransform().translate;
    if (specialAudio_) specialAudio_->Update();
    for (auto& alarm:specialWorld_.alarms) {
        auto* object=EnemyBySpawnId(alarm.id);
        if (!object && alarm.elapsed==0) {
            object=enemyPool_.Acquire(kShooterAlarm,alarm.id,"shooter_alarm",alarm.origin,{});
            object->SetAIPaused(true);
            enemies_.push_back(object);
        }
        if (!object || object->IsDead()) { alarm.remaining=0; continue; }
        if (!alarm.landed) {
            const auto previous=object->GetPosition();
            alarm.elapsed+=dt;
            const float t=std::clamp(alarm.elapsed/alarm.settings.alarmThrowTime,0.f,1.f);
            auto desired=alarm.origin+(alarm.target-alarm.origin)*t;
            desired.y+=3.4f*t*(1-t);
            const auto step=desired-previous;
            const auto length=StageLength(step);
            StageHit hit{};
            if (length>1e-4f && world.Raycast(previous+SpecialVec{0,.3f,0},step,length,hit,.12f)) {
                desired=previous+step*(std::max(0.f,hit.distance-.03f)/length);
                alarm.landed=true;
            }
            if (t>=1 || alarm.landed) {
                const SpecialVec ray{desired.x,desired.y+1.4f,desired.z};
                if (world.Raycast(ray,{0,-1,0},12,hit) && hit.normal.y>.35f)
                    desired.y=ray.y-hit.distance;
                else if (world.playerGravity) { object->Die(); alarm.remaining=0; continue; }
                alarm.landed=true;
            }
            object->SetPosition(desired);
            // Spin about the vertical axis without raising ground collision.
            object->SetRotation({0,alarm.elapsed*7.f,0}); object->UpdateVisuals(0);
            continue;
        }
        alarm.remaining=std::max(0.f,alarm.remaining-dt);
        if (alarm.remaining<=0) { object->Die(); continue; }
        alarm.pulse-=dt;
        const auto center=object->GetPosition();
        if (alarm.pulse<=0) {
            alarm.pulse=.7f;
            const float distance=StageLength(center-feet);
            if (distance<28.f) {
                if (!specialAudio_ && std::filesystem::exists("resources/audio/shooter-alarm.wav")) {
                    auto audio=std::make_unique<yanEngine::AudioSystem>();
                    if (audio->Initialize()) {
                        alarmSound_=audio->LoadWave("resources/audio/shooter-alarm.wav");
                        specialAudio_=std::move(audio);
                    }
                }
                if (specialAudio_ && alarmSound_>0)
                    specialAudio_->Play(alarmSound_,.22f*(1.f-distance/28.f));
            }
            for (auto* enemy:enemies_) if (enemy!=object && !enemy->Definition().special.alarmObject) enemy->HearSound(center);
        }
        object->SpecialPresentation(false,0,alarm.settings.alarmLife-alarm.remaining); object->UpdateVisuals(0);
        if (std::abs(center.y-feet.y)>2.5f || EnemyAI::DistanceXZ(center,feet)>alarm.settings.alarmRadius ||
            player_.IsDead() || alarm.spawned>=alarm.settings.reinforcementBudget ||
            alarm.settings.rules.shooterReinforcements==0)
            continue;
        alarm.nextWave=std::max(0.f,alarm.nextWave-dt);
        if (alarm.nextWave>0) continue;
        std::erase_if(alarm.summoned,[&](uint64_t id) {
            const auto* unit=EnemyBySpawnId(id); return !unit || unit->IsDead();
        });
        const auto live=std::ranges::count_if(enemies_,[](const Enemy* e) { return !e->IsDead(); });
        const int available=std::min({alarm.settings.alarmAliveCap-static_cast<int>(alarm.summoned.size()),
            alarm.settings.reinforcementBudget-alarm.spawned,alarm.settings.rules.shooterReinforcements,
            42-static_cast<int>(live)});
        if (available<=0) continue;
        alarm.nextWave=alarm.settings.alarmInterval;
        for (int n=0;n<available;++n) {
            const EnemySpawnPoint* best=nullptr;
            float bestDist=std::numeric_limits<float>::infinity();
            for (const auto& spawn:spawnSystem_.Points()) {
                const float range=EnemyAI::DistanceXZ(spawn.position,center);
                if (std::abs(spawn.position.y-center.y)>2.5f || EnemyAI::DistanceXZ(spawn.position,feet)<3.0f)
                    continue;
                if (range<bestDist) { bestDist=range; best=&spawn; }
            }
            // Normal stage spawns provide safe wall/floor positions. In an editor/test
            // area, use an offset only if its motion stays in the navigable surface.
            SpecialVec pos{};
            if (best) pos=best->position;
            else {
                const auto fromPlayer=SpecialXZ(center-feet,{1,0,0});
                const auto requested=center+fromPlayer*2.3f+SpecialVec{-fromPlayer.z,0,fromPlayer.x}*(.65f*static_cast<float>(n));
                if (!EnemyNavigation::FollowSurface(&world,center,requested,.36f,2.11f,pos)) continue;
            }
            const auto id=nextEnemyId_++;
            auto* reinforcement=enemyPool_.Acquire("normal",id,"shooter_reinforcement",pos,best?best->rotation:SpecialVec{});
            if (!reinforcement) continue;
            reinforcement->HearSound(center);
            enemies_.push_back(reinforcement);
            alarm.summoned.push_back(id);
            ++alarm.spawned;
        }
    }
    const auto expired=std::erase_if(specialWorld_.alarms,[](const auto& a) {return a.remaining<=0;});
    if (expired && specialWorld_.alarms.empty() && specialAudio_) specialAudio_->Stop(alarmSound_);
}

void GameScene::ApplyFastFluid(Enemy& fast,const EnemySpecialSettings& settings,bool hitGrabbedPlayer) {
    const auto position=fast.GetPosition();
    const auto feet=player_.GetTransform().translate;
    const auto displacement=feet-position;
    auto& world=level_.EditCollision();
    auto& drops=specialWorld_.drops;
    constexpr size_t count=14;
    for (size_t i=0;i<count && drops.size()<56;++i) {
        const float phase=6.2831853f*(static_cast<float>(i)/static_cast<float>(count))+
            static_cast<float>(fast.GetSpawnId()%9)*.47f;
        const float rate=static_cast<float>((i*7)%count)/static_cast<float>(count);
        const float velocity=2.2f+rate*3.7f;
        drops.push_back({position+SpecialVec{0,.9f,0},
            {std::cos(phase)*velocity,1.7f+3.9f*rate,std::sin(phase)*velocity},.34f+.23f*rate});
    }
    const float dist=StageLength(displacement);
    const float splash=hitGrabbedPlayer ? 1.f : std::max(0.f,1.f-dist/settings.fluidRadius)*.65f;
    if (splash>0 && (hitGrabbedPlayer || SpecialLine(world,position+SpecialVec{0,.6f,0},feet+SpecialVec{0,.6f,0}))) {
        ApplyPlayerCombatHit(settings.rules.fastFluidDamage*splash,displacement);
        player_.ApplyFastFluid(settings.rules.fastFluidSlowTime,1.f-(1.f-settings.rules.fastFluidSlow)*splash,
            settings.rules.fastFluidVisualTime*splash);
    }
    for (auto* other:enemies_) if (other!=&fast && !other->IsDead() && !other->Definition().special.alarmObject) {
        const auto direction=other->GetPosition()-position;
        const auto length=StageLength(direction);
        if (length>=settings.fluidRadius || !SpecialLine(world,position+SpecialVec{0,.55f,0},other->GetPosition()+SpecialVec{0,.55f,0}))
            continue;
        other->TryKnockdown(settings.fluidKnockdown*(1.f-length/settings.fluidRadius),direction);
        if (!specialWorld_.states.contains(other->GetSpawnId())) specialWorld_.states.try_emplace(other->GetSpawnId());
        specialWorld_.states.at(other->GetSpawnId()).fluidSlowTime=2.0f;
    }
}

bool GameScene::UpdateEnemySpecial(Enemy& enemy,float dt,float& speedMultiplier) {
    const auto& special=enemy.Definition().special;
    if (special.alarmObject) { speedMultiplier=0; return true; }
    if (special.kind==SpecialKind::None || enemy.IsDead()) return false;
    auto& world=level_.EditCollision();
    auto& runtime=specialWorld_.states[enemy.GetSpawnId()];
    const auto position=enemy.GetPosition();
    const auto feet=player_.GetTransform().translate;
    const auto delta=feet-position;
    const auto &config=special.rules;
    const bool owner=specialWorld_.grabber && *specialWorld_.grabber==enemy.GetSpawnId();
    EnemySpecial::Input in;
    in.active=!enemy.AI().paused;
    in.distance=StageLength(delta);
    const float eye=std::max(.45f,enemy.Definition().collisionHeight*.58f);
    in.canAttack=SpecialLine(world,position+SpecialVec{0,eye,0},feet+SpecialVec{0,.8f,0});
    in.canSeePlayer=enemy.SpecialVisionMultiplier()>0 && enemy.AI().visible &&
        (enemy.AI().hasLastSeen || enemy.AI().pursuitOrdered);
    if (!in.canSeePlayer && special.kind==SpecialKind::Shooter && enemy.AI().hasLastSeen &&
        in.canAttack && in.distance<config.shooterMinThrowRange) in.canSeePlayer=true;
    in.eyesIntact=enemy.SpecialVisionMultiplier()>0;
    in.headIntact=enemy.SpecialPartAlive("Head");
    const bool leftArm=enemy.SpecialPartAlive("LeftArm"),rightArm=enemy.SpecialPartAlive("RightArm");
    in.armsIntact=leftArm || rightArm;
    in.legsIntact=enemy.SpecialPartAlive("LeftLeg") && enemy.SpecialPartAlive("RightLeg");
    if (special.kind==SpecialKind::Fast) in.legsIntact=in.legsIntact && leftArm && rightArm;
    in.fluidIntact=enemy.SpecialPartAlive("fluid_organ");
    in.chargeBlocked=runtime.blocked; in.closeEnoughToHit=runtime.contact && in.canAttack;
    in.interrupted=enemy.IsKnockedDown();
    const float hp=enemy.SpecialRemainingHp();
    in.wasHit=runtime.primed && hp<runtime.health-.001f;
    in.playerAlive=!player_.IsDead();
    in.grabAllowed=!specialWorld_.grabber.has_value();
    in.escapeRequested=owner && specialWorld_.escapeTarget>0 && specialWorld_.escapePresses>=specialWorld_.escapeTarget;
    // A concurrent scripted status must not cause duplicate grabs on the same tick.
    if (special.kind==SpecialKind::Shooter) {
        const bool available=specialWorld_.alarms.size()<static_cast<size_t>(special.alarmGlobalCap) &&
            !std::ranges::any_of(specialWorld_.alarms,[&](const auto& a){return a.owner==enemy.GetSpawnId();});
        in.canAttack=in.canAttack && available && in.armsIntact && in.eyesIntact;
    }
    const auto out=EnemySpecial::Tick(special.kind,runtime.state,config,in,dt);
    if (special.kind==SpecialKind::Fast && runtime.primed && runtime.organIntact && !in.fluidIntact)
        ApplyFastFluid(enemy,special,false);
    runtime.health=hp; runtime.primed=true; runtime.organIntact=in.fluidIntact;
    runtime.blocked=runtime.contact=false;
    if (out.chargeHit) ApplyPlayerCombatHit(config.tankChargeDamage*enemy.AttackDamageMultiplier(),delta);
    if (out.pounceHit) ApplyPlayerCombatHit(config.fastPounceDamage,delta);
    if (out.grabStarted) {
        if (player_.TryFastGrab(EnemySpecial::RuleSeconds(config.fastGrabTime)+.08f)) {
            specialWorld_.grabber=enemy.GetSpawnId();
            specialWorld_.escapePresses=0; specialWorld_.escapeTarget=special.escapePresses;
        } else EnemySpecial::SetPhase(runtime.state,SpecialPhase::Recover,config.fastMissRecoverTime);
    }
    if (out.grabEnded && owner) {
        player_.ReleaseFastGrab();
        specialWorld_.grabber.reset(); specialWorld_.escapePresses=specialWorld_.escapeTarget=0;
        if (in.escapeRequested) enemy.TryKnockdown(2.8f,position-feet);
    }
    if (out.applyFluid && owner) ApplyFastFluid(enemy,special,true);
    if (out.crumble) runtime.crumbleTime=.54f;
    if (runtime.state.phase==SpecialPhase::Crumble && special.kind==SpecialKind::Tank) {
        runtime.crumbleTime=std::max(0.f,runtime.crumbleTime-(in.active ? dt : 0));
        enemy.SpecialPresentation(false,0,-.22f*(1.f-runtime.crumbleTime/.54f),.72f);
        speedMultiplier=0;
        if (runtime.crumbleTime<=0) enemy.Die(SpecialForward(enemy));
        return true;
    }
    if (out.selfDestruct) { enemy.Die(position-feet); return true; }
    if (out.throwHead) LaunchShooterAlarm(enemy,special);
    if (out.regenerateHead) {
        enemy.SpecialRestorePart("Head");
        enemy.SpecialRestorePart("eye_l");
        enemy.SpecialRestorePart("eye_r");
    }
    const auto aim=[&](SpecialVec v) {enemy.SetRotation({0,std::atan2(v.x,v.z)+kQuarterTurn,0});};
    if (out.beginCharge || out.beginPounce) {
        if (out.berserk) {
            if (enemy.HearingCapability()>0 && enemy.AI().hasHeardSound)
                runtime.heading=SpecialXZ(enemy.AI().lastHeard-position,SpecialForward(enemy));
            else {
                const auto base=enemy.GetRotation().y;
                const float theta=base+((enemy.GetSpawnId()+runtime.state.blindCharges)%2==0 ? .82f : -.82f);
                runtime.heading={-std::cos(theta),0,std::sin(theta)};
            }
        } else runtime.heading=SpecialXZ(delta,SpecialForward(enemy));
    }
    if (in.active && !enemy.IsKnockedDown() && (out.charge || out.pounce)) {
        const auto desired=position+runtime.heading*(enemy.Definition().moveSpeed*out.movementMultiplier*speedMultiplier*
            enemy.MoveSpeedMultiplier()*dt);
        SpecialVec constrained{};
        if (EnemyNavigation::FollowSurface(&world,position,desired,enemy.Definition().collisionRadius,
                                          enemy.Definition().collisionHeight,constrained))
            enemy.SetPosition(constrained);
        else runtime.blocked=true;
        aim(runtime.heading);
        speedMultiplier=0;
        ResolveSpecialContact(enemy,position,enemy.GetPosition(),dt);
    } else if (in.active && !enemy.IsKnockedDown() && out.steerAway) {
        // Try diagonals if direct retreat hits a wall. Prefer candidates that break line of sight.
        const auto back=SpecialXZ(position-feet,SpecialForward(enemy));
        const SpecialVec side{-back.z,0,back.x}; SpecialVec chosen=position;
        float best=-10000.f;
        for (const auto v:{back,SpecialXZ(back+side*.85f),SpecialXZ(back-side*.85f),side,side*-1.f}) {
            SpecialVec candidate{};
            if (!EnemyNavigation::FollowSurface(&world,position,position+v*(enemy.Definition().moveSpeed*
                out.movementMultiplier*enemy.MoveSpeedMultiplier()*dt),enemy.Definition().collisionRadius,
                enemy.Definition().collisionHeight,candidate)) continue;
            const float score=EnemyAI::DistanceXZ(candidate,feet)+
                (SpecialLine(world,candidate+SpecialVec{0,eye,0},feet+SpecialVec{0,.8f,0}) ? 0.f : 3.f);
            if (score>best) {best=score; chosen=candidate;}
        }
        if (StageLength(chosen-position)>.001f) {enemy.SetPosition(chosen); aim(SpecialXZ(chosen-position));}
        speedMultiplier=0;
    } else {
        speedMultiplier*=out.movementMultiplier;
        if (in.active && !in.interrupted && (runtime.state.phase==SpecialPhase::Windup || out.guard) && !out.berserk)
            aim(SpecialXZ(delta,SpecialForward(enemy)));
    }
    const float lift=out.pounce ? .62f*std::sin(3.14159265f*std::clamp(1.f-runtime.state.remaining/
        EnemySpecial::RuleSeconds(config.fastPounceTime),0.f,1.f)) : 0.f;
    const float tell=(runtime.state.phase==SpecialPhase::Windup && special.kind==SpecialKind::Fast) ? -.10f : 0;
    const float pulse=out.holdingPlayer ? .055f*std::sin(runtime.state.remaining*17.f) : tell;
    const float tellTint=out.berserk ? .72f : runtime.state.phase==SpecialPhase::Windup ? .36f : 0.f;
    enemy.SpecialPresentation(out.guard,lift,pulse,tellTint,(out.holdingPlayer ? 1.06f : 1.0f));
    return out.suppressBaseAttack;
}

void GameScene::ResolveSpecialContact(Enemy& enemy,const SpecialVec& from,const SpecialVec& to,float) {
    auto& runtime=specialWorld_.states.at(enemy.GetSpawnId());
    const auto& special=enemy.Definition().special;
    auto& world=level_.EditCollision();
    const auto feet=player_.GetTransform().translate;
    if (std::abs(feet.y-to.y)<1.25f && SpecialSegmentDistance(from,to,feet)<enemy.Definition().collisionRadius+.63f &&
        SpecialLine(world,to+SpecialVec{0,.65f,0},feet+SpecialVec{0,.65f,0})) runtime.contact=true;
    if (special.kind!=SpecialKind::Tank) return;
    for (auto* other:enemies_) {
        if (other==&enemy || other->IsDead() || other->Definition().special.alarmObject) continue;
        const auto p=other->GetPosition();
        if (std::abs(p.y-to.y)>1.25f || SpecialSegmentDistance(from,to,p)>
            enemy.Definition().collisionRadius+other->Definition().collisionRadius) continue;
        if (SpecialLine(world,to+SpecialVec{0,.6f,0},p+SpecialVec{0,.6f,0}))
            other->TryKnockdown(special.rules.tankChargeImpact,runtime.heading);
    }
}

void GameScene::DrawEnemySpecialDebug() {
#if defined(USE_IMGUI)
    if (!showroom_) return;
    if (ImGui::TreeNode("Phase 2 / Special enemies")) {
        const auto canSpawn=specialWorld_.alarms.empty() &&
            std::ranges::count_if(enemies_,[](const auto* e){return !e->IsDead();})<32;
        for (const auto id:{"phase2_tank","phase2_shooter","phase2_fast"}) {
            const auto* definition=enemyDefinitions_.Find(id);
            ImGui::BeginDisabled(!canSpawn || !definition || spawnSystem_.Points().empty());
            if (ImGui::Button(definition ? definition->displayName.c_str() : id) && definition && !spawnSystem_.Points().empty()) {
                const auto& point=spawnSystem_.Points().front();
                const auto local=player_.GetTransform().translate;
                const auto wide=SpecialXZ(point.position-local,{0,0,1});
                SpecialVec pos=point.position;
                const float side=std::string_view(id)=="phase2_tank" ? -1.5f :
                    (std::string_view(id)=="phase2_fast" ? 1.5f : 0.f);
                const auto shifted=point.position+SpecialVec{-wide.z,0,wide.x}*side;
                EnemyNavigation::FollowSurface(&level_.EditCollision(),point.position,shifted,
                    definition->collisionRadius,definition->collisionHeight,pos);
                auto* instance=enemyPool_.Acquire(id,nextEnemyId_++,point.id,pos,point.rotation);
                if (instance) {enemies_.push_back(instance); selectedEnemy_=static_cast<int32_t>(enemies_.size()-1);}
            }
            ImGui::EndDisabled();
        }
        ImGui::TextUnformatted("Unfreeze AI to observe. When grabbed, tap Space repeatedly.");
        ImGui::Text("Active alarms: %zu",specialWorld_.alarms.size());
        for (const auto& a:specialWorld_.alarms) ImGui::Text("Alarm %llu: %.1fs, %d spawned",
            static_cast<unsigned long long>(a.id),a.remaining,a.spawned);
        ImGui::TreePop();
    }
#endif
}
