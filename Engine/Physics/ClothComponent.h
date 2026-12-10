#pragma once
#include "ClothSolver.h"
#include "Model.h"
#include <string>

namespace yanEngine {

// One component per character instance. Profiles use exact bone names; the Model is read-only.
class ClothComponent {
public:
    struct Chain { std::vector<int> joints; std::vector<size_t> particles; Vector3 tipLocal{}; };
    struct Group { std::string name; ClothSolver solver; std::vector<Chain> chains; };
    struct ColliderBinding {
        std::string name;
        int start=-1,end=-1;
        Vector3 startOffset{},endOffset{};
        float modelRadius=1;
        PhysicsCollider collider;
    };
    bool Load(const std::string& profile,const Model::Skeleton& bindSkeleton);
    void Update(Model::Skeleton& animatedPose,const Matrix4x4& world,float dt);
    void Reset();
    void DrawImGui(const Matrix4x4& viewProjection,const Vector2& lo,const Vector2& hi);
    bool IsEnabled() const { return enabled_; }
    void SetEnabled(bool value) { enabled_ = value; }
    const std::vector<Group>& GetGroups() const { return groups_; }
    const std::vector<ColliderBinding>& GetColliders() const { return colliders_; }
    const std::string& GetError() const { return error_; }
#if defined(_DEBUG) || defined(DEVELOPMENT_BUILD)
    std::vector<Group>& EditGroupsForDiagnostics() { return groups_; }
    std::vector<ColliderBinding>& EditCollidersForDiagnostics() { return colliders_; }
    bool& EditShowCollidersForDiagnostics() { return showColliders_; }
    bool& EditShowParticlesForDiagnostics() { return showParticles_; }
    bool& EditShowConstraintsForDiagnostics() { return showConstraints_; }
    bool& EditShowCollisionSamplesForDiagnostics() { return showCollisionSamples_; }
#endif
private:
    bool enabled_=true, showColliders_=true, showParticles_=false, showConstraints_=false, showCollisionSamples_=false;
    std::vector<Group> groups_;
    std::vector<ColliderBinding> colliders_;
    std::string error_;
    bool resetPending_=true;
};

} // namespace yanEngine
