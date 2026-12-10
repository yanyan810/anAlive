#include "ModelManager.h"
#include "../Utility/AssetCache.h"

namespace YanEngine {

namespace {
std::string ModelPath(const std::string& name) {
    auto path=assetLoading::Path(name);
    if(!path.is_absolute() && (path.begin()==path.end() || *path.begin()!=L"resources")) path=std::filesystem::path(L"resources")/path;
    return assetLoading::Canonical(stringUtility::ConvertString(path.wstring()));
}
}

ModelManager* ModelManager::GetInstance() {
    static ModelManager sInstance;
    return &sInstance;
}

void ModelManager::Finalize() {
    // Join CPU import workers before releasing models and their shared context.
    pending_.clear();
    models_.clear();
    decltype(aliases_){}.swap(aliases_);
    modelCommon_ = {};
}

void ModelManager::Initialize(DirectXCommon* dxCommon) {
    modelCommon_.Initialize(dxCommon);
}

void ModelManager::LoadModel(const std::string& filePath) {
    const auto key=ResolveKey_(filePath);
    if(models_.contains(key)) return;
    const auto path=assetLoading::Path(key);
    std::optional<Model::ModelData> prepared;
    if(auto it=pending_.find(key);it!=pending_.end()) {
        assetLoading::Timer wait("model.preload-join",filePath);
        auto future=std::move(it->second); pending_.erase(it); prepared=future.get();
    }
    auto model=std::make_unique<Model>();
    model->Initialize(&modelCommon_,stringUtility::ConvertString(path.parent_path().wstring()),stringUtility::ConvertString(path.filename().wstring()),std::move(prepared));
    models_.emplace(key,std::move(model));
}

bool ModelManager::PreloadModel(const std::string& filePath) {
    const auto key=ResolveKey_(filePath);
    if(models_.contains(key) || pending_.contains(key)) return true;
    if(pending_.size()>=2) return false; // Bound CPU workers and pending model memory.
    const auto path=assetLoading::Path(key);
    const auto directory=stringUtility::ConvertString(path.parent_path().wstring()),filename=stringUtility::ConvertString(path.filename().wstring());
    auto resident=TextureManager::GetInstance()->GetResidentKeys(); // Snapshot on the render thread; worker never reads the GPU cache.
    try {
        pending_.emplace(key,std::async(std::launch::async,[directory,filename,resident=std::move(resident)]() mutable {
            const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            struct ComScope { HRESULT status; ~ComScope() { if(SUCCEEDED(status)) CoUninitialize(); } } scope{com};
            assetLoading::Timer timer("model.cpu-preload",directory+"/"+filename);
            auto data=Model::ReadSourceData(directory,filename);
            for(const auto& t:data.embeddedTextures) if(resident.insert(t.key).second) {
                auto prepared=TextureManager::PrepareMemory(t.key,t.bytes.data(),t.bytes.size());
                if(prepared.image) data.preparedTextures.push_back(std::move(prepared));
            }
            for(const auto& m:data.materials) {
                if(m.textureFilePath.empty() || resident.contains(m.textureFilePath)) continue;
                // Embedded keys are handled above; external paths are deduplicated by their canonical name.
                if(m.textureFilePath.find("/__emb*")!=std::string::npos) continue;
                const auto canonical=assetLoading::Canonical(m.textureFilePath);
                if(!resident.insert(canonical).second) continue;
                auto prepared=TextureManager::PrepareFile(m.textureFilePath);
                if(prepared.image) data.preparedTextures.push_back(std::move(prepared));
            }
            return data;
        }));
    } catch(const std::exception&) { return false; }

    return true;
}
bool ModelManager::IsModelPrepared(const std::string& filePath) const {
    const auto key=ResolveKey_(filePath);
    if(models_.contains(key)) return true;
    const auto it=pending_.find(key);
    return it!=pending_.end() && it->second.wait_for(std::chrono::seconds(0))==std::future_status::ready;
}
Model* ModelManager::FindModel(const std::string& filePath) {
    // Procedural models_ retain their explicit keys.
    if(auto it=models_.find(filePath);it!=models_.end()) return it->second.get();
    try { const auto it=models_.find(ResolveKey_(filePath)); return it!=models_.end() ? it->second.get() : nullptr; }
    catch(const std::exception&) { return nullptr; }
}

std::string ModelManager::ResolveKey_(const std::string& path) const {
    if(auto it=aliases_.find(path);it!=aliases_.end()) return it->second;
    auto key=ModelPath(path); aliases_.emplace(path,key); return key;
}

Model* ModelManager::CreatePrimitiveModel(const std::string& key, const Model::ModelData& modelData) {

	// すでにあるなら再利用
	if (models_.contains(key)) {
		return models_.at(key).get();
	}

	// 新規作成
	auto model = CreateOwnedPrimitiveModel(modelData);

	Model* result = model.get();
	models_.insert(std::make_pair(key, std::move(model)));
	return result;
}

std::unique_ptr<Model> ModelManager::CreateOwnedPrimitiveModel(const Model::ModelData& modelData) const {
	auto model = std::make_unique<Model>();
	model->InitializeFromModelData(&modelCommon_, modelData);
	return model;
}

} // namespace YanEngine
