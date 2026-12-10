#include "EnemySpawnSystem.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <set>
#include <stdexcept>

bool EnemySpawnSystem::Load(const std::string& path, const EnemyDefinitions& definitions, const nlohmann::json* draft) {
    try {
        nlohmann::json data;
        if (draft) data=*draft;
        else {
            std::ifstream file(path);
            if (!file) throw std::runtime_error("Cannot open " + path);
            file >> data;
        }
        const auto vector = [](const nlohmann::json& value) {
            if (!value.is_array() || value.size() != 3) throw std::runtime_error("Expected a 3-component vector");
            yanEngine::Vector3 result{value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
            if (!std::isfinite(result.x) || !std::isfinite(result.y) || !std::isfinite(result.z))
                throw std::runtime_error("Vector must be finite");
            return result;
        };
        const auto integer = [](const nlohmann::json& value) {
            if (!value.is_number_integer()) throw std::runtime_error("Counts must be integers");
            const double number = value.get<double>();
            if (number < 1 || number > 10000) throw std::runtime_error("Counts must be in [1, 10000]");
            return static_cast<int32_t>(number);
        };
        const auto timing = [](double value) {
            if (!std::isfinite(value) || value < 0 || value > 1000000)
                throw std::runtime_error("出現時間は0～1000000秒で指定してください");
            return value;
        };
        std::vector<EnemySpawnPoint> points;
        std::vector<EnemySpawnTrigger> triggers;
        std::vector<SpawnGroup> groups;
        std::set<std::string> pointIds, triggerIds;
        const auto triggerData = data.value("spawnTriggers", nlohmann::json::array());
        if (!data.at("spawnPoints").is_array() || !triggerData.is_array())
            throw std::runtime_error("spawnPoints and spawnTriggers must be arrays");
        for (const auto& item : data.at("spawnPoints")) {
            EnemySpawnPoint point;
            point.id = item.at("id").get<std::string>();
            if (point.id.empty() || !pointIds.insert(point.id).second) throw std::runtime_error("Empty/duplicate point ID: " + point.id);
            point.position = vector(item.at("position"));
            point.pursueOnSpawn=item.value("pursueOnSpawn",false);
            if (item.contains("rotation")) point.rotation = vector(item.at("rotation"));
            if (item.contains("activation")) {
                const auto activation = item.at("activation").get<std::string>();
                if (activation == "StageStart") point.activation = SpawnActivation::StageStart;
                else if (activation == "OnTrigger") point.activation = SpawnActivation::OnTrigger;
                else if (activation == "Manual") point.activation = SpawnActivation::Manual;
                else throw std::runtime_error("不明な起動方法: " + activation);
                int32_t compositionTotal = 0;
                if (item.contains("enemyComposition")) {
                    const auto& entries = item.at("enemyComposition");
                    if (!entries.is_array() || entries.empty() || entries.size() > 10000 || item.contains("enemy"))
                        throw std::runtime_error("敵の種類別体数は1～10000行で指定し、単一の敵定義と混在させないでください: " + point.id);
                    for (const auto& entry : entries) {
                        EnemySpawnCount row;
                        row.enemyId = entry.at("enemy").get<std::string>();
                        if (!definitions.Find(row.enemyId)) throw std::runtime_error("存在しない敵定義: " + row.enemyId);
                        row.count = integer(entry.at("count"));
                        compositionTotal += row.count;
                        if (compositionTotal > 10000) throw std::runtime_error("種類別体数の合計は10000体以下にしてください: " + point.id);
                        row.endCount = compositionTotal;
                        point.enemyComposition.push_back(std::move(row));
                    }
                } else if (item.contains("enemy")) {
                    point.enemyId = item.at("enemy").get<std::string>();
                    if (!definitions.Find(point.enemyId)) throw std::runtime_error("存在しない敵定義: " + point.enemyId);
                }
                if (point.enemyComposition.empty() && point.enemyId.empty() && !item.contains("enemyPool"))
                    throw std::runtime_error("Enemy spawn requires an enemy, composition or weighted pool: " + point.id);
                point.groupId = item.value("groupId", std::string{});
                if (point.activation == SpawnActivation::OnTrigger && point.groupId.find_first_not_of(" \t\r\n") == std::string::npos)
                    throw std::runtime_error("トリガー起動にはグループIDが必要です: " + point.id);
                point.spawnCount = integer(item.at("spawnCount"));
                if (!point.enemyComposition.empty() && point.spawnCount != compositionTotal)
                    throw std::runtime_error("総出現数と種類別体数の合計が一致しません: " + point.id);
                point.maxAlive = item.contains("maxAlive") ? integer(item.at("maxAlive")) : point.spawnCount;
                point.spawnInterval = timing(item.value("spawnInterval", .5));
                point.initialDelay = timing(item.value("initialDelay", 0.0));
                const auto mode = item.value("mode", std::string("Sequential"));
                if (mode == "Simultaneous") point.mode = SpawnMode::Simultaneous;
                else if (mode != "Sequential") throw std::runtime_error("不明な出現方式: " + mode);
            }
            if (item.contains("enemyPool")) {
                const auto& pool=item.at("enemyPool");
                if (!pool.is_array()) throw std::runtime_error("enemyPool must be an array");
                double total=0;
                for (const auto& entry : pool) {
                    EnemyPoolEntry value{entry.at("id").get<std::string>(),entry.at("weight").get<double>()};
                    if (!definitions.Find(value.id)) throw std::runtime_error("Unknown enemy id: " + value.id);
                    if (!std::isfinite(value.weight) || value.weight<0) throw std::runtime_error("Invalid enemy weight");
                    total+=value.weight; point.enemyPool.push_back(value);
                }
                if (!std::isfinite(total) || total<=0) throw std::runtime_error("enemyPool requires positive total weight");
            }
            points.push_back(std::move(point));
        }
        for (const auto& item : triggerData) {
            EnemySpawnTrigger trigger;
            trigger.id = item.at("id").get<std::string>();
            if (trigger.id.empty() || pointIds.count(trigger.id) || !triggerIds.insert(trigger.id).second) throw std::runtime_error("Empty/duplicate trigger ID: " + trigger.id);
            trigger.position = vector(item.at("position"));
            trigger.size = vector(item.at("size"));
            if (trigger.size.x <= 0 || trigger.size.y <= 0 || trigger.size.z <= 0) throw std::runtime_error("Invalid size: " + trigger.id);
            if (item.contains("groupId")) {
                trigger.groupId = item.at("groupId").get<std::string>();
                const auto condition = item.value("condition", std::string("PlayerEnter"));
                if (condition != "PlayerEnter") throw std::runtime_error("不明な起動条件: " + condition);
                if (trigger.groupId.find_first_not_of(" \t\r\n") == std::string::npos) throw std::runtime_error("トリガーのグループIDが空です");
                for (const auto& point : points)
                    if (point.activation == SpawnActivation::OnTrigger && point.groupId == trigger.groupId)
                        trigger.spawnPointIds.push_back(point.id);
                if (trigger.spawnPointIds.empty()) throw std::runtime_error("対応する敵出現地点がありません: " + trigger.groupId);
                // Ambiguous mixed schemas must not silently discard old shared totals.
                for (const char* field : {"spawnCount", "spawnInterval", "maxAlive", "spawnPointIds", "selection"})
                    if (item.contains(field)) throw std::runtime_error("新旧トリガー設定が混在しています: " + trigger.id);
                trigger.initialDelay = timing(item.value("initialDelay", 0.0));
                trigger.oneShot = item.value("oneShot", true);
                triggers.push_back(std::move(trigger));
                continue;
            }
            trigger.spawnPointIds = item.at("spawnPointIds").get<std::vector<std::string>>();
            if (trigger.spawnPointIds.empty()) throw std::runtime_error("No spawn points: " + trigger.id);
            for (const auto& id : trigger.spawnPointIds)
                if (!pointIds.count(id)) throw std::runtime_error("Unknown spawn point: " + id);
                else if (std::find_if(points.begin(), points.end(), [&](const auto& p) { return p.id == id; })->activation != SpawnActivation::Legacy)
                    throw std::runtime_error("旧トリガーから独立設定の敵出現地点は参照できません: " + id);
            trigger.spawnCount = integer(item.at("spawnCount"));
            trigger.maxAlive = item.contains("maxAlive") ? integer(item.at("maxAlive")) : trigger.spawnCount;
            trigger.spawnInterval = item.value("spawnInterval", 0.0);
            trigger.initialDelay = item.value("initialDelay", 0.0);
            if (!std::isfinite(trigger.spawnInterval) || !std::isfinite(trigger.initialDelay) || trigger.spawnInterval < 0 || trigger.initialDelay < 0)
                throw std::runtime_error("Invalid timing: " + trigger.id);
            const auto selection = item.value("selection", std::string("Random"));
            if (selection == "RoundRobin" || selection == "Sequential") trigger.selection = SpawnPointSelection::RoundRobin;
            else if (selection != "Random") throw std::runtime_error("Unknown selection: " + selection);
            trigger.oneShot = item.value("oneShot", true);
            triggers.push_back(std::move(trigger));
        }
        if (data.contains("spawnGroups")) {
            const auto& groupData = data.at("spawnGroups");
            if (!groupData.is_array()) throw std::runtime_error("spawnGroups must be an array");
            for (const auto& item : groupData) {
                SpawnGroup group;
                group.id = item.value("id", "SpawnGroup_" + std::to_string(groups.size() + 1));
                if (group.id.empty() || pointIds.count(group.id) || !triggerIds.insert(group.id).second)
                    throw std::runtime_error("Empty/duplicate spawn group ID: " + group.id);
                const auto mode = item.value("mode", std::string("Sequential"));
                if (mode == "Simultaneous") group.mode = SpawnMode::Simultaneous;
                else if (mode != "Sequential") throw std::runtime_error("Unknown spawn mode: " + mode);
                group.startTime = item.value("time", 0.0);
                group.interval = item.value("interval", .5);
                if (!std::isfinite(group.startTime) || group.startTime < 0 || !std::isfinite(group.interval) || group.interval < 0)
                    throw std::runtime_error("Invalid group timing: " + group.id);
                const auto& entries = item.at("enemies");
                if (!entries.is_array() || entries.empty() || entries.size() > 10000)
                    throw std::runtime_error("SpawnGroup requires 1 to 10000 enemies: " + group.id);
                for (const auto& entry : entries) {
                    SpawnGroupEnemy member{entry.at("enemy").get<std::string>(), entry.at("spawnPoint").get<std::string>()};
                    if (!definitions.Find(member.enemyId)) throw std::runtime_error("Unknown enemy id: " + member.enemyId);
                    if (!pointIds.count(member.spawnPointId)) throw std::runtime_error("Unknown spawn point: " + member.spawnPointId);
                    group.enemies.push_back(std::move(member));
                }
                if (group.mode == SpawnMode::Sequential && !std::isfinite(group.startTime + group.interval * (group.enemies.size() - 1)))
                    throw std::runtime_error("Group schedule overflow: " + group.id);
                groups.push_back(std::move(group));
            }
        }
        auto nextRandom=random_;
        if (data.contains("enemyRandom")) {
            const auto& config=data.at("enemyRandom");
            if (config.value("useFixedSeed",false)) {
                const auto& seed=config.at("seed");
                if (!seed.is_number_integer() || seed.get<double>()<0 || seed.get<double>()>4294967295.0)
                    throw std::runtime_error("Invalid enemy seed");
                nextRandom.seed(seed.get<uint32_t>());
            }
        }
        random_=nextRandom;
        initialRandom_=nextRandom;
        points_ = std::move(points);
        triggers_ = std::move(triggers);
        groups_ = std::move(groups);
        basePoints_=points_;
        EnemyPlacements placements;
        const auto stageId=data.contains("stage") ? data.at("stage").value("id",std::string{}) : std::string{};
        if (!stageId.empty() && !placements.Load(EnemyPlacements::PathFor(path),definitions,stageId)) {
            SetPlacements(EnemyPlacements{});
            placementWarnings_.push_back("配置データを読み込めないため元のEnemySpawnを使用します: "+placements.error);
        } else SetPlacements(placements);
        error_.clear();
        return true;
    } catch (const std::exception& exception) {
        error_ = exception.what();
        return false;
    }
}
