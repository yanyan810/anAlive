#pragma once
#include "Object3d.h"
#include "ModelManager.h"
#include "EnemyDefinition.h"
#include "PlayerVisualSettings.h"
#include "Raycast.h"

// Presentation only. Replace this binding with the final player asset later.
class StartPlayerVisual {
public:
    void Initialize(yanEngine::Object3dCommon* common,yanEngine::DirectXCommon* dx,yanEngine::Camera* camera,const EnemyDefinition* normal,float eyeHeight) {
        object_.Initialize(common,dx); object_.SetCamera(camera);
        yanEngine::Model* model=nullptr;
        if (normal && normal->partAsset) {
            const auto& asset=*normal->partAsset;
            const auto key="StartPlayerVisual/"+asset.path;
            model=yanEngine::ModelManager::GetInstance()->FindModel(key);
            if (!model) {
                yanEngine::Model::ModelData data; data.materials.push_back({asset.texture}); yanEngine::Model::MeshData mesh;
                for (const auto& part:asset.defaults) if (part.geometry)
                    for (const auto& triangle:part.geometry->triangles) for (const auto& v:triangle) {
                        mesh.vertices.push_back({{v.position.x,v.position.y,v.position.z,1},v.uv,v.normal});
                        data.indices.push_back(static_cast<uint32_t>(data.indices.size()));
                    }
                mesh.indexCount=static_cast<uint32_t>(data.indices.size());
                data.meshes.push_back(std::move(mesh)); data.rootNode.meshIndices.push_back(0);
                model=yanEngine::ModelManager::GetInstance()->CreatePrimitiveModel(key,data);
            }
        }
        if (model) object_.SetModel(model); else object_.SetModel("enemy/boss/boss.gltf");
        yanEngine::AABB bounds{};
        if (object_.GetModel()->GetLocalAABB(bounds)) {
            scale_=(eyeHeight+.18f)/std::max(.01f,bounds.max.y-bounds.min.y);
            offset_=-bounds.min.y*scale_;
        }
        object_.SetScale({scale_,scale_,scale_}); object_.StopAnimation();
        object_.SetEnableLighting(2); object_.SetDirection({.3f,-1,.5f}); object_.SetIntensity(1);
        object_.SetPointLightIntensity(0); object_.SetSpotLightIntensity(0);
    }
    // Native forward belongs to the model binding. When the final asset replaces
    // Normal, change its binding/native axis here; editor and game use this API.
    static yanEngine::Vector3 LocalForward() { return {-1,0,0}; }
    static yanEngine::Vector3 Forward(float playerYaw,const PlayerVisualSettings& settings) {
        const auto r=yanEngine::Matrix4x4::RotateXYZ(0,settings.WorldYaw(playerYaw),0);
        const auto f=LocalForward();
        return {f.x*r.m[0][0]+f.z*r.m[2][0],0,f.x*r.m[0][2]+f.z*r.m[2][2]};
    }
    void Update(const yanEngine::Transform& player,const PlayerVisualSettings& settings={}) {
        object_.SetTranslate(player.translate+yanEngine::Vector3{0,offset_,0});
        object_.SetRotate({0,settings.WorldYaw(player.rotate.y),0}); object_.Update(0);
    }
    const yanEngine::Vector3& Rotation() const { return object_.GetRotate(); }
    // Rotate the same model around its center and lift the rotated bounds onto
    // the floor. Shared by collapse/reanimation; no model replacement occurs.
    void UpdatePose(const yanEngine::Vector3& foot,const yanEngine::Vector3& rotation,const yanEngine::Vector4& color) {
        yanEngine::AABB bounds{};
        object_.GetModel()->GetLocalAABB(bounds);
        const auto center=(bounds.min+bounds.max)*.5f;
        // Lean in model space, then turn to the player's heading. Engine XYZ
        // Euler order alone would tilt around a world axis for some headings.
        const auto rigid=yanEngine::Matrix4x4::Multiply(yanEngine::Matrix4x4::RotateXYZ(rotation.x,0,rotation.z),yanEngine::Matrix4x4::RotateXYZ(0,rotation.y,0));
        const float yaw=std::asin(std::clamp(-rigid.m[0][2],-1.0f,1.0f));
        yanEngine::Vector3 angles{0,yaw,0};
        if (std::abs(std::cos(yaw))>1e-5f) {
            angles.x=std::atan2(rigid.m[1][2],rigid.m[2][2]);
            angles.z=std::atan2(rigid.m[0][1],rigid.m[0][0]);
        } else angles.z=std::atan2(-rigid.m[1][0],rigid.m[1][1]);
        const auto matrix=yanEngine::Matrix4x4::MakeAffineMatrix({scale_,scale_,scale_},angles,{});
        const auto rotated=yanEngine::TransformAABB(bounds,matrix);
        const yanEngine::Vector3 rotatedCenter{
            center.x*matrix.m[0][0]+center.y*matrix.m[1][0]+center.z*matrix.m[2][0],
            center.x*matrix.m[0][1]+center.y*matrix.m[1][1]+center.z*matrix.m[2][1],
            center.x*matrix.m[0][2]+center.y*matrix.m[1][2]+center.z*matrix.m[2][2]};
        object_.SetTranslate(foot+yanEngine::Vector3{-rotatedCenter.x,-rotated.min.y,-rotatedCenter.z});
        object_.SetRotate(angles); object_.SetMaterialColor(color); object_.Update(0);
    }
    void Draw() { object_.Draw(); }
private:
    yanEngine::Object3d object_;
    float scale_=1,offset_=0;
};
