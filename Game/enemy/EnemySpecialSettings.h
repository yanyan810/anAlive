#pragma once
#include "EnemySpecial.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

struct EnemySpecialSettings {
    EnemySpecial::Kind kind=EnemySpecial::Kind::None;
    EnemySpecial::Config rules{};
    bool alarmObject=false;
    float alarmLife=15, alarmRadius=8, alarmInterval=3, alarmThrowTime=.65f;
    float fluidRadius=3.2f, fluidKnockdown=2.0f;
    int alarmAliveCap=3, alarmGlobalCap=3, reinforcementBudget=5, escapePresses=6;
    static EnemySpecialSettings FromJson(const nlohmann::json& j) {
        EnemySpecialSettings out;
        const auto kind=j.at("kind").get<std::string>();
        if (kind=="Tank") out.kind=EnemySpecial::Kind::Tank;
        else if (kind=="Shooter") out.kind=EnemySpecial::Kind::Shooter;
        else if (kind=="Fast") out.kind=EnemySpecial::Kind::Fast;
        else if (kind=="Alarm") out.alarmObject=true;
        else throw std::runtime_error("unknown special.kind: "+kind);
        const auto number=[&](const char* key,float& value,float minimum=0,float maximum=90) {
            value=j.value(key,value);
            if (!std::isfinite(value)||value<minimum||value>maximum)
                throw std::runtime_error(std::string("invalid special.")+key);
        };
        const auto integer=[&](const char* key,int& value,int min,int max) {
            value=j.value(key,value);
            if (value<min||value>max) throw std::runtime_error(std::string("invalid special.")+key);
        };
#define RULE(name) number(#name,out.rules.name)
        RULE(tankGuardRange); RULE(tankChargeRange); RULE(tankMinChargeRange);
        RULE(tankGuardTime); RULE(tankWindupTime); RULE(tankChargeTime); RULE(tankRecoverTime);
        RULE(tankGuardMove); number("tankGuardDamageMultiplier",out.rules.tankGuardDamageMultiplier,0,1);
        RULE(tankChargeMove); RULE(tankBlindChargeMove); RULE(tankChargeDamage); RULE(tankChargeImpact);
        RULE(shooterThrowRange); RULE(shooterMinThrowRange); RULE(shooterFleeTime); RULE(shooterFleeMove);
        RULE(shooterThrowCooldown); RULE(shooterTellTime); RULE(shooterRegenerateTime);
        RULE(fastPounceRange); RULE(fastMinPounceRange); RULE(fastTellTime); RULE(fastPounceTime);
        RULE(fastPounceMove); RULE(fastGrabTime); RULE(fastRecoverTime); RULE(fastMissRecoverTime);
        RULE(fastPounceDamage); RULE(fastFluidDamage);
        number("fastFluidSlow",out.rules.fastFluidSlow,.05f,1);
        RULE(fastFluidSlowTime); RULE(fastFluidVisualTime);
#undef RULE
        integer("tankBlindCharges",out.rules.tankBlindCharges,1,12);
        integer("shooterReinforcements",out.rules.shooterReinforcements,0,4);
        number("alarmLife",out.alarmLife,.5f); number("alarmRadius",out.alarmRadius,.5f);
        number("alarmInterval",out.alarmInterval,.2f); number("alarmThrowTime",out.alarmThrowTime,.1f,3);
        number("fluidRadius",out.fluidRadius,.1f,20); number("fluidKnockdown",out.fluidKnockdown);
        integer("alarmAliveCap",out.alarmAliveCap,1,12);
        integer("alarmGlobalCap",out.alarmGlobalCap,1,8);
        integer("reinforcementBudget",out.reinforcementBudget,1,30);
        integer("escapePresses",out.escapePresses,1,20);
        return out;
    }
};
