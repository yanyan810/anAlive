#include "FirstPersonArmModel.h"
#include "EnemyAsset.h"
#include "ModelManager.h"
#include <fstream>
#include <functional>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>

namespace {
using Json=nlohmann::json;
constexpr auto kCatalogPath="resources/Data/player_view_rigs.json";
constexpr const char* kSides[]{"right","left"};
constexpr auto kUnmapped=std::numeric_limits<uint32_t>::max();

Json ReadSettings(const std::string& path) {
    std::ifstream file(EnemyUtf8Path(path));
    if (!file) throw std::runtime_error("Missing player view rig settings: "+path);
    return Json::parse(file);
}

YanEngine::Vector3 ReadVector(const Json& object,const char* field) {
    const auto& value=object.at(field);
    if (!value.is_array() || value.size()!=3) throw std::runtime_error(std::string("Invalid rig vector: ")+field);
    const YanEngine::Vector3 vector{value.at(0).get<float>(),value.at(1).get<float>(),value.at(2).get<float>()};
    if (!std::isfinite(StageLength(vector))) throw std::runtime_error(std::string("Invalid rig vector: ")+field);
    return vector;
}

YanEngine::Vector3 Translation(const YanEngine::Matrix4x4& matrix) { return {matrix.m[3][0],matrix.m[3][1],matrix.m[3][2]}; }

YanEngine::Matrix4x4 RotationOnly(const YanEngine::Matrix4x4& transform) {
    auto matrix = transform;
    matrix.m[3][0]=matrix.m[3][1]=matrix.m[3][2]=0;
    return matrix;
}

YanEngine::Matrix4x4 ArmBasis(const YanEngine::Vector3& forward,const YanEngine::Vector3& side) {
    const auto z=YanEngine::Matrix4x4::Normalize(forward);
    const auto x=YanEngine::Matrix4x4::Normalize(side-z*StageDot(side,z));
    const auto y=YanEngine::Matrix4x4::Cross(z,x);
    auto matrix=YanEngine::Matrix4x4::MakeIdentity4x4();
    const YanEngine::Vector3 axes[]{x,y,z};
    for (size_t row=0;row<3;++row) {
        matrix.m[row][0]=axes[row].x; matrix.m[row][1]=axes[row].y; matrix.m[row][2]=axes[row].z;
    }
    return matrix;
}

YanEngine::Vector3 BasisAxis(const YanEngine::Matrix4x4& matrix,size_t row) {
    return {matrix.m[row][0],matrix.m[row][1],matrix.m[row][2]};
}

YanEngine::Matrix4x4 FitWristRotation(const YanEngine::Matrix4x4& wrist,const YanEngine::Matrix4x4& forearm,
    float bendLimitDegrees,float rollInfluence) {
    if (bendLimitDegrees==180 && rollInfluence==1) return RotationOnly(wrist);
    const auto forearmForward=BasisAxis(forearm,2);
    auto forward=BasisAxis(wrist,2);
    const float limit=bendLimitDegrees*(std::numbers::pi_v<float>/180);
    const float alignment=StageDot(forward,forearmForward);
    if (alignment<std::cos(limit)) {
        auto bend=forward-forearmForward*alignment;
        if (StageLength(bend)<1e-5f) bend=BasisAxis(forearm,1);
        forward=forearmForward*std::cos(limit)+YanEngine::Matrix4x4::Normalize(bend)*std::sin(limit);
    }
    const auto forearmSide=BasisAxis(forearm,0);
    auto side=forearmSide*(1-rollInfluence)+BasisAxis(wrist,0)*rollInfluence;
    if (StageLength(YanEngine::Matrix4x4::Cross(forward,side))<1e-4f)
        side=std::abs(StageDot(forward,forearmSide))<.9f ? forearmSide : BasisAxis(forearm,1);
    return ArmBasis(forward,side);
}

// Keep arms by skin influence, since the face, torso and sleeves need not have
// separate materials. Remapping vertices preserves the source weights and UVs.
YanEngine::Model::ModelData SelectArmSurface(YanEngine::Model::ModelData source,const Json& profile) {
    if (!source.hasSkinning || source.meshes.empty()) throw std::runtime_error("Player source model has no skinned mesh");
    const std::string clavicles[]{profile.at("right").at("clavicle"),profile.at("left").at("clavicle")};
    const auto materials=profile.at("materials").get<std::vector<std::string>>();
    const float minimum=profile.value("minimumArmWeight",.999f);
    if (!(minimum>.5f && minimum<=1)) throw std::runtime_error("minimumArmWeight must be greater than 0.5 and at most 1");
    std::unordered_map<std::string,size_t> armBones;
    const auto collect=[&](auto&& self,const YanEngine::Model::Node& node,const std::optional<size_t>& inheritedArm) -> void {
        auto arm = inheritedArm;
        for (size_t side=0;side<2;++side) if (node.name==clavicles[side]) arm=side;
        if (arm) armBones.emplace(node.name,*arm);
        for (const auto& child:node.children) self(self,child,arm);
    };
    collect(collect,source.rootNode,std::nullopt);

    const auto& last=source.meshes.back();
    const size_t vertexCount=static_cast<size_t>(last.startVertex)+last.vertices.size();
    std::vector<std::array<float,2>> armWeights(vertexCount);
    for (const auto& [name,data]:source.skinClusterData) {
        if (const auto it=armBones.find(name);it!=armBones.end()) {
            for (const auto& weight:data.vertexWeights) armWeights.at(weight.vertexIndex)[it->second]+=weight.weight;
        }
    }
    YanEngine::Model::ModelData result;
    result.hasSkinning=true;
    result.materials=std::move(source.materials);
    std::vector<uint32_t> remap(vertexCount,kUnmapped);
    uint32_t nextVertex=0;
    std::array<size_t,2> faces{};
    for (const auto& old:source.meshes) {
        if (!old.skinned || (!materials.empty() && std::find(materials.begin(),materials.end(),old.name)==materials.end())) continue;
        YanEngine::Model::MeshData mesh;
        mesh.name=old.name;
        mesh.materialIndex=old.materialIndex;
        mesh.skinned=true;
        mesh.startVertex=nextVertex;
        mesh.startIndex=static_cast<uint32_t>(result.indices.size());
        for (uint32_t i=0;i+2<old.indexCount;i+=3) {
            const uint32_t vertices[]{source.indices.at(old.startIndex+i),source.indices.at(old.startIndex+i+1),
                source.indices.at(old.startIndex+i+2)};
            const auto belongsTo=[&](size_t side) {
                return std::all_of(std::begin(vertices),std::end(vertices),[&](uint32_t index) {
                    return armWeights.at(old.startVertex+index)[side]>=minimum;
                });
            };
            const bool right=belongsTo(0);
            if (!right && !belongsTo(1)) continue;
            ++faces[right ? 0 : 1];
            for (const auto index:vertices) {
                auto& vertex=remap[old.startVertex+index];
                if (vertex==kUnmapped) {
                    vertex=nextVertex++;
                    mesh.vertices.push_back(old.vertices.at(index));
                }
                result.indices.push_back(vertex-mesh.startVertex);
            }
        }
        mesh.indexCount=static_cast<uint32_t>(result.indices.size())-mesh.startIndex;
        if (mesh.indexCount) result.meshes.push_back(std::move(mesh));
    }
    if (!faces[0] || !faces[1]) throw std::runtime_error("Player rig must retain triangles from both arms");
    for (auto& [name,joint]:source.skinClusterData) {
        auto& weights=joint.vertexWeights;
        std::erase_if(weights,[&](const auto& weight) { return remap.at(weight.vertexIndex)==kUnmapped; });
        if (weights.empty()) continue;
        for (auto& weight:weights) weight.vertexIndex=remap[weight.vertexIndex];
        result.skinClusterData.emplace(name,std::move(joint));
    }

    // Preserve the PMX hierarchy for twist bones, cuffs, and fingers. The
    // renderer draws only the compact view mesh; the shared model is untouched.
    result.rootNode=std::move(source.rootNode);
    const auto clearMeshes=[](auto&& self,YanEngine::Model::Node& node) -> void {
        node.meshIndices.clear();
        for (auto& child:node.children) self(self,child);
    };
    clearMeshes(clearMeshes,result.rootNode);
    for (uint32_t i=0;i<result.meshes.size();++i) result.rootNode.meshIndices.push_back(i);
    return result;
}

bool DescendsFrom(const YanEngine::Model::Skeleton& skeleton,int32_t child,int32_t ancestor) {
    for (auto parent=skeleton.joints.at(child).parent;parent;parent=skeleton.joints.at(*parent).parent)
        if (*parent==ancestor) return true;
    return false;
}

// Reuse the Normal humanoid's arm triangles. Only the first-person copy gains
// a skeleton, with fixed shoulder/upper-arm links and two blended joints.
YanEngine::Model::ModelData RigArmParts(const std::string& path,const Json& profile) {
    using YanEngine::Model;
    using YanEngine::Matrix4x4;
    const auto asset=EnemyAsset::Load(EnemyUtf8Path(path));
    Model::ModelData result;
    result.hasSkinning=true;
    result.rootNode.name="ViewArms";
    result.materials.push_back({asset->texture});
    for (const auto* side:kSides) {
        const auto& spec=profile.at(side);
        const std::string partName=spec.at("part");
        const auto part=std::ranges::find(asset->defaults,partName,&EnemyPart::name);
        if (part==asset->defaults.end() || part->role!=EnemyPartRole::Arm || !part->geometry)
            throw std::runtime_error("Missing arm surface: "+partName);
        const char* names[]{"clavicle","upperArm","forearm","wrist"};
        std::array<YanEngine::Vector3,4> bind{};
        std::array<Model::JointWeightData*,4> weights{};
        Model::Node* parent=&result.rootNode;
        for (size_t i=0;i<bind.size();++i) {
            bind[i]=ReadVector(spec.at("bindPositions"),names[i]);
            auto& node=parent->children.emplace_back();
            node.name=spec.at(names[i]);
            node.transform.translate=i ? bind[i]-bind[i-1] : bind[i];
            node.localMatrix=Matrix4x4::Translation(node.transform.translate);
            const auto [entry,inserted]=result.skinClusterData.try_emplace(node.name);
            if (!inserted) throw std::runtime_error("Duplicate view rig joint: "+node.name);
            weights[i]=&entry->second;
            weights[i]->inverseBindPoseMatrix=Matrix4x4::Translation(bind[i]*-1);
            parent=&node;
        }
        const auto axis=Matrix4x4::Normalize(bind[3]-bind[1]);
        const float elbow=StageDot(bind[2]-bind[1],axis);
        const float wrist=StageDot(bind[3]-bind[1],axis);
        const float elbowWidth=spec.at("elbowBlendWidth"), wristWidth=spec.at("wristBlendWidth");
        if (!(elbowWidth>0 && wristWidth>0 && elbow>elbowWidth && wrist-elbow>elbowWidth+wristWidth))
            throw std::runtime_error("Invalid view arm joint blend ranges");
        const auto blend=[](float position,float joint,float width) {
            const float t=std::clamp((position-joint+width)/(2*width),0.f,1.f);
            return t*t*(3-2*t);
        };
        auto& mesh=result.meshes.emplace_back();
        mesh.name=partName;
        mesh.skinned=true;
        mesh.startIndex=mesh.startVertex=static_cast<uint32_t>(result.indices.size());
        for (const auto& triangle:part->geometry->triangles) for (const auto& v:triangle) {
            const auto vertex=static_cast<uint32_t>(mesh.vertices.size());
            mesh.vertices.push_back({{v.position.x,v.position.y,v.position.z,1},v.uv,v.normal});
            result.indices.push_back(vertex);
            const float along=StageDot(v.position-bind[1],axis);
            const float forearm=blend(along,elbow,elbowWidth);
            const float hand=blend(along,wrist,wristWidth);
            const float influence[]{0,1-forearm,forearm-hand,hand};
            for (size_t i=1;i<weights.size();++i)
                if (influence[i]>0) weights[i]->vertexWeights.push_back({influence[i],mesh.startVertex+vertex});
        }
        mesh.indexCount=static_cast<uint32_t>(mesh.vertices.size());
        result.rootNode.meshIndices.push_back(static_cast<uint32_t>(result.meshes.size()-1));
    }
    return result;
}
}

std::span<const WeaponArmProfile> FirstPersonArmModel::Profiles() {
    static const auto profiles=[] {
        std::vector<WeaponArmProfile> result;
        try {
            const auto catalog=ReadSettings(kCatalogPath);
            for (const auto& entry:catalog.at("profiles")) {
                try {
                    WeaponArmProfile profile;
                    profile.id=entry.at("id");
                    profile.displayName=entry.at("displayName");
                    profile.fittingKey=entry.value("fittingKey",profile.id);
                    profile.path=entry.at("path");
                    const auto config=ReadSettings(profile.path);
                    profile.hasFingers=std::any_of(std::begin(kSides),std::end(kSides),[&](const char* side) {
                        return !config.at(side).value("fingers",Json::array()).empty();
                    });
                    if (profile.id.empty() || profile.displayName.empty() ||
                        std::ranges::find(result,profile.id,&WeaponArmProfile::id)!=result.end())
                        throw std::runtime_error("Missing or duplicate view rig identity");
                    result.push_back(std::move(profile));
                } catch (const std::exception& error) {
                    OutputDebugStringA((std::string("Player view rig profile: ")+error.what()+"\n").c_str());
                }
            }
            const auto defaultId=catalog.at("defaultProfile").get<std::string>();
            const auto first=std::ranges::find(result,defaultId,&WeaponArmProfile::id);
            if (first!=result.end()) std::rotate(result.begin(),first,first+1);
        } catch (const std::exception& error) {
            OutputDebugStringA((std::string("Player view rig catalog: ")+error.what()+"\n").c_str());
        }
        return result;
    }();
    return profiles;
}

FirstPersonArmModel FirstPersonArmModel::Load(const WeaponArmProfile& entry) {
    const auto profile=ReadSettings(entry.path);
    FirstPersonArmModel result;
    result.sourcePath=profile.at("model").get<std::string>();
    result.metersPerUnit=profile.at("metersPerUnit").get<float>();
    result.lightingMode=profile.value("lightingMode",1);
    result.wristBendLimitDegrees=profile.value("wristBendLimitDegrees",180.f);
    result.wristRollInfluence=profile.value("wristRollInfluence",1.f);
    if (!(result.metersPerUnit>0 && result.metersPerUnit<=10)) throw std::runtime_error("Invalid player model scale");
    if (!(result.wristBendLimitDegrees>0 && result.wristBendLimitDegrees<=180 &&
        result.wristRollInfluence>=0 && result.wristRollInfluence<=1))
        throw std::runtime_error("Invalid player wrist limits");
    auto& manager=*YanEngine::ModelManager::GetInstance();
    const auto key="FirstPersonArmSurface/"+std::to_string(std::hash<std::string>{}(profile.dump()));
    result.model=manager.FindModel(key);
    if (!result.model) {
        if (profile.value("source",std::string("skinned"))=="armParts") {
            result.model=manager.CreatePrimitiveModel(key,RigArmParts(result.sourcePath,profile));
        } else {
            const auto slash=result.sourcePath.find_last_of("/\\");
            if (slash==std::string::npos) throw std::runtime_error("Player model must specify a resource path");
            auto source=YanEngine::Model::ReadSourceData(result.sourcePath.substr(0,slash),result.sourcePath.substr(slash+1));
            result.model=manager.CreatePrimitiveModel(key,SelectArmSurface(std::move(source),profile));
        }
    }
    const auto& skeleton=result.model->GetSkeleton();
    result.bodyRotation=ReloadTransform({{},ReadVector(profile,"bodyRotationDegrees")}).Matrix();
    const auto find=[&](const std::string& name) {
        const auto it=skeleton.jointMap.find(name);
        if (it==skeleton.jointMap.end()) throw std::runtime_error("Missing player rig bone: "+name);
        return it->second;
    };
    const auto bind=[&](int32_t index) -> const YanEngine::Matrix4x4& { return skeleton.joints.at(index).skeletonSpaceMatrix; };
    for (size_t side=0;side<2;++side) {
        auto& arm=result.arms[side];
        const auto& data=profile.at(kSides[side]);
        arm.clavicle=find(data.at("clavicle"));
        arm.upperArm=find(data.at("upperArm"));
        arm.forearm=find(data.at("forearm"));
        arm.wrist=find(data.at("wrist"));
        if (!DescendsFrom(skeleton,arm.upperArm,arm.clavicle) || !DescendsFrom(skeleton,arm.forearm,arm.upperArm) ||
            !DescendsFrom(skeleton,arm.wrist,arm.forearm))
            throw std::runtime_error("Player rig joints must form a clavicle-to-hand chain");
        arm.shoulderPosition=ReadVector(data,"shoulderPosition");
        const auto upper=Translation(bind(arm.upperArm)), lower=Translation(bind(arm.forearm)), wrist=Translation(bind(arm.wrist));
        result.bindShoulderCenter+=upper*.5f;
        arm.upperLength=StageLength(lower-upper)*result.metersPerUnit;
        arm.lowerLength=StageLength(wrist-lower)*result.metersPerUnit;
        if (!(arm.upperLength>.02f && arm.upperLength<1 && arm.lowerLength>.02f && arm.lowerLength<1))
            throw std::runtime_error("Player arm lengths are outside the view rig limits");
        arm.clavicleRotation=RotationOnly(bind(arm.clavicle))*result.bodyRotation;
        arm.clavicleToShoulder=StagePoint(StagePoint(upper,YanEngine::Matrix4x4::Inverse(bind(arm.clavicle))),arm.clavicleRotation);
        const auto armSide=ReadVector(data,"armSideAxis");
        const auto correction=[&](int32_t joint,const YanEngine::Vector3& forward,const YanEngine::Vector3& sideAxis) {
            if (StageLength(YanEngine::Matrix4x4::Cross(forward,sideAxis))<.0001f)
                throw std::runtime_error("Player rig orientation axes must be independent");
            return RotationOnly(bind(joint))*YanEngine::Matrix4x4::Inverse(ArmBasis(forward,sideAxis));
        };
        arm.upperCorrection=correction(arm.upperArm,lower-upper,armSide);
        arm.lowerCorrection=correction(arm.forearm,wrist-lower,armSide);
        YanEngine::Vector3 handForward;
        if (data.contains("handForwardBone")) {
            const auto forwardBone=find(data.at("handForwardBone"));
            if (!DescendsFrom(skeleton,forwardBone,arm.wrist)) throw std::runtime_error("Hand forward bone must descend from the wrist");
            handForward=Translation(bind(forwardBone))-wrist;
        } else handForward=ReadVector(data,"handForwardAxis");
        arm.wristCorrection=correction(arm.wrist,handForward,ReadVector(data,"handSideAxis"));
        for (const auto& finger:data.value("fingers",Json::array())) {
            const auto rawAxis=ReadVector(finger,"axis");
            const auto bones=finger.at("bones").get<std::vector<std::string>>();
            const auto degrees=finger.at("closedDegrees").get<std::vector<float>>();
            if (bones.size()!=degrees.size() || StageLength(rawAxis)<.0001f) throw std::runtime_error("Invalid player finger mapping");
            const auto axis=YanEngine::Matrix4x4::Normalize(rawAxis);
            int32_t parent=arm.wrist;
            for (size_t joint=0;joint<bones.size();++joint) {
                const auto index=find(bones[joint]);
                if (!DescendsFrom(skeleton,index,parent) || !std::isfinite(degrees[joint]) || std::abs(degrees[joint])>120)
                    throw std::runtime_error("Invalid player finger chain or bend angle");
                parent=index;
                arm.fingers.push_back({index,axis,degrees[joint]*(std::numbers::pi_v<float>/180)});
            }
        }
    }
    return result;
}

void FirstPersonArmModel::ApplyPose(YanEngine::Model::Skeleton& skeleton,const std::array<ArmIKPose,2>& poses,
    const std::array<YanEngine::Matrix4x4,2>& wrists,const std::array<float,2>& curls,float armScale) const {
    const float unitsPerMeter=1/(metersPerUnit*armScale);
    const auto shoulderCenter=(poses[0].shoulder+poses[1].shoulder)*(.5f*unitsPerMeter);
    // A sleeve can retain a small torso influence at the seam. Keep the
    // undisplayed body in view-model space so that influence stays near the arm.
    const auto body=YanEngine::Matrix4x4::Translation(bindShoulderCenter*-1)*bodyRotation*YanEngine::Matrix4x4::Translation(shoulderCenter);
    std::array<YanEngine::Matrix4x4,2> forearmBases, wristBases;
    for (size_t side=0;side<2;++side) {
        const auto& pose=poses[side];
        const auto axis=YanEngine::Matrix4x4::Normalize(pose.wrist-pose.elbow);
        const auto& wrist=wrists[side].m;
        const YanEngine::Vector3 handSide{wrist[0][0],wrist[0][1],wrist[0][2]};
        const auto tangent=YanEngine::Matrix4x4::Cross(axis,pose.planeNormal);
        // Share a bounded part of the hand's roll with the forearm. The sine
        // projection stays continuous even when the requested wrist rolls past 180 degrees.
        const float roll=.55f*StageDot(tangent,handSide);
        forearmBases[side]=ArmBasis(axis,pose.planeNormal*std::cos(roll)+tangent*std::sin(roll));
        wristBases[side]=FitWristRotation(wrists[side],forearmBases[side],wristBendLimitDegrees,wristRollInfluence);
        for (const auto& finger:arms[side].fingers) {
            const float half=finger.radians*std::clamp(curls[side],0.f,1.f)*.5f;
            const auto axis=finger.axis*std::sin(half);
            const YanEngine::Quaternion bend{axis.x,axis.y,axis.z,std::cos(half)};
            auto& local=skeleton.joints[finger.index].localMatrix;
            local=YanEngine::MakeRotateMatrixFromQuaternion_Row(bend)*local;
        }
    }
    // Animator restores the bind locals each frame. Compose untouched
    // descendants from the solved parent matrices to move every helper joint.
    for (auto& joint:skeleton.joints) {
        if (joint.parent) joint.skeletonSpaceMatrix=joint.localMatrix*skeleton.joints[*joint.parent].skeletonSpaceMatrix;
        else joint.skeletonSpaceMatrix=joint.localMatrix*body;
        for (size_t side=0;side<2;++side) {
            const auto& arm=arms[side];
            const auto& p=poses[side];
            if (joint.index==arm.clavicle)
                joint.skeletonSpaceMatrix=arm.clavicleRotation*YanEngine::Matrix4x4::Translation(p.shoulder*unitsPerMeter-arm.clavicleToShoulder);
            else if (joint.index==arm.upperArm)
                joint.skeletonSpaceMatrix=arm.upperCorrection*ArmBasis(p.elbow-p.shoulder,p.planeNormal)*YanEngine::Matrix4x4::Translation(p.shoulder*unitsPerMeter);
            else if (joint.index==arm.forearm)
                joint.skeletonSpaceMatrix=arm.lowerCorrection*forearmBases[side]*YanEngine::Matrix4x4::Translation(p.elbow*unitsPerMeter);
            else if (joint.index==arm.wrist)
                joint.skeletonSpaceMatrix=arm.wristCorrection*wristBases[side]*YanEngine::Matrix4x4::Translation(p.wrist*unitsPerMeter);
        }
    }
}
