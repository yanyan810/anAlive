#include <cstdint>
#include "WeaponSystem.h"
#include "StageWorld.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <set>
#include <stdexcept>

namespace {
using nlohmann::json;
constexpr float kWeaponVectorLimit = 1e6f;
json Read(const std::string& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("Cannot open " + path);
    auto data = json::parse(file);
    if (!data.is_object()) throw std::runtime_error("Expected object: " + path);
    return data;
}
float Number(const json& value, float minimum, float maximum) {
    if (!value.is_number()) throw std::runtime_error("Expected numeric weapon parameter");
    const float result = value.get<float>();
    if (!std::isfinite(result) || result < minimum || result > maximum) throw std::runtime_error("Weapon parameter out of range");
    return result;
}
int32_t Integer(const json& value, int32_t minimum, int32_t maximum) {
    if (!value.is_number_integer()) throw std::runtime_error("Ammo/pellet count must be an integer");
    const double result = value.get<double>();
    if (result < minimum || result > maximum) throw std::runtime_error("Ammo/pellet count out of range");
    return static_cast<int32_t>(result);
}
WeaponSlot Slot(const json& value) {
    if (value == "Main") return WeaponSlot::kMain;
    if (value == "Sub") return WeaponSlot::kSub;
    throw std::runtime_error("slot must be Main or Sub");
}
double Weight(const json& value) {
    if (!value.is_number()) throw std::runtime_error("Weapon weight must be numeric");
    const double result = value.get<double>();
    if (!std::isfinite(result) || result < 0 || result > 1e9)
        throw std::runtime_error("Invalid weapon weight");
    return result;
}
WeaponSpawnFilter Filter(const json& value) {
    if (!value.is_object()) throw std::runtime_error("Weapon filter must be an object");
    WeaponSpawnFilter filter;
    // 誤字で条件が無視されて意図しない武器が出るのを防ぐ。
    for (const auto& [key, ignored] : value.items()) {
        (void)ignored;
        if (key != "slot" && key != "minRarity" && key != "maxRarity" && key != "types")
            throw std::runtime_error("Unknown weapon filter field: " + key);
    }
    if (value.contains("slot")) filter.slot = Slot(value.at("slot"));
    filter.minRarity = Integer(value.value("minRarity", json(1)), 1, 5);
    filter.maxRarity = Integer(value.value("maxRarity", json(5)), 1, 5);
    if (filter.minRarity > filter.maxRarity) throw std::runtime_error("minRarity exceeds maxRarity");
    if (value.contains("types")) {
        if (!value.at("types").is_array()) throw std::runtime_error("filter.types must be an array");
        for (const auto& type : value.at("types")) {
            const auto name = type.get<std::string>();
            if (name.empty()) throw std::runtime_error("Empty weapon filter type");
            filter.types.push_back(name);
        }
    }
    return filter;
}
yanEngine::Vector3 Vector(const json& value) {
    if (!value.is_array() || value.size()!=3) throw std::runtime_error("Expected 3-component vector");
    return {Number(value[0], -kWeaponVectorLimit, kWeaponVectorLimit),
        Number(value[1], -kWeaponVectorLimit, kWeaponVectorLimit), Number(value[2], -kWeaponVectorLimit, kWeaponVectorLimit)};
}

WeaponReloadTransform ReadReloadTransform(const json& value) {
    if (!value.is_object()) throw std::runtime_error("Expected a reload transform object");
    return {Vector(value.value("position",json::array({0,0,0}))),
        Vector(value.value("rotationDegrees",json::array({0,0,0})))};
}

bool ValidArmProfileId(const std::string_view& id) {
    return !id.empty() && id.size()<=64 && std::all_of(id.begin(),id.end(),[](char c) {
        return (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='-';
    });
}

WeaponArmFitting ReadArmFitting(const json& data) {
    WeaponArmFitting motion;
    motion.rightGrip=ReadReloadTransform(data.value("rightGrip",json::object()));
    motion.leftSupport=ReadReloadTransform(data.value("leftSupport",json::object()));
    motion.leftReload=ReadReloadTransform(data.value("leftReload",json::object()));
    motion.rightElbow=Vector(data.value("rightElbow",json::array({1,-1,0})));
    motion.leftElbow=Vector(data.value("leftElbow",json::array({-1,-1,0})));
    motion.rightShoulderOffset=Vector(data.value("rightShoulderOffset",json::array({0,0,0})));
    motion.leftShoulderOffset=Vector(data.value("leftShoulderOffset",json::array({0,0,0})));
    motion.armScale=Number(data.value("armScale",json(1)),WeaponArmFitting::kMinArmScale,WeaponArmFitting::kMaxArmScale);
    motion.rightWristCorrectionDegrees=Vector(data.value("rightWristCorrectionDegrees",json::array({0,0,0})));
    motion.leftWristCorrectionDegrees=Vector(data.value("leftWristCorrectionDegrees",json::array({0,0,0})));
    motion.leftTransitionClearance=Vector(data.value("leftTransitionClearance",json::array({0,0,0})));
    motion.rightFingerGrip=Number(data.value("rightFingerGrip",json(motion.rightFingerGrip)),0,1);
    motion.leftSupportFingerGrip=Number(data.value("leftSupportFingerGrip",json(motion.leftSupportFingerGrip)),0,1);
    motion.leftReloadFingerGrip=Number(data.value("leftReloadFingerGrip",json(motion.leftReloadFingerGrip)),0,1);
    return motion;
}

WeaponReloadMotion ReadReloadMotion(const json& data) {
    WeaponReloadMotion motion;
    static_cast<WeaponArmFitting&>(motion)=ReadArmFitting(data);
    const auto profiles=data.value("armProfiles",json::object());
    if (!profiles.is_object()) throw std::runtime_error("armProfiles must be an object");
    for (const auto& [id,profile]:profiles.items()) {
        if (!ValidArmProfileId(id)) throw std::runtime_error("Invalid arm profile ID: "+id);
        motion.armProfiles.emplace(id,ReadArmFitting(profile));
    }
    motion.movingMeshPrefix=data.value("movingMeshPrefix",std::string{});
    motion.partPivot=Vector(data.value("partPivot",json::array({0,0,0})));
    const auto& keys=data.at("keys");
    if (!keys.is_array() || keys.size()<2 || keys.size()>24) throw std::runtime_error("Expected 2 to 24 reload keys");
    for (const auto& key:keys) {
        const auto interpolation=key.value("interpolation",std::string("Smooth"));
        if (interpolation!="Smooth" && interpolation!="Linear") throw std::runtime_error("Unknown reload interpolation");
        const auto boundary=key.value("boundary",std::string{});
        if (!boundary.empty() && boundary!="LoopStart" && boundary!="LoopEnd")
            throw std::runtime_error("Unknown reload loop boundary");
        motion.keys.push_back({Number(key.at("time"),0,1),ReadReloadTransform(key.value("weapon",json::object())),
            ReadReloadTransform(key.value("part",json::object())),Number(key.value("leftHandBlend",json(0)),0,1),
            key.value("partVisible",true),interpolation=="Smooth" ? WeaponReloadInterpolation::kSmooth : WeaponReloadInterpolation::kLinear,
            key.value("label",std::string{}),Vector(key.value("leftHandOffset",json::array({0,0,0}))),
            Number(key.value("leftFingerCurlOffset",json(0)),-1,1),
            boundary=="LoopStart" ? WeaponReloadKeyBoundary::kLoopStart :
                boundary=="LoopEnd" ? WeaponReloadKeyBoundary::kLoopEnd : WeaponReloadKeyBoundary::kNone});
    }
    return motion;
}

void ReadGroundSettings(const json& item, WeaponDefinition& definition) {
    const auto readVector = [](const json& source, const char* key, yanEngine::Vector3& value) {
        if (source.contains(key)) value = Vector(source.at(key));
    };
    const auto readNumber = [](const json& source, const char* key, float& value) {
        if (source.contains(key)) value = Number(source.at(key), -1e6f, 1e6f);
    };
    if (item.contains("groundModel")) {
        const auto& source = item.at("groundModel");
        if (!source.is_object()) throw std::runtime_error("groundModel must be an object");
        auto& ground = definition.groundModel;
        readVector(source, "positionOffset", ground.positionOffset);
        readVector(source, "rotationDegrees", ground.rotationDegrees);
        readVector(source, "scale", ground.scale);
        readNumber(source, "contactOffset", ground.contactOffset);
        if (source.contains("collisionSize")) ground.collisionSize = Vector(source.at("collisionSize"));
    }
    if (item.contains("drop")) {
        const auto& source = item.at("drop");
        if (!source.is_object()) throw std::runtime_error("drop must be an object");
        auto& drop = definition.drop;
        readVector(source, "initialVelocity", drop.initialVelocity);
        readVector(source, "initialAngularVelocity", drop.initialAngularVelocity);
        readNumber(source, "gravityMultiplier", drop.gravityMultiplier);
        readNumber(source, "restitution", drop.restitution);
        readNumber(source, "friction", drop.friction);
        readNumber(source, "angularDamping", drop.angularDamping);
        readNumber(source, "sleepLinearSpeed", drop.sleepLinearSpeed);
        readNumber(source, "sleepAngularSpeed", drop.sleepAngularSpeed);
    }
    if (const auto error = ValidateWeaponGroundSettings(definition); !error.empty())
        throw std::runtime_error(error);
}

WeaponShotEffects ReadShotEffects(const json& data) {
    const auto object = [](const json& value) -> const json& {
        if (!value.is_object()) throw std::runtime_error("Expected a shotEffects settings object");
        return value;
    };
    const auto number = [](const json& value, const char* name, float fallback, float min, float max) {
        return Number(value.value(name, json(fallback)), min, max);
    };
    const auto readVector = [](const json& value, const char* name, const yanEngine::Vector3& fallback) {
        return value.contains(name) ? Vector(value.at(name)) : fallback;
    };
    const auto direction = [&](const json& value, const yanEngine::Vector3& fallback) {
        const auto result = readVector(value, "direction", fallback);
        const float length = StageLength(result);
        if (length < .0001f) throw std::runtime_error("Shot effect direction must be nonzero");
        return result;
    };

    WeaponShotEffects effects;
    object(data);
    effects.modelRotationDegrees = readVector(data, "modelRotationDegrees", effects.modelRotationDegrees);
    effects.viewOffset = readVector(data, "viewOffset", effects.viewOffset);
    effects.modelScale = number(data, "modelScale", effects.modelScale,
        WeaponShotEffects::kMinModelScale, WeaponShotEffects::kMaxModelScale);

    const auto recoil = object(data.value("recoil", json::object()));
    auto& r = effects.recoil;
    r.backwardDistance = number(recoil, "backwardDistance", r.backwardDistance, 0, .2f);
    r.pitchDegrees = number(recoil, "pitchDegrees", r.pitchDegrees, 0, 45);
    r.yawDegrees = number(recoil, "yawDegrees", r.yawDegrees, 0, 15);
    r.kickTime = number(recoil, "kickTime", r.kickTime, 0, .25f);
    r.returnTime = number(recoil, "returnTime", r.returnTime, .001f, 3);
    r.cameraMultiplier = number(recoil, "cameraMultiplier", r.cameraMultiplier, 0, 1);

    const auto muzzle = object(data.value("muzzleFlash", json::object()));
    auto& m = effects.muzzle;
    m.enabled = muzzle.value("enabled", m.enabled);
    m.position = readVector(muzzle, "position", m.position);
    m.direction = direction(muzzle, m.direction);
    m.sizeMultiplier = number(muzzle, "sizeMultiplier", m.sizeMultiplier, .01f, 5);
    m.duration = number(muzzle, "duration", m.duration, .001f, .25f);
    m.lightMultiplier = number(muzzle, "lightMultiplier", m.lightMultiplier, 0, 3);

    const auto casing = object(data.value("casing", json::object()));
    auto& c = effects.casing;
    c.enabled = casing.value("enabled", c.enabled);
    c.shotgunShell = casing.value("shotgunShell", c.shotgunShell);
    c.position = readVector(casing, "position", c.position);
    c.direction = direction(casing, c.direction);
    c.speed = number(casing, "speed", c.speed, 0, 15);
    c.spinDegreesPerSecond = number(casing, "spinDegreesPerSecond", c.spinDegreesPerSecond, 0, 3600);
    c.delay = number(casing, "delay", c.delay, 0, 1);
    c.gravityMultiplier = number(casing, "gravityMultiplier", c.gravityMultiplier, 0, 5);
    c.lifetime = number(casing, "lifetime", c.lifetime, .01f, 10);
    c.maxActive = Integer(casing.value("maxActive", json(c.maxActive)), 1, WeaponCasingSettings::kCapacity);
    return effects;
}

WeaponTracerSettings ReadTracer(const json& data) {
    if (!data.is_object()) throw std::runtime_error("Expected a tracer settings object");
    const auto readColor = [&](const char* name, const yanEngine::Vector3& fallback) {
        if (!data.contains(name)) return fallback;
        const auto& color = data.at(name);
        if (!color.is_array() || color.size() != 3)
            throw std::runtime_error(std::string(name) + " must contain three linear RGB components");
        return yanEngine::Vector3{Number(color[0], 0, 1), Number(color[1], 0, 1), Number(color[2], 0, 1)};
    };
    WeaponTracerSettings tracer;
    tracer.enabled = data.value("enabled", tracer.enabled);
    tracer.speed = Number(data.value("speed", json(tracer.speed)), 1.0f, 5000.0f);
    tracer.width = Number(data.value("width", json(tracer.width)), .001f, .1f);
    tracer.brightness = Number(data.value("brightness", json(tracer.brightness)), .01f, 5.0f);
    tracer.trailLength = Number(data.value("trailLength", json(tracer.trailLength)), .02f, 30.0f);
    tracer.lifetime = Number(data.value("lifetime", json(tracer.lifetime)), .02f, 10.0f);
    tracer.glowWidth = Number(data.value("glowWidth", json(tracer.width * 4)), tracer.width, .5f);
    const float defaultFade = std::clamp(tracer.trailLength / tracer.speed, .05f, .11f);
    tracer.fadeOutTime = Number(data.value("fadeOutTime", json(defaultFade)), .001f, 2.0f);
    tracer.coreColor = readColor("coreColor", tracer.coreColor);
    tracer.glowColor = readColor("glowColor", tracer.glowColor);
    return tracer;
}
std::optional<WeaponGroundPose> WeaponFloor(const StageWorld& world, const yanEngine::Vector3& start, float range) {
    StageHit nearest{range, {}};
    for (const auto& collider : world.colliders) {
        if (collider.playerOnly) continue;
        StageHit hit;
        if (StageWorld::CastBox(collider, start, {0, -1, 0}, nearest.distance, {}, hit) &&
            hit.normal.y >= .55f)
            nearest = hit;
    }
    if (nearest.normal.y == 0) return std::nullopt;
    return WeaponGroundPose{start - yanEngine::Vector3{0, nearest.distance, 0}, {}, nearest.normal};
}

constexpr float kDropSkin = .002f;
constexpr float kDropFloorNormal = .55f;
constexpr double kDropTick = 1.0 / 120.0;
constexpr float kDegreesToRadians = .01745329252f;

yanEngine::Vector3 DropPadding(const StageCollider& collider, const WeaponDropMotion& body, float skin = 0) {
    const auto& m = collider.inverse.m;
    yanEngine::Vector3 padding{};
    float* components[]{&padding.x, &padding.y, &padding.z};
    for (int32_t i = 0; i < 3; ++i)
        *components[i] = (body.radius - skin) * std::hypot(m[0][i], m[2][i]) +
            (body.halfHeight - skin) * std::abs(m[1][i]);
    return padding;
}

bool DropPositionClear(const StageWorld* world, const WeaponDropMotion& body, const yanEngine::Vector3& position) {
    if (!world) return true;
    for (const auto& collider : world->colliders)
        if (!collider.playerOnly && StageWorld::IntersectsBox(collider, position, {1, 0, 0}, 0,
            DropPadding(collider, body, kDropSkin)))
            return false;
    return true;
}

// The stage slabs are swept with a cylindrical envelope around the tumbling weapon.
// Ignore separating contacts so an object can move along a floor or out of a seam.
bool SweepWeaponDrop(const StageWorld* world, const WeaponDropMotion& body,
    const yanEngine::Vector3& start, const yanEngine::Vector3& direction, float range, StageHit& nearest) {
    nearest = {range, {}};
    bool found = false;
    if (world) for (const auto& collider : world->colliders) {
        if (!collider.enabled || collider.playerOnly) continue;
        StageHit hit;
        if (StageWorld::CastBox(collider, start, direction, nearest.distance, DropPadding(collider, body), hit) &&
            StageDot(direction, hit.normal) < -1e-5f) {
            nearest = hit;
            found = true;
        }
    }
    if (body.legacyFloor && direction.y < -1e-5f) {
        const float distance = std::max(0.0f, (start.y - *body.legacyFloor - body.halfHeight) / -direction.y);
        if (distance <= nearest.distance) {
            nearest = {distance, {0, 1, 0}};
            found = true;
        }
    }
    return found;
}
}

std::string ValidateWeaponViewModel(const WeaponShotEffects& effects) {
    if (!std::isfinite(effects.modelScale) ||
        effects.modelScale < WeaponShotEffects::kMinModelScale || effects.modelScale > WeaponShotEffects::kMaxModelScale)
        return "shotEffects.modelScale must be in [0.001, 10]";
    const auto valid = [](const yanEngine::Vector3& vector) {
        for (float value : {vector.x, vector.y, vector.z})
            if (!std::isfinite(value) || std::abs(value) > kWeaponVectorLimit) return false;
        return true;
    };
    if (!valid(effects.viewOffset)) return "shotEffects.viewOffset must be finite and in [-1000000, 1000000]";
    if (!valid(effects.modelRotationDegrees)) return "shotEffects.modelRotationDegrees must be finite and in [-1000000, 1000000]";
    return {};
}

nlohmann::json EncodeWeaponReloadMotion(const WeaponReloadMotion& motion) {
    const auto vector=[](const yanEngine::Vector3& v) { return json::array({v.x,v.y,v.z}); };
    const auto transform=[&](const WeaponReloadTransform& t) {
        return json{{"position",vector(t.position)},{"rotationDegrees",vector(t.rotationDegrees)}};
    };
    const auto fitting=[&](const WeaponArmFitting& fit) {
        return json{{"rightGrip",transform(fit.rightGrip)},{"leftSupport",transform(fit.leftSupport)},
            {"leftReload",transform(fit.leftReload)},{"rightElbow",vector(fit.rightElbow)},
            {"leftElbow",vector(fit.leftElbow)},{"rightShoulderOffset",vector(fit.rightShoulderOffset)},
            {"leftShoulderOffset",vector(fit.leftShoulderOffset)},{"armScale",fit.armScale},
            {"rightWristCorrectionDegrees",vector(fit.rightWristCorrectionDegrees)},
            {"leftWristCorrectionDegrees",vector(fit.leftWristCorrectionDegrees)},
            {"leftTransitionClearance",vector(fit.leftTransitionClearance)},{"rightFingerGrip",fit.rightFingerGrip},
            {"leftSupportFingerGrip",fit.leftSupportFingerGrip},{"leftReloadFingerGrip",fit.leftReloadFingerGrip}};
    };
    json keys=json::array();
    for (const auto& key:motion.keys) {
        keys.push_back({{"time",key.time},{"weapon",transform(key.weapon)},{"part",transform(key.part)},
            {"leftHandBlend",key.leftHandBlend},{"partVisible",key.partVisible},
            {"interpolation",key.interpolation==WeaponReloadInterpolation::kSmooth ? "Smooth" : "Linear"},{"label",key.label}});
        if (StageLength(key.leftHandOffset)!=0) keys.back()["leftHandOffset"]=vector(key.leftHandOffset);
        if (key.leftFingerCurlOffset!=0) keys.back()["leftFingerCurlOffset"]=key.leftFingerCurlOffset;
        if (key.boundary!=WeaponReloadKeyBoundary::kNone)
            keys.back()["boundary"]=key.boundary==WeaponReloadKeyBoundary::kLoopStart ? "LoopStart" : "LoopEnd";
    }
    auto result=fitting(motion);
    result["movingMeshPrefix"]=motion.movingMeshPrefix;
    result["partPivot"]=vector(motion.partPivot);
    result["keys"]=std::move(keys);
    for (const auto& [id,fit]:motion.armProfiles) result["armProfiles"][id]=fitting(fit);
    return result;
}

std::string ValidateWeaponReloadMotion(const WeaponDefinition& definition) {
    if (!definition.reloadMotion) return {};
    const auto& motion=*definition.reloadMotion;
    const auto validVector=[](const yanEngine::Vector3& v,float limit) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
            std::max({std::abs(v.x),std::abs(v.y),std::abs(v.z)})<=limit;
    };
    const auto validTransform=[&](const WeaponReloadTransform& t,float limit) {
        return validVector(t.position,limit) && validVector(t.rotationDegrees,360);
    };
    if (!definition.shotEffects) return "Reload motion requires a first-person view model";
    if (definition.reloadMode==WeaponReloadMode::kMagazine && definition.reloadTime<=0)
        return "Reload motion requires positive Reload Time";
    if (motion.movingMeshPrefix.size()>80 || !validVector(motion.partPivot,5)) return "Invalid moving part attachment";
    const auto validateFitting=[&](const WeaponArmFitting& fit) -> std::string {
        if (!validTransform(fit.rightGrip,5) || !validTransform(fit.leftSupport,5) || !validTransform(fit.leftReload,5))
            return "Invalid reload attachment transform";
        if (!validVector(fit.leftElbow,5) || !validVector(fit.rightElbow,5) ||
            StageLength(fit.leftElbow)<.01f || StageLength(fit.rightElbow)<.01f) return "Invalid elbow direction";
        if (!validVector(fit.rightShoulderOffset,.35f) || !validVector(fit.leftShoulderOffset,.35f))
            return "Shoulder offset must stay within +/- 0.35 m";
        if (!std::isfinite(fit.armScale) || fit.armScale<WeaponArmFitting::kMinArmScale ||
            fit.armScale>WeaponArmFitting::kMaxArmScale) return "Arm model scale must be in [0.65, 1.35]";
        if (!validVector(fit.rightWristCorrectionDegrees,180) || !validVector(fit.leftWristCorrectionDegrees,180))
            return "Wrist correction must stay within +/- 180 degrees";
        if (!validVector(fit.leftTransitionClearance,.2f)) return "Hand transfer clearance must stay within +/- 0.2 m";
        for (float grip:{fit.rightFingerGrip,fit.leftSupportFingerGrip,fit.leftReloadFingerGrip})
            if (!std::isfinite(grip) || grip<0 || grip>1) return "Finger grip must be in [0, 1]";
        return {};
    };
    if (const auto error=validateFitting(motion); !error.empty()) return error;
    for (const auto& [id,fit]:motion.armProfiles) {
        if (!ValidArmProfileId(id)) return "Invalid arm profile ID: "+id;
        if (const auto error=validateFitting(fit); !error.empty()) return id+": "+error;
    }
    if (motion.keys.size()<2 || motion.keys.size()>24 || motion.keys.front().time!=0 || motion.keys.back().time!=1)
        return "Reload timeline needs 2 to 24 keys starting at 0 and ending at 1";
    float previous=-1;
    float loopStart=-1, loopEnd=-1;
    for (const auto& key:motion.keys) {
        if (!std::isfinite(key.time) || key.time<=previous || key.time>1 ||
            !validTransform(key.weapon,1) || !validTransform(key.part,5) ||
            !std::isfinite(key.leftHandBlend) || key.leftHandBlend<0 || key.leftHandBlend>1 || key.label.size()>48 ||
            !validVector(key.leftHandOffset,5) || !std::isfinite(key.leftFingerCurlOffset) || std::abs(key.leftFingerCurlOffset)>1)
            return "Invalid reload key or key order";
        if (key.boundary!=WeaponReloadKeyBoundary::kNone) {
            auto& boundaryTime=key.boundary==WeaponReloadKeyBoundary::kLoopStart ? loopStart : loopEnd;
            if (definition.reloadMode!=WeaponReloadMode::kPerRound || boundaryTime>=0 || key.time<=0 || key.time>=1)
                return "Per-round loop boundaries must be unique interior keys";
            boundaryTime=key.time;
        }
        previous=key.time;
    }
    if ((loopStart>=0 || loopEnd>=0) && (loopStart<0 || loopEnd<=loopStart))
        return "Per-round loop needs an ordered start and end";
    for (const auto* endpoint:{&motion.keys.front(),&motion.keys.back()}) {
        if (endpoint->leftHandBlend!=0 || !endpoint->partVisible || StageLength(endpoint->weapon.position)!=0 ||
            StageLength(endpoint->weapon.rotationDegrees)!=0 || StageLength(endpoint->part.position)!=0 ||
            StageLength(endpoint->part.rotationDegrees)!=0 || StageLength(endpoint->leftHandOffset)!=0 ||
            endpoint->leftFingerCurlOffset!=0) return "The first and last reload keys must use the held pose";
    }
    return {};
}

std::string ValidateWeaponGroundSettings(const WeaponDefinition& definition) {
    const auto& model = definition.groundModel;
    const auto& drop = definition.drop;
    const auto valid = [](float value, float min, float max) {
        return std::isfinite(value) && value >= min && value <= max;
    };
    const auto vector = [&](const yanEngine::Vector3& value, float min, float max) {
        return valid(value.x, min, max) && valid(value.y, min, max) && valid(value.z, min, max);
    };
    if (!vector(model.positionOffset, -2, 2)) return "groundModel.positionOffset must be in [-2, 2]";
    if (!vector(model.rotationDegrees, -360, 360)) return "groundModel.rotationDegrees must be in [-360, 360]";
    if (!vector(model.scale, .001f, 10)) return "groundModel.scale must be in [0.001, 10]";
    if (!valid(model.contactOffset, -.1f, .1f)) return "groundModel.contactOffset must be in [-0.1, 0.1]";
    if (model.collisionSize && !vector(*model.collisionSize, .01f, 5)) return "groundModel.collisionSize must be in [0.01, 5]";
    if (!vector(drop.initialVelocity, -15, 15)) return "drop.initialVelocity must be in [-15, 15]";
    if (!vector(drop.initialAngularVelocity, -1080, 1080)) return "drop.initialAngularVelocity must be in [-1080, 1080]";
    if (!valid(drop.gravityMultiplier, .05f, 5)) return "drop.gravityMultiplier must be in [0.05, 5]";
    if (!valid(drop.restitution, 0, .8f)) return "drop.restitution must be in [0, 0.8]";
    if (!valid(drop.friction, .1f, 40)) return "drop.friction must be in [0.1, 40]";
    if (!valid(drop.angularDamping, .1f, 40)) return "drop.angularDamping must be in [0.1, 40]";
    if (!valid(drop.sleepLinearSpeed, .01f, 1)) return "drop.sleepLinearSpeed must be in [0.01, 1]";
    if (!valid(drop.sleepAngularSpeed, .1f, 45)) return "drop.sleepAngularSpeed must be in [0.1, 45]";
    return {};
}

WeaponGroundPose PlaceWeaponOnGround(const yanEngine::Vector3& position, const yanEngine::Vector3& rotation,
    const StageWorld& world, float fallbackFloor) {
    auto ground = WeaponFloor(world, position + yanEngine::Vector3{0, .35f, 0}, 2.35f);
    if (!ground) ground = WeaponGroundPose{{position.x, world.playerGravity ? position.y : fallbackFloor, position.z}};
    ground->rotation = rotation;
    return *ground;
}

yanEngine::Matrix4x4 WeaponGroundModelWorld(const yanEngine::AABB& bounds, const WeaponGroundModelSettings& settings,
    const WeaponGroundPose& pose) {
    const auto local = yanEngine::Matrix4x4::MakeAffineMatrix(settings.scale, settings.rotationDegrees * kDegreesToRadians, {});
    const auto tilt = yanEngine::Matrix4x4::RotateXYZ(pose.rotation.x, 0, pose.rotation.z);
    const auto model = local * tilt;
    const auto box = yanEngine::TransformAABB(bounds, model);
    const yanEngine::Vector3 contact{(box.min.x + box.max.x) * .5f, box.min.y, (box.min.z + box.max.z) * .5f};
    const yanEngine::Vector3 heading{std::sin(pose.rotation.y), 0, std::cos(pose.rotation.y)};
    const auto right = yanEngine::Matrix4x4::Normalize(yanEngine::Matrix4x4::Cross(pose.normal, heading));
    const auto forward = yanEngine::Matrix4x4::Cross(right, pose.normal);
    yanEngine::Matrix4x4 surface = yanEngine::Matrix4x4::MakeIdentity4x4();
    surface.m[0][0] = right.x; surface.m[0][1] = right.y; surface.m[0][2] = right.z;
    surface.m[1][0] = pose.normal.x; surface.m[1][1] = pose.normal.y; surface.m[1][2] = pose.normal.z;
    surface.m[2][0] = forward.x; surface.m[2][1] = forward.y; surface.m[2][2] = forward.z;
    return model * yanEngine::Matrix4x4::Translation(settings.positionOffset + yanEngine::Vector3{0, settings.contactOffset, 0} - contact) *
        surface * yanEngine::Matrix4x4::Translation(pose.position);
}

std::optional<WeaponDropMotion> WeaponDropMotion::Start(const WeaponDefinition& definition,
    const yanEngine::Vector3& player, float yaw, float releaseHeight, const StageWorld* world, std::optional<float> legacyFloor) {
    WeaponDropMotion body;
    const auto size = definition.groundModel.collisionSize.value_or(definition.pickupScale * 2);
    // A rotation can put the length of the model in either horizontal direction.
    body.radius = .5f * StageLength(size);
    body.halfHeight = size.y * .5f;
    const auto ground = world ? WeaponFloor(*world, player + yanEngine::Vector3{0, .4f, 0}, 30) : std::nullopt;
    if (!ground) {
        if (world && world->playerGravity) return std::nullopt;
        body.legacyFloor = legacyFloor.value_or(player.y);
    }

    const yanEngine::Vector3 right{std::cos(yaw), 0, -std::sin(yaw)};
    const yanEngine::Vector3 forward{std::sin(yaw), 0, std::cos(yaw)};
    auto hand = player + yanEngine::Vector3{0, std::max(releaseHeight, body.halfHeight + .05f), 0};
    // A hand offset can be blocked when the player exchanges weapons against a wall.
    if (!DropPositionClear(world, body, hand)) {
        const yanEngine::Vector3 directions[]{right, right * -1, forward, forward * -1};
        bool clear = false;
        const float shift = std::min(body.radius, .8f);
        for (const auto& direction : directions) {
            const auto candidate = hand + direction * shift;
            StageHit obstruction;
            if (world->Raycast(hand, direction, shift, obstruction) || !DropPositionClear(world, body, candidate)) continue;
            hand = candidate;
            clear = true;
            break;
        }
        if (!clear) return std::nullopt;
    }
    const auto reach = right * .28f + forward * .30f;
    const float length = StageLength(reach);
    const auto direction = reach * (1 / length);
    StageHit hit;
    const bool blocked = SweepWeaponDrop(world, body, hand, direction, length, hit);
    body.position = hand + direction * (blocked ? std::max(0.0f, hit.distance - kDropSkin) : length);
    body.recoveryGround = ground ? ground->position : yanEngine::Vector3{player.x, *body.legacyFloor, player.z};
    const auto& drop = definition.drop;
    body.rotation = {0, yaw, -1.15f};
    body.velocity = right * drop.initialVelocity.x + yanEngine::Vector3{0, drop.initialVelocity.y, 0} + forward * drop.initialVelocity.z;
    body.angularVelocity = drop.initialAngularVelocity * kDegreesToRadians;
    body.active = true;
    return body;
}

WeaponGroundPose WeaponDropMotion::GroundPose() const {
    // For an inclined slab the sweep touches at the downhill edge of the proxy.
    // Project its center to the same contact plane before drawing the inclined model.
    const float slope = std::hypot(supportNormal.x, supportNormal.z);
    const float support = halfHeight + radius * slope / supportNormal.y;
    return {position - yanEngine::Vector3{0, support + kDropSkin, 0}, rotation, supportNormal};
}

void WeaponDropMotion::Update(float dt, const WeaponDropSettings& settings, const StageWorld* world) {
    if (!active || !std::isfinite(dt) || dt <= 0) return;
    constexpr float tick = static_cast<float>(kDropTick);
    const float angularDecay = std::exp(-settings.angularDamping * tick);
    const float airAngularDecay = std::exp(-settings.angularDamping * tick * .20f);
    const float groundDecay = std::exp(-settings.friction * tick);
    pendingTime += std::min(dt, .25f);
    while (active && pendingTime >= kDropTick) {
        pendingTime -= kDropTick;
        velocity.y = std::max(-45.0f, velocity.y - 9.81f * settings.gravityMultiplier * tick);
        supportNormal = {0, 1, 0};
        bool supported = false;
        float timeLeft = tick;
        for (int32_t contact = 0; contact < 4 && timeLeft > 1e-6f; ++contact) {
            const float speed = StageLength(velocity);
            if (speed < 1e-5f) break;
            const auto direction = velocity * (1 / speed);
            StageHit hit;
            if (!SweepWeaponDrop(world, *this, position, direction, speed * timeLeft, hit)) {
                position += velocity * timeLeft;
                break;
            }
            position += direction * hit.distance + hit.normal * kDropSkin;
            timeLeft -= hit.distance / speed;
            const float approach = -StageDot(velocity, hit.normal);
            const bool floor = hit.normal.y >= kDropFloorNormal;
            const float bounce = approach > .8f ? approach * settings.restitution : 0;
            if (floor && bounce < .20f) {
                supported = true;
                supportNormal = hit.normal;
                velocity -= hit.normal * StageDot(velocity, hit.normal);
            } else {
                velocity += hit.normal * (approach + bounce);
                angularVelocity *= .82f;
            }
        }

        rotation += angularVelocity * tick;
        // Reduce spin in flight and bring the weapon to its authored resting orientation on contact.
        angularVelocity *= supported ? angularDecay : airAngularDecay;
        if (supported) {
            velocity *= groundDecay;
            rotation.x = std::remainder(rotation.x, 6.28318530718f) * angularDecay;
            rotation.z = std::remainder(rotation.z, 6.28318530718f) * angularDecay;
            if (StageLength(velocity) < settings.sleepLinearSpeed &&
                StageLength(angularVelocity) < settings.sleepAngularSpeed * kDegreesToRadians &&
                std::hypot(rotation.x, rotation.z) < .035f) {
                StageHit support;
                if (SweepWeaponDrop(world, *this, position, {0, -1, 0}, .01f, support) && support.normal.y >= kDropFloorNormal) {
                    supportNormal = support.normal;
                    rotation.x = rotation.z = 0;
                    velocity = angularVelocity = {};
                    active = false;
                }
            }
        }
        // A fall out of the collision world returns the same pickup to its release floor.
        // Normal platforms and stairs can still lead to any lower floor in the stage.
        if (position.y < recoveryGround.y - 30) {
            position = recoveryGround + yanEngine::Vector3{0, halfHeight + kDropSkin, 0};
            rotation.x = rotation.z = 0;
            velocity = angularVelocity = {};
            active = false;
        }
    }
}

float AdvanceWeaponCrosshairKick(float extraGap, const WeaponCrosshairKickSettings& settings,
    float dt, const WeaponShotTimes& shots) {
    const auto recover = [&](float elapsed) {
        extraGap *= std::exp2(-elapsed / settings.recoveryHalfLifeSeconds);
    };
    // Shot times are ordered offsets from the start of this update.
    float previous = 0.0f;
    for (size_t i = 0; i < shots.count; ++i) {
        recover(shots.elapsed[i] - previous);
        extraGap = std::min(settings.maxExtraGapPixels,
            settings.gapPerShotPixels + extraGap * settings.accumulationMultiplier);
        previous = shots.elapsed[i];
    }
    recover(dt - previous);
    return extraGap;
}

bool WeaponSystem::TryPickup(const yanEngine::Vector3& player, WeaponRuntime& weapon, const StageWorld* world, float yaw,
    float releaseHeight, std::optional<float> legacyFloor) {
    const auto index=Nearest(player);
    return index && TryPickupAt(*index, player, weapon, world, yaw, releaseHeight, legacyFloor);
}

bool WeaponSystem::TryPickupAt(size_t index, const yanEngine::Vector3& player, WeaponRuntime& weapon, const StageWorld* world,
    float yaw, float releaseHeight, std::optional<float> legacyFloor) {
    if (index >= pickups_.size()) return false;
    auto& selected=pickups_[index];
    if (!selected.visible || selected.pickedUp) return false;
    const auto* definition=PickupDefinition(selected);
    if (!definition) return false;
    const bool sameWeapon=weapon.Definition().id==definition->id;
    WeaponRuntime incoming;
    if (!sameWeapon) {
        if (selected.savedWeapon) incoming=*selected.savedWeapon;
        else if (!incoming.Equip(*definition)) return false;
    }
    if (!sameWeapon && !weapon.Definition().id.empty()) {
        const auto motion = WeaponDropMotion::Start(weapon.Definition(), player, yaw, releaseHeight, world, legacyFloor);
        if (!motion) return false; // An obstructed release must leave both weapons intact.
        auto outgoing=weapon; outgoing.PrepareForDrop();
        const auto firstDrop=pickups_.begin()+points_.size();
        auto destination=std::find_if(firstDrop,pickups_.end(),[&](const auto& p) {
            return p.visible && !p.pickedUp && p.weaponId==outgoing.Definition().id;
        });
        const bool relocating=destination!=pickups_.end();
        if (!relocating) {
            destination=selected.savedWeapon ? pickups_.begin()+index :
                std::find_if(firstDrop,pickups_.end(),[](const auto& p) { return p.pickedUp; });
        }
        WeaponPickup dropped;
        dropped.spawnPointId=relocating ? destination->spawnPointId : "dropped-"+std::to_string(nextDropId_++);
        dropped.weaponId=outgoing.Definition().id;
        dropped.position = motion->position;
        dropped.rotation = motion->rotation;
        dropped.dropMotion = motion;
        dropped.savedWeapon = std::move(outgoing);
        if (relocating && selected.savedWeapon) {
            selected.visible=false;
            selected.pickedUp=true;
        }
        if (destination!=pickups_.end()) *destination=std::move(dropped);
        else pickups_.push_back(std::move(dropped));
    } else if (selected.savedWeapon) {
        selected.visible=false; selected.pickedUp=true;
    }
    if (sameWeapon) weapon.ResetAmmo();
    else weapon=std::move(incoming);
    return true;
}

void WeaponSystem::UpdateDrops(float dt, const StageWorld* world) {
    for (auto& pickup : pickups_) {
        if (!pickup.visible || !pickup.dropMotion || !pickup.dropMotion->active) continue;
        auto& motion = *pickup.dropMotion;
        motion.Update(dt, pickup.savedWeapon->Definition().drop, world);
        pickup.position = motion.position;
        pickup.rotation = motion.rotation;
    }
}

bool WeaponSystem::Load(const std::string& definitionsPath, const std::string& levelPath,
    const std::optional<WeaponRandomSettings>& settingsOverride, const nlohmann::json* draft) {
    try {
        const auto definitions = Read(definitionsPath);
        return LoadDocuments(definitions, draft ? *draft : Read(levelPath), settingsOverride);
    } catch (const std::exception& exception) {
        error_ = exception.what();
        return false;
    }
}

#if defined(_DEBUG) && defined(_M_X64) && defined(USE_IMGUI)
bool WeaponSystem::LoadLiveDefinitions(const nlohmann::json& definitions) {
    return LoadDocuments(definitions, json::object(), WeaponRandomSettings{true, 0});
}

bool WeaponRuntime::ApplyLiveDefinition(const WeaponDefinition& definition) {
    if (definition.id != definition_.id) return false;
    if (Reloading() && (definition.reloadMode != definition_.reloadMode ||
        definition.magazineSize != definition_.magazineSize || definition.maxReserveAmmo != definition_.maxReserveAmmo ||
        definition.infiniteReserveAmmo != definition_.infiniteReserveAmmo ||
        definition.reloadTime != definition_.reloadTime || definition.reloadStartTime != definition_.reloadStartTime ||
        definition.reloadPerRoundTime != definition_.reloadPerRoundTime ||
        definition.reloadEndTime != definition_.reloadEndTime ||
        definition.reloadCanInterrupt != definition_.reloadCanInterrupt)) return false;
    if (BurstRemaining() > 0 && (definition.fireMode != definition_.fireMode ||
        definition.burstCount != definition_.burstCount || definition.burstInterval != definition_.burstInterval ||
        definition.ammoPerShot != definition_.ammoPerShot || definition.magazineSize != definition_.magazineSize))
        return false;
    definition_ = definition;
    magazine_ = std::min(magazine_, definition.magazineSize);
    reserve_ = std::min(reserve_, definition.maxReserveAmmo);
    return true;
}
#endif

bool WeaponSystem::LoadDocuments(const json& source, const json& level,
    const std::optional<WeaponRandomSettings>& settingsOverride) {
    try {
        WeaponSystem loaded;
        std::set<std::string> ids;
        if (!source.at("weapons").is_array()) throw std::runtime_error("weapons must be an array");
        for (const auto& item : source.at("weapons")) {
            WeaponDefinition definition;
            definition.id = item.at("id").get<std::string>();
            if (definition.id.empty() || !ids.insert(definition.id).second) throw std::runtime_error("Empty/duplicate weapon ID: " + definition.id);
            definition.displayName = item.at("displayName").get<std::string>();
            if (definition.displayName.empty() || definition.displayName.size()>48) throw std::runtime_error("Invalid weapon name: " + definition.id);
            definition.type = item.value("type", std::string("Unknown"));
            if (definition.type.empty()) throw std::runtime_error("Empty weapon type: " + definition.id);
            if (item.contains("slot")) definition.slot = Slot(item.at("slot"));
            definition.rarity = Integer(item.value("rarity", json(1)), 1, 5);
            definition.spawnWeight = Weight(item.value("weight", json(1)));
            definition.damage = Number(item.at("damage"),.001f,100000);
            definition.fireInterval = Number(item.at("fireInterval"),.001f,3600);

            const std::string fireMode =
                item.value("fireMode", std::string("SemiAuto"));

            const auto mode = std::ranges::find_if(kWeaponFireModes,
                [&](const auto& row) { return fireMode == row.name; });
            if (mode == kWeaponFireModes.end()) {
                throw std::runtime_error("Unknown fireMode for weapon: " + definition.id);
            }
            definition.fireMode = mode->mode;

            definition.range = Number(item.at("range"),.001f,100000);
            // 既存の武器JSONも読み込めるよう、新しい弾パラメータは省略時に定義の初期値を使う。
            if (item.contains("bulletSpeed")) definition.bulletSpeed = Number(item.at("bulletSpeed"),.001f,100000);
            if (item.contains("bulletLifeTime")) definition.bulletLifeTime = Number(item.at("bulletLifeTime"),.001f,60);
            definition.magazineSize = Integer(item.at("magazineSize"),1,100000);
            definition.reserveAmmo = Integer(item.at("reserveAmmo"),0,1000000);
            definition.infiniteReserveAmmo = item.value("infiniteReserveAmmo",false);
            definition.maxReserveAmmo = item.contains("maxReserveAmmo") ? Integer(item.at("maxReserveAmmo"),0,1000000) : definition.reserveAmmo;
            if (definition.reserveAmmo > definition.maxReserveAmmo) throw std::runtime_error("Reserve exceeds maximum: " + definition.id);
            definition.reloadTime = Number(item.value("reloadTime",json(0)),0,3600);
            definition.ammoPerShot = Integer(item.value("ammoPerShot",json(1)),1,100000);
            definition.burstCount = Integer(item.value("burstCount",json(3)),1,64);
            definition.burstInterval = Number(item.value("burstInterval",json(.07)),0,3600);
            const auto reloadMode = item.value("reloadMode",std::string("Magazine"));
            if (reloadMode == "Magazine") definition.reloadMode = WeaponReloadMode::kMagazine;
            else if (reloadMode == "PerRound") definition.reloadMode = WeaponReloadMode::kPerRound;
            else throw std::runtime_error("Unknown reloadMode for weapon: " + definition.id);
            definition.reloadStartTime = Number(item.value("reloadStartTime",json(.25)),0,3600);
            definition.reloadPerRoundTime = Number(item.value("reloadPerRoundTime",json(.55)),0,3600);
            definition.reloadEndTime = Number(item.value("reloadEndTime",json(.30)),0,3600);
            definition.reloadCanInterrupt = item.value("reloadCanInterrupt",true);
            if (item.contains("pelletCount")) definition.pelletCount = Integer(item.at("pelletCount"),1,64);
            // 旧JSONとの互換性も残す
            if (item.contains("hipSpreadDegrees")) {
                definition.hipSpreadDegrees =
                    Number(item.at("hipSpreadDegrees"), 0, 45);
            }
            else if (item.contains("spreadDegrees")) {
                definition.hipSpreadDegrees =
                    Number(item.at("spreadDegrees"), 0, 45);
            }

            if (item.contains("adsSpreadDegrees")) {
                definition.adsSpreadDegrees =
                    Number(item.at("adsSpreadDegrees"), 0, 45);
            }
            else {
                definition.adsSpreadDegrees =
                    definition.hipSpreadDegrees;
            }

            if (item.contains("crosshairKick")) {
                const auto& data = item.at("crosshairKick");
                if (!data.is_object()) throw std::runtime_error(definition.id + ".crosshairKick must be an object");
                auto& kick = definition.crosshairKick;
                kick.gapPerShotPixels = Number(data.value("gapPerShotPixels", json(kick.gapPerShotPixels)), 0, 160);
                kick.maxExtraGapPixels = Number(data.value("maxExtraGapPixels", json(kick.maxExtraGapPixels)), 0, 160);
                kick.recoveryHalfLifeSeconds =
                    Number(data.value("recoveryHalfLifeSeconds", json(kick.recoveryHalfLifeSeconds)), .01f, 3);
                kick.accumulationMultiplier =
                    Number(data.value("accumulationMultiplier", json(kick.accumulationMultiplier)), 0, 2);
            }

            if (item.contains("adsFov")) {
                definition.adsFovDegrees =
                    Number(item.at("adsFov"), 5.0f, 120.0f);
            }

            if (item.contains("adsTransitionTime")) {
                definition.adsTransitionTime =
                    Number(item.at("adsTransitionTime"), 0.01f, 5.0f);
            }

            if (item.contains("adsSensitivityMultiplier")) {
                definition.adsSensitivityMultiplier =
                    Number(
                        item.at("adsSensitivityMultiplier"),
                        0.05f,
                        2.0f);
            }

            if (item.contains("shotEffects")) {
                try {
                    definition.shotEffects = ReadShotEffects(item.at("shotEffects"));
                } catch (const std::exception& error) {
                    throw std::runtime_error(definition.id + ".shotEffects: " + error.what());
                }
            }
            if (item.contains("tracer")) {
                try {
                    definition.tracer = ReadTracer(item.at("tracer"));
                } catch (const std::exception& error) {
                    throw std::runtime_error(definition.id + ".tracer: " + error.what());
                }
            }
            if (item.contains("pickupScale")) definition.pickupScale = Vector(item.at("pickupScale"));
            if (definition.pickupScale.x<=0 || definition.pickupScale.y<=0 || definition.pickupScale.z<=0) throw std::runtime_error("Invalid pickup scale");
            if (item.contains("pickupColor")) definition.pickupColor = Vector(item.at("pickupColor"));
            const auto color = definition.pickupColor;
            if (color.x<0 || color.y<0 || color.z<0 || color.x>1 || color.y>1 || color.z>1) throw std::runtime_error("Invalid pickup color");
            try {
                ReadGroundSettings(item, definition);
                if (item.contains("reloadMotion")) {
                    const auto& data=item.at("reloadMotion");
                    definition.reloadMotion=ReadReloadMotion(data);
                    if (definition.shotEffects)
                        definition.reloadMotion->gripReferenceScale=Number(
                            data.value("gripReferenceScale",json(definition.shotEffects->modelScale)),
                            WeaponShotEffects::kMinModelScale,WeaponShotEffects::kMaxModelScale);
                }
                if (const auto error=ValidateWeaponReloadMotion(definition); !error.empty()) throw std::runtime_error(error);
            } catch (const std::exception& error) {
                throw std::runtime_error(definition.id + ": " + error.what());
            }
            loaded.definitions_.push_back(std::move(definition));
        }
        loaded.initialWeaponId_ = source.value("initialWeapon",std::string("pistol"));
        if (!loaded.initialWeaponId_.empty() && !loaded.Find(loaded.initialWeaponId_)) throw std::runtime_error("Unknown initial weapon");
        loaded.armProfileId_=source.value("armProfile",std::string{});
        if (!loaded.armProfileId_.empty() && !ValidArmProfileId(loaded.armProfileId_))
            throw std::runtime_error("Invalid arm profile ID: "+loaded.armProfileId_);
        if (level.contains("weaponRandom")) {
            const auto& settings = level.at("weaponRandom");
            loaded.settings_.useFixedSeed = settings.value("useFixedSeed",false);
            if (settings.contains("seed")) {
                const auto& seed = settings.at("seed");
                if (!seed.is_number_integer() || seed.get<double>()<0 || seed.get<double>()>4294967295.0)
                    throw std::runtime_error("Invalid weapon seed");
                loaded.settings_.seed = seed.get<uint32_t>();
            }
        }
        if (settingsOverride) loaded.settings_ = *settingsOverride;
        loaded.actualSeed_ = loaded.settings_.useFixedSeed ? loaded.settings_.seed : std::random_device{}();
        std::mt19937 random(loaded.actualSeed_);
        ids.clear();
        if (level.contains("weaponSpawnPoints")) {
            if (!level.at("weaponSpawnPoints").is_array()) throw std::runtime_error("weaponSpawnPoints must be an array");
            for (const auto& item : level.at("weaponSpawnPoints")) {
                WeaponSpawnPoint point;
                point.id = item.at("id").get<std::string>();
                if (point.id.empty() || !ids.insert(point.id).second) throw std::runtime_error("Empty/duplicate weapon point: " + point.id);
                point.position = Vector(item.at("position"));
                if (item.contains("rotation")) point.rotation = Vector(item.at("rotation"));
                try {
                    if (item.contains("filter")) point.filter = Filter(item.at("filter"));
                    std::vector<WeaponPoolEntry> sourcePool;
                    if (item.contains("weaponPool")) {
                        const auto& pool = item.at("weaponPool");
                        if (!pool.is_array() || pool.empty()) throw std::runtime_error("Empty/invalid weapon pool");
                        // 従来の候補順・省略時weight=1を保ち、既存の固定Seed抽選を変えない。
                        for (const auto& candidate : pool) {
                            WeaponPoolEntry entry;
                            entry.id = candidate.is_string() ? candidate.get<std::string>() : candidate.at("id").get<std::string>();
                            if (!loaded.Find(entry.id)) throw std::runtime_error("Unknown pool weapon: " + entry.id);
                            if (!candidate.is_string()) entry.weight = Weight(candidate.value("weight",json(1)));
                            sourcePool.push_back(std::move(entry));
                        }
                    } else {
                        for (const auto& weapon : loaded.definitions_)
                            sourcePool.push_back({weapon.id,weapon.spawnWeight});
                    }
                    // 条件の判定を抽選より先に行い、除外された武器の重みを確率に含めない。
                    for (const auto& entry : sourcePool)
                        if (point.filter.Matches(*loaded.Find(entry.id))) point.weaponPool.push_back(entry);
                } catch (const std::exception& exception) {
                    throw std::runtime_error("Weapon spawn " + point.id + ": " + exception.what());
                }
                std::vector<double> weights;
                double total = 0;
                for (const auto& entry : point.weaponPool) {
                    weights.push_back(entry.weight);
                    total += entry.weight;
                }
                if (total<=0 || !std::isfinite(total))
                    throw std::runtime_error("Weapon spawn " + point.id + ": no positive-weight candidates match filter");
                const size_t selected = std::discrete_distribution<size_t>(weights.begin(),weights.end())(random);
                loaded.pickups_.push_back({point.id,point.weaponPool[selected].id,point.position,point.rotation,
                    true,false,std::nullopt,std::nullopt});
                loaded.points_.push_back(std::move(point));
            }
        }
        *this = std::move(loaded); // atomic commit; invalid data retains the previous valid state
        return true;
    } catch (const std::exception& exception) {
        error_ = exception.what();
        return false;
    }
}

bool WeaponSystem::ReloadForEditor(const std::string& definitionsPath, const std::string& levelPath) {
    WeaponSystem loaded;
    if (!loaded.Load(definitionsPath, levelPath, WeaponRandomSettings{true, actualSeed_})) {
        error_ = loaded.Error(); return false;
    }
    if (loaded.points_.size() != points_.size()) {
        error_ = "Stage changed; restart the stage before saving weapons"; return false;
    }
    for (size_t i=0; i<points_.size(); ++i) {
        if (loaded.points_[i].id != points_[i].id || !loaded.Find(pickups_[i].weaponId)) {
            error_ = "Cannot remove an active pickup weapon or change stage points; restart with updated stage references first";
            return false;
        }
    }
    for (const auto& pickup:pickups_) if (!loaded.Find(pickup.weaponId)) {
        error_="Cannot remove a weapon while its pickup remains in this stage"; return false;
    }
    loaded.pickups_ = pickups_;
    loaded.nextDropId_=nextDropId_;
    loaded.settings_ = settings_;
    loaded.actualSeed_ = actualSeed_;
    *this = std::move(loaded);
    return true;
}
