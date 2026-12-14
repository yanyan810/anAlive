#pragma once
#include "GameApp.h"
#include <cstdint>
#include "ImGuiManager.h"
#include "Object3dCommon.h"
#include "RenderManager.h"
#include "SceneManager.h"
#include "SrvManager.h"
#include "WinApp.h"
#include "scene/Main/GameScene.h"
#include "DirectXTex.h"
#include "ParticleManager.h"
#include <fstream>
#include <numbers>

inline void RunMuzzleLightRuntimeTests(yanEngine::GameApp& app) {
    using Mode = yanEngine::localLighting::Mode;
    const auto check = [](bool ok, const char* message) {
        if (!ok) throw std::runtime_error(message);
    };
    const std::filesystem::path dir = "generated/muzzle-light-tests";
    app.Scenes().Register("MuzzleLightTest", [] {
        auto scene = std::make_unique<GameScene>(false, "stage03");
        scene->SetStartSequenceEnabled(false);
        return scene;
    });
    app.Scenes().Change(app, "MuzzleLightTest");
    auto* game = dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && game->stageLoaded_, "Stage03 failed to initialize");
    for (auto* enemy : game->enemies_) enemy->SetAIPaused(true);
    game->ClearMuzzleSmoke();
    auto* dx = app.Dx();
    auto* cmd = dx->GetCommandList();
    auto* offscreen = app.Render()->GetOffscreen();
    const auto disabledAddress = app.ObjCom()->GetLocalLightAddress();

    UINT64 frequency = 0;
    check(SUCCEEDED(dx->GetCommandQueue()->GetTimestampFrequency(&frequency)) && frequency > 0,
        "GPU timestamp frequency unavailable");
    D3D12_QUERY_HEAP_DESC queryDesc{};
    queryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    queryDesc.Count = 2;
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> queries;
    check(SUCCEEDED(dx->GetDevice()->CreateQueryHeap(&queryDesc, IID_PPV_ARGS(&queries))), "Query heap failed");
    Microsoft::WRL::ComPtr<ID3D12Resource> readback;
    const CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_READBACK);
    const auto buffer = CD3DX12_RESOURCE_DESC::Buffer(16);
    check(SUCCEEDED(dx->GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback))), "Timestamp readback failed");

    const auto render = [&](const auto& draw, bool updateParticles = false) {
        app.Srv()->PreDraw();
        app.Render()->BeginOffscreen();
        cmd->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
        draw();
        cmd->EndQuery(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
        cmd->ResolveQueryData(queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, readback.Get(), 0);
        app.Render()->EndOffscreen();
        dx->PreDraw(false);
        if (updateParticles) yanEngine::ParticleManager::GetInstance()->UpdateCompute(dx->GetComputeCommandList());
        dx->PostDraw();
        check(app.ObjCom()->GetLocalLightAddress() == disabledAddress, "Scene light scope leaked after rendering");
        UINT64* ticks = nullptr;
        const D3D12_RANGE readRange{0, 16}, noWrite{0, 0};
        check(SUCCEEDED(readback->Map(0, &readRange, reinterpret_cast<void**>(&ticks))), "Timestamp map failed");
        const double microseconds = 1.0e6 * static_cast<double>(ticks[1] - ticks[0]) / static_cast<double>(frequency);
        readback->Unmap(0, &noWrite);
        return microseconds;
    };
    const auto renderScene = [&] { return render([&] { game->DrawRender(app); }); };
    const auto capture = [&](const std::string& name) {
        DirectX::ScratchImage pixels;
        const auto state = offscreen->GetState();
        check(SUCCEEDED(DirectX::CaptureTexture(dx->GetCommandQueue(), offscreen->GetResource(), false,
            pixels, state, state)), "GPU color readback failed");
        check(SUCCEEDED(DirectX::SaveToWICFile(*pixels.GetImage(0, 0, 0), DirectX::WIC_FLAGS_NONE,
            DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), (dir / (name + ".png")).c_str())), "PNG save failed");
        return pixels;
    };
    struct PixelDelta { size_t brighter = 0, darker = 0, newlyWhite = 0; };
    const auto compare = [](const DirectX::ScratchImage& oldImage, const DirectX::ScratchImage& newImage,
        size_t firstX = 0, size_t lastX = std::numeric_limits<size_t>::max()) {
        PixelDelta delta;
        const auto& a = *oldImage.GetImage(0, 0, 0);
        const auto& b = *newImage.GetImage(0, 0, 0);
        for (size_t y = 0; y < a.height; ++y) {
            for (size_t x = firstX; x < std::min(lastX, a.width); ++x) {
                const auto* p = a.pixels + y * a.rowPitch + x * 4;
                const auto* q = b.pixels + y * b.rowPitch + x * 4;
                const int change = q[0] + q[1] + q[2] - p[0] - p[1] - p[2];
                if (change >= 3) ++delta.brighter;
                if (change <= -3) ++delta.darker;
                if (q[0] == 255 && q[1] == 255 && q[2] == 255 &&
                    (p[0] != 255 || p[1] != 255 || p[2] != 255)) ++delta.newlyWhite;
            }
        }
        return delta;
    };

    app.Scenes().Register("MuzzleLightShowroom", [] { return std::make_unique<GameScene>(true); });
    app.Scenes().Register("MuzzleLightDoors", [] {
        auto scene = std::make_unique<GameScene>(false, "stage04");
        scene->SetStartSequenceEnabled(false);
        return scene;
    });
    enum class Location { Hotel, Showroom, Doors };
    struct View {
        const char* id;
        yanEngine::Vector3 feet, rotation;
        float ads = 0.0f;
        Location location = Location::Hotel;
        bool variant = false;
    };
    const std::array views{
        View{"showroom-standard", {-22, 0, -8.8f}, {-0.02f, -2.88f, 0}, 0, Location::Showroom},
        View{"showroom-dark-room", {-22, 0, -8.8f}, {-0.02f, -2.88f, 0}, 0, Location::Showroom, true},
        View{"hotel-door-closed", {6.35f, 15.2f, 36.5f}, {0, 1.5707963f, 0}, 0, Location::Doors},
        View{"hotel-door-open", {6.35f, 15.2f, 36.5f}, {0, 1.5707963f, 0}, 0, Location::Doors, true},
        View{"room-hip", {28, 12, 6}, {0.14f, 3.14159265f, 0}, 0},
        View{"room-corner", {26.5f, 12, 4.5f}, {0.15f, 0.77f, 0}, 0},
        View{"near-wall-ads", {26.1f, 12, 6}, {0.0f, -1.5707963f, 0}, 1},
        View{"corridor-hip", {25, 12, 11.5f}, {0.07f, 1.5707963f, 0}, 0},
        View{"ballroom-hip", {13, 6, 18}, {0.16f, 1.5707963f, 0}, 0},
    };
    struct Setup { const char* id; Mode mode; bool indirect = false, bounce = false, occlusion = true; };
    const std::array setups{Setup{"off", Mode::kNone}, Setup{"point", Mode::kPoint},
        Setup{"bounce", Mode::kNone, false, true}, Setup{"point-bounce", Mode::kPoint, false, true},
        Setup{"bounce-unoccluded", Mode::kNone, false, true, false},
        Setup{"spot", Mode::kSpot}, Setup{"area", Mode::kArea}, Setup{"fill", Mode::kNone, true},
        Setup{"point-fill", Mode::kPoint, true}};
    std::ofstream report(dir / "comparison.csv");
    report << "view,mode,gpu_median_us,cpu_search_median_us,cpu_prepare_median_us,"
        "active_bounces,brighter_pixels,darker_pixels,newly_white_pixels\n";
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->EnumAdapterByLuid(dx->GetDevice()->GetAdapterLuid(), IID_PPV_ARGS(&adapter)))) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            char name[512]{};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
            std::ofstream(dir / "adapter.txt") << name << '\n';
        }
    }
    const auto median = [](auto& timings) {
        std::sort(timings.begin(), timings.end());
        return timings[timings.size() / 2];
    };
    std::array<size_t, setups.size()> brighter{};
    auto location = Location::Hotel;
    std::optional<size_t> doorIndex;
    for (const auto& view : views) {
        if (view.location != location) {
            location = view.location;
            const auto scene = location == Location::Showroom ? "MuzzleLightShowroom" :
                (location == Location::Doors ? "MuzzleLightDoors" : "MuzzleLightTest");
            app.Scenes().Change(app, scene);
            game = dynamic_cast<GameScene*>(app.Scenes().Current());
            check(game && game->stageLoaded_, "Comparison stage failed to initialize");
            for (auto* enemy : game->enemies_) enemy->SetAIPaused(true);
            if (location == Location::Showroom) game->weaponEditor_.mode = WeaponEditorMode::Test;
        }
        game->ClearMuzzleLight();
        game->ClearMuzzleSmoke();
        game->muzzleLightSettings_ = {};
        auto& settings = game->muzzleLightSettings_;
        if (location == Location::Showroom) {
            game->stageLighting_ = StageLighting::FromPreset(
                view.variant ? StageLighting::Preset::DarkRoom : StageLighting::Preset::Standard);
        }
        if (location == Location::Doors) {
            auto& doors = game->level_.EditDoors();
            if (view.variant) {
                check(doorIndex.has_value(), "Door index was not retained");
                doors.doors[*doorIndex].targetOpen = true;
                doors.Update(1.0f, game->level_.EditCollision(), [](const auto&) { return false; });
            } else {
                doors.Reset(game->level_.EditCollision());
                doorIndex = doors.Nearest(game->level_.EditCollision(), view.feet);
                check(doorIndex.has_value() && !doors.doors[*doorIndex].targetOpen, "Closed door fixture unavailable");
            }
            const auto& door = doors.doors[*doorIndex];
            check(door.angle == (view.variant ? door.openAngle : 0.0f), "Door did not reach test pose");
            StageHit hit;
            const bool blocked = game->level_.EditCollision().Raycast(view.feet + yanEngine::Vector3{0, 1.6f, 0},
                {1, 0, 0}, 3.1f, hit, 0.0f, true);
            check(view.variant ? !blocked : blocked && hit.colliderIndex == door.colliderIndex,
                "Optical ray did not follow the actual door");
        }
        game->player_.SetStage(&game->level_.EditCollision(), view.feet, view.rotation);
        game->player_.RefreshVisuals();
        game->adsBlend_ = view.ads;
        game->camera_.SetFovY((view.ads > 0 ? 47.0f : 60.0f) * 0.0174532925f);
        game->camera_.Update();
        game->ground_.Update(0.0f);
        game->SyncShutterVisuals();
        game->SyncDoorVisuals();
        game->SyncWeaponVisuals(app);
        for (auto* enemy : game->enemies_) enemy->UpdateVisuals(0.0f);
        DirectX::ScratchImage off;
        for (size_t i = 0; i < setups.size(); ++i) {
            if (i >= 5 && std::string_view(view.id) != "ballroom-hip") continue;
            const auto& setup = setups[i];
            settings.mode = setup.mode;
            settings.indirectEnabled = setup.indirect;
            settings.bounce.enabled = setup.bounce;
            settings.bounce.occlusionEnabled = setup.occlusion;
            game->heldMuzzleLightScale_ = 1.0f;
            game->heldMuzzleBounce_.reset();
            std::array<float, 11> search{};
            if (setup.bounce) {
                for (auto& time : search) {
                    const auto sample = game->FindMuzzleBouncePoints();
                    time = sample.calculationMs * 1000.0f;
                    check(sample.count > 0 && sample.count <= yanEngine::localLighting::kMaxBounceLights,
                        "Invalid bounce light count");
                }
            }
            renderScene(); // Discard the first draw for each mode.
            std::array<double, 9> timings;
            for (auto& time : timings) time = renderScene();
            std::array<double, 11> prepare;
            for (auto& time : prepare) {
                const auto start = std::chrono::steady_clock::now();
                game->PrepareMuzzleLight();
                time = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            }
            auto image = capture(std::string(view.id) + "-" + setup.id);
            const auto delta = i == 0 ? PixelDelta{} : compare(off, image);
            if (i == 0) off = std::move(image);
            brighter[i] += delta.brighter;
            report << view.id << ',' << setup.id << ',' << median(timings) << ',' << median(search) << ','
                << median(prepare) << ',' << game->activeMuzzleBounceLights_ << ',' << delta.brighter << ','
                << delta.darker << ',' << delta.newlyWhite << '\n';
            report.flush();
            check(delta.darker < 10, "Adding a local light darkened the scene");
            if (setup.bounce) check(delta.newlyWhite == 0, "Bounce light clipped new pixels to white");
        }
    }
    for (size_t i = 1; i < setups.size(); ++i) check(brighter[i] > 100, "A lighting mode produced no visible change");

    // A thin stage proxy between the light and the same visible room geometry must cut its contribution.
    StageCollider blocker;
    blocker.position = StagePoint({0, 0, 1.15f}, game->camera_.GetWorldMatrix());
    blocker.rotation = game->camera_.GetRotate();
    blocker.local = {{-20, -20, -0.035f}, {20, 20, 0.035f}};
    blocker.UpdateMatrices();
    game->level_.EditCollision().colliders.push_back(blocker);
    renderScene();
    auto blocked = capture("ballroom-hip-point-fill-blocked");
    game->heldMuzzleLightScale_.reset();
    renderScene();
    auto unlit = capture("ballroom-hip-after-clear");
    const auto blockedDelta = compare(unlit, blocked);
    report << "ballroom-hip,point-fill-blocked,,,,," << blockedDelta.brighter << ','
        << blockedDelta.darker << ',' << blockedDelta.newlyWhite << '\n';
    check(blockedDelta.brighter < 100, "Light leaked through a thin wall proxy");
    game->level_.EditCollision().colliders.pop_back();

    const auto* pistol = game->weapons_.Find("pistol");
    check(pistol && game->player_.EquipWeapon(*pistol), "Pistol fixture unavailable");
    game->muzzleLightSettings_.directEnabled = false;
    game->muzzleLightSettings_.indirectEnabled = false;
    game->muzzleLightSettings_.bounce.enabled = true;
    const int ammo = game->player_.CurrentWeapon().Magazine();
    game->StartMuzzleLight(1.0f);
    game->muzzleLightPulse_->started -= std::chrono::seconds(1);
    check(game->PrepareMuzzleLight() != 0 && game->activeMuzzleBounceLights_ > 0, "Low FPS skipped the first bounce frame");
    check(game->PrepareMuzzleLight() == 0 && game->activeMuzzleBounceLights_ == 0, "Expired bounce remained active");
    game->StartMuzzleLight(1.0f);
    game->muzzleLightPulse_->started -= std::chrono::seconds(1);
    game->StartMuzzleLight(1.0f);
    check(game->PrepareMuzzleLight() != 0 && game->muzzleLightPulse_, "Repeated shot did not restart the flash");
    check(game->player_.CurrentWeapon().Magazine() == ammo, "Light-only flash consumed ammunition");
    game->heldMuzzleLightScale_ = 1.0f;
    game->BeginGameOver(app);
    check(game->gameOver_.Active() && game->PrepareMuzzleLight() == 0 && !game->heldMuzzleBounce_,
        "Game over retained muzzle lighting");
    app.Scenes().Change(app, "MuzzleLightTest");
    game = dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && game->PrepareMuzzleLight() == 0, "Restart retained muzzle lighting");

    app.Scenes().Change(app, "MuzzleLightShowroom");
    game = dynamic_cast<GameScene*>(app.Scenes().Current());
    check(game && !game->enemies_.empty(), "Showroom enemy fixture unavailable");
    game->weaponEditor_.mode = WeaponEditorMode::Test;
    game->stageLighting_ = StageLighting::FromPreset(StageLighting::Preset::DarkRoom);
    auto& settings = game->muzzleLightSettings_;
    settings = {};
    settings.directEnabled = settings.indirectEnabled = false;
    auto& stage = game->level_.EditCollision();
    const auto drawEnemy = [&] {
        render([&] {
            game->PrepareStageLighting();
            const yanEngine::Object3dCommon::ScopedLightingEnvironment environment(*app.ObjCom(), game->stageLight_);
            const yanEngine::Object3dCommon::ScopedLocalLight local(*app.ObjCom(), game->PrepareMuzzleLight());
            game->enemies_.front()->Draw(false);
        });
    };
    auto originalColliders = std::move(stage.colliders);
    const auto enemyPosition = game->enemies_.front()->GetPosition();
    StageCollider floor;
    floor.local = {{-8, -0.2f, -8}, {8, 0, 8}};
    stage.colliders = {floor};
    game->player_.SetStage(&stage, {0, 0, -2.15f}, {0.16f, 0, 0});
    game->player_.RefreshVisuals();
    game->enemies_.front()->SetPosition({0, 0, 0.35f});
    game->enemies_.front()->UpdateVisuals(0.0f);
    drawEnemy();
    auto enemyUnlit = capture("enemy-off");
    game->heldMuzzleLightScale_ = 1.0f;
    drawEnemy();
    check(game->heldMuzzleBounce_ && game->activeMuzzleBounceLights_ == 1, "Floor bounce fixture failed");
    const auto sample = *game->heldMuzzleBounce_;
    const auto enemyBounce = compare(enemyUnlit, capture("enemy-bounce"));
    check(enemyBounce.brighter > 100 && enemyBounce.darker == 0, "Bounce did not light the enemy model");

    StageCollider incidentBlocker;
    incidentBlocker.local = {{-8, 0.6f, -8}, {8, 0.7f, 8}};
    StageDoor movingBlocker;
    movingBlocker.colliderIndex = stage.colliders.size();
    stage.colliders.push_back(incidentBlocker);
    game->level_.EditDoors().doors.push_back(movingBlocker);
    check(game->PrepareMuzzleLight() == 0 && game->activeMuzzleBounceLights_ == 0,
        "A movable blocker across the original muzzle ray left its held bounce active");
    game->level_.EditDoors().doors.pop_back();
    stage.colliders.pop_back();

    StageCollider divider;
    divider.local = {{-8, -0.2f, -0.72f}, {8, 4, -0.66f}};
    stage.colliders.push_back(divider);
    drawEnemy();
    const auto blockedBounce = compare(enemyUnlit, capture("enemy-bounce-blocked"));
    check(blockedBounce.brighter == 0, "Bounce leaked through a divider between the reflection and the receiver");
    check(game->heldMuzzleBounce_->calculationMs == sample.calculationMs &&
        StageLength(game->heldMuzzleBounce_->points[0].position - sample.points[0].position) == 0,
        "Held bounce points were searched again");
    settings.bounce.occlusionEnabled = false;
    drawEnemy();
    check(compare(enemyUnlit, capture("enemy-bounce-unoccluded")).brighter == enemyBounce.brighter,
        "Occlusion toggle did not restore bounce contribution");
    report << "enemy,bounce,,,,1," << enemyBounce.brighter << ',' << enemyBounce.darker << ','
        << enemyBounce.newlyWhite << '\n';
    report << "enemy,bounce-blocked,,,,1," << blockedBounce.brighter << ',' << blockedBounce.darker
        << ',' << blockedBounce.newlyWhite << '\n';

    stage.colliders = std::move(originalColliders);
    game->enemies_.front()->SetPosition(enemyPosition);
    game->enemies_.front()->UpdateVisuals(0.0f);
    game->ClearMuzzleLight();
    game->player_.SetStage(&stage, {-22, 0, -8.8f}, {-0.02f, -2.88f, 0});
    game->player_.RefreshVisuals();
    settings.bounce.occlusionEnabled = true;
    const auto renderWeapon = [&] { render([&] { game->DrawRender(app); }, true); };
    using CasingState = GameScene::WeaponCasing::State;
    const auto countCasings = [&](CasingState state) {
        return std::count_if(game->weaponCasings_.begin(), game->weaponCasings_.end(),
            [&](const auto& entry) { return entry.state == state; });
    };
    {
        const auto* rifle=game->weapons_.Find("rifle");
        check(rifle && rifle->shotEffects, "Assault Rifle view model fixture missing");
        auto draft=*rifle;
        const auto renderScale = [&](float scale, const char* name) {
            draft.shotEffects->modelScale=scale;
            check(game->player_.EquipWeapon(draft), "Assault Rifle fixture equip failed");
            game->player_.RefreshVisuals();
            game->SyncWeaponEffects();
            renderWeapon();
            check(game->heldWeaponVisual_ && game->heldWeaponVisual_->GetModel(), "Assault Rifle model failed to draw");
            const auto& world=game->heldWeaponVisual_->GetWorldMatrix();
            check(std::abs(StageLength({world.m[0][0],world.m[0][1],world.m[0][2]})-scale)<.0001f,
                "Drawn Assault Rifle scale did not match equipped definition");
            return capture(name);
        };
        const auto original=renderScale(.29f,"view-model-rifle-029");
        const auto enlarged=renderScale(.34f,"view-model-rifle-034");
        const auto delta=compare(original,enlarged);
        check(delta.brighter+delta.darker>100, "Assault Rifle scale did not visibly change rendered pixels");

        auto& effects=*draft.shotEffects;
        effects.viewOffset=effects.viewOffset+yanEngine::Vector3{.025f,.015f,.02f};
        effects.modelRotationDegrees={4,-5,7};
        check(game->player_.EquipWeapon(draft) && effects.casing.enabled, "Edited view model effect fixture failed");
        game->player_.RefreshVisuals();
        game->SyncWeaponEffects();
        const auto aim=game->player_.GetTransform().rotate;
        WeaponShotTimes event;
        event.Add(0);
        std::array<yanEngine::Vector3,1> tracerMuzzle;
        game->UpdateWeaponEffects(0,event,tracerMuzzle);
        renderWeapon();
        const auto& drawn=game->heldWeaponVisual_->GetWorldMatrix();
        const auto muzzle=StagePoint(effects.muzzle.position,drawn);
        const auto flash=game->ResolveWeaponMuzzle(effects,drawn);
        check(!flash.obstructed && StageLength(tracerMuzzle[0]-muzzle)<.001f &&
            StageLength(flash.position-muzzle-flash.direction*.048f)<.001f,
            "Tracer or muzzle flash detached from the edited rifle");
        check(game->player_.GetTransform().rotate.x==aim.x && game->camera_.GetRotate().x<aim.x,
            "Edited view model changed aim or suppressed weapon recoil");
        game->UpdateWeaponEffects(effects.casing.delay,{});
        renderWeapon();
        const auto casing=StagePoint(effects.casing.position,game->heldWeaponVisual_->GetWorldMatrix());
        check(countCasings(CasingState::Flying)==1 &&
            StageLength(game->weaponCasings_.front().position-casing)<.001f,
            "Casing did not leave the edited rifle's ejection point");
    }
    for (const auto* id : {"Revolver", "auto_shotgun", "rifle", "burst_rifle"}) {
        const auto* weapon = game->weapons_.Find(id);
        check(weapon && weapon->shotEffects && game->player_.EquipWeapon(*weapon), "Shot effects preset missing");
        const auto& fx = *weapon->shotEffects;
        game->player_.RefreshVisuals();
        game->SyncWeaponEffects();
        renderWeapon();
        check(game->heldWeaponVisual_ && game->heldWeaponVisual_->GetModel(), "Held glTF failed to draw");
        const auto aim = game->player_.GetTransform().rotate;
        const auto muzzleBefore = game->ResolveWeaponMuzzle(fx,
            game->WeaponViewWorld(fx, 0, game->camera_.GetWorldMatrix()));
        WeaponRuntime runtime;
        WeaponShotTimes events;
        check(runtime.Equip(*weapon) && runtime.Step(0, true, true, false, &events) == 1, "Initial shot rejected");
        game->UpdateWeaponEffects(0, events);
        check(game->muzzleLightPulse_ && game->muzzleLightPulse_->weaponDuration == fx.muzzle.duration,
            "Per-weapon light pulse failed");
        check(game->player_.GetTransform().rotate.x == aim.x && game->camera_.GetRotate().x < aim.x,
            "Camera kick modified stored aim or failed to render");
        const auto muzzleAfter = game->ResolveWeaponMuzzle(fx,
            game->WeaponViewWorld(fx, 0, game->camera_.GetWorldMatrix()));
        check(StageLength(muzzleAfter.position - muzzleBefore.position) > .005f, "Muzzle did not follow recoil");
        check(countCasings(CasingState::Pending) == (fx.casing.enabled ? 1 : 0), "Unexpected ejection schedule");
        renderWeapon();
        capture(std::string("weapon-") + id + "-flash");
        if (fx.casing.enabled) {
            const float dt = weapon->fireMode == WeaponFireMode::kBurst ?
                (weapon->burstCount - 1) * weapon->burstInterval + fx.casing.delay + .015f : fx.casing.delay + .015f;
            check(runtime.Step(dt, false, false, false, &events) ==
                (weapon->fireMode == WeaponFireMode::kBurst ? weapon->burstCount - 1 : 0), "Burst rounds lost");
            game->UpdateWeaponEffects(dt, events);
            check(countCasings(CasingState::Flying) ==
                (weapon->fireMode == WeaponFireMode::kBurst ? weapon->burstCount : 1), "Expected one casing per shot");
            const auto& first = game->weaponCasings_.front();
            const auto& world = game->camera_.GetWorldMatrix();
            check(StageDot(first.velocity, {world.m[0][0], world.m[0][1], world.m[0][2]}) > 0,
                "Casing ejected to the wrong side");
            renderWeapon();
            check(game->casingVisuals_.front() && game->casingVisuals_.front()->GetModel(), "Casing model failed to draw");
            capture(std::string("weapon-") + id + "-casing");
            for (int32_t frame = 0; frame < 75; ++frame) game->UpdateWeaponEffects(.02f, {});
            check(game->weaponCasings_.front().bounceCount > 0, "Casing did not bounce on the Showroom floor");
        }
        game->UpdateWeaponEffects(3, {});
        check(game->camera_.GetRotate().x == aim.x && countCasings(CasingState::Inactive) == WeaponCasingSettings::kCapacity,
            "Recoil or casings did not expire");
        check(game->player_.EquipWeapon(*weapon), "Reequip rejected");
        game->SyncWeaponEffects();
        check(!game->muzzleLightPulse_ && game->weaponRecoilCount_ == 0, "Reequip retained previous shot effects");
    }
    const auto captureTracer = [&](const std::string& name, bool showTracer,
        const std::span<const yanEngine::Particles>& fixture = {}, bool showDebug = false) {
        auto* renderer = app.Render();
        app.Srv()->PreDraw();
        renderer->BeginOffscreen();
        game->DrawRender(app);
        if (showTracer || !fixture.empty()) {
            renderer->BeginObjectPostLayer(true, false);
            if (showTracer) {
                check(game->HasObjectBloomTargets(), "Tracer did not request the scene Bloom layer");
                game->DrawPostEffectTargets(app);
            } else {
                yanEngine::ParticleManager::GetInstance()->DrawWorldStreaks(cmd, fixture);
            }
            renderer->EndObjectPostLayer();
        } else renderer->ClearObjectPostLayer();
        renderer->ClearParticlePostLayer();
        renderer->EndOffscreen();
        dx->PreDraw(false);
        renderer->RenderPostEffectsForSceneTexture();
        if (showDebug) {
            check(renderer->BeginSceneTextureOverlay(), "Tracer debug render target unavailable");
            ImGui_ImplDX12_NewFrame();
            auto& io = ImGui::GetIO();
            io.DisplaySize = {static_cast<float>(yanEngine::WinApp::kClientWidth), static_cast<float>(yanEngine::WinApp::kClientHeight)};
            io.DisplayFramebufferScale = {1, 1};
            ImGui::NewFrame();
            game->showBulletTracerDebug_ = true;
            game->DrawMuzzleLightingDebug(RECT{0, 0, yanEngine::WinApp::kClientWidth, yanEngine::WinApp::kClientHeight});
            game->showBulletTracerDebug_ = false;
            app.ImGui()->End(cmd);
            renderer->EndSceneTextureOverlay();
        }
        yanEngine::ParticleManager::GetInstance()->UpdateCompute(dx->GetComputeCommandList());
        dx->PostDraw();
        DirectX::ScratchImage pixels;
        constexpr auto state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        check(SUCCEEDED(DirectX::CaptureTexture(dx->GetCommandQueue(), renderer->GetSceneTextureResource(),
            false, pixels, state, state)), "Tracer GPU readback failed");
        check(SUCCEEDED(DirectX::SaveToWICFile(*pixels.GetImage(0, 0, 0), DirectX::WIC_FLAGS_NONE,
            DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), (dir / (name + ".png")).c_str())), "Tracer PNG save failed");
        return pixels;
    };
    const std::vector<Enemy*> noEnemies;
    std::mt19937 tracerRandom(17);
    for (const auto* id : {"rifle", "burst_rifle", "auto_shotgun", "Revolver"}) {
        const auto* weapon = game->weapons_.Find(id);
        check(weapon && weapon->tracer && game->player_.EquipWeapon(*weapon), "Tracer fixture missing");
        game->player_.RefreshVisuals();
        game->SyncWeaponEffects();
        const auto aim = game->camera_.GetWorldMatrix();
        WeaponShotTimes shots;
        auto& trigger = *app.GetInput();
        trigger.leftMouseDown_ = true;
        trigger.prevLeftMouseDown_ = false;
        const int ammo = game->player_.CurrentWeapon().Magazine();
        const int fired = game->player_.UpdateShooting(trigger, 0, true, false, false, &shots);
        trigger.leftMouseDown_ = false;
        check(fired == 1 && shots.count == 1 && game->player_.CurrentWeapon().Magazine() == ammo - weapon->ammoPerShot,
            "Player trigger did not fire one tracer round");
        std::array<yanEngine::Vector3, 1> muzzle;
        game->UpdateWeaponEffects(0, shots, muzzle);
        game->ClearMuzzleSmoke();
        game->ClearMuzzleLight();
        game->bullets_.Spawn(*weapon, aim, 0, tracerRandom, stage, noEnemies, {}, nullptr, muzzle[0]);
        check(game->bullets_.Count() == static_cast<size_t>(weapon->pelletCount), "Tracer test changed pellet count");
        game->bullets_.Update(.018f, stage, noEnemies, {});
        const auto& active = game->bullets_.Capture().Bullets();
        std::array<BulletTracerSegment, 1> segments;
        check(active.size() == static_cast<size_t>(weapon->pelletCount), "A tracer fixture hit before its first draw");
        for (const auto& round : active) {
            const auto drawn = BuildBulletTracerSegments(round, 0, stage, segments);
            if (drawn != 1 || StageLength(segments[0].tail - muzzle[0]) >= .001f ||
                StageLength(segments[0].head - segments[0].tail) > weapon->tracer->trailLength + .001f) {
                throw std::runtime_error(std::string("First tracer sample: ") + id +
                    " drawn=" + std::to_string(drawn) + " tailDistance=" +
                    std::to_string(StageLength(segments[0].tail - muzzle[0])) + " length=" +
                    std::to_string(StageLength(segments[0].head - segments[0].tail)));
            }
        }
        const auto before = captureTracer(std::string("tracer-") + id + "-off", false);
        check(compare(before, captureTracer(std::string("tracer-") + id, true)).brighter > 10,
            "Tracer Bloom did not brighten the framebuffer");
        if (std::string_view(id) == "rifle") {
            const auto bullet = active.front();
            check(StageLength(bullet.tracer->origin - muzzle[0]) > .001f, "Rifle fixture had no model socket offset");
            check(bullet.tracer->visualTarget.has_value(), "Rifle tracer has no fixed visual target");
            const auto visualRay=yanEngine::Matrix4x4::Normalize(*bullet.tracer->visualTarget-muzzle[0]);
            const auto& effects = *weapon->shotEffects;
            const auto modelMuzzle = [&] {
                return StagePoint(effects.muzzle.position, game->WeaponViewWorld(effects,
                    game->weaponEffectsTime_, game->camera_.GetWorldMatrix()));
            };
            check(StageLength(modelMuzzle() - muzzle[0]) < .001f, "Stored rifle launch did not match the rendered barrel");

            std::ofstream trajectory(dir / "tracer-rifle-direction.csv");
            const auto offRay = [](const yanEngine::Vector3& point, const yanEngine::Vector3& origin, const yanEngine::Vector3& direction) {
                const auto delta = point - origin;
                return StageLength(delta - direction * StageDot(delta, direction));
            };
            const auto offVisualRay = [&](const yanEngine::Vector3& point) {
                return offRay(point, muzzle[0], visualRay);
            };
            trajectory << "frame,muzzle_x,muzzle_y,origin_x,origin_y,tail_x,tail_y,head_x,head_y,heading_error_deg,head_off_gameplay_ray,tail_off_gameplay_ray\n";
            const auto recordTrajectory = [&](const char* frame, const BulletTracerSegment& segment) {
                const auto& vp = game->camera_.GetViewProjectionMatrix();
                const auto pixel = [&](const yanEngine::Vector3& point) {
                    const auto clip = StagePoint(point, vp);
                    const float w = point.x * vp.m[0][3] + point.y * vp.m[1][3] + point.z * vp.m[2][3] + vp.m[3][3];
                    trajectory << ',' << (.5f + .5f * clip.x / w) * yanEngine::WinApp::kClientWidth
                        << ',' << (.5f - .5f * clip.y / w) * yanEngine::WinApp::kClientHeight;
                };
                trajectory << frame;
                pixel(muzzle[0]);
                pixel(bullet.tracer->origin);
                pixel(segment.tail);
                pixel(segment.head);
                const auto axis = segment.head - segment.tail;
                const float forward = StageDot(axis, bullet.direction);
                trajectory << ',' << std::atan2(StageLength(axis - bullet.direction * forward), forward) *
                    (180.0f / std::numbers::pi_v<float>) << ',' << offRay(segment.head, bullet.tracer->origin, bullet.direction)
                    << ',' << offRay(segment.tail, bullet.tracer->origin, bullet.direction) << '\n';
            };
            recordTrajectory("launch", segments[0]);
            captureTracer("tracer-rifle-launch-debug", true, {}, true);

            const auto originalRotation = game->camera_.GetRotate();
            game->camera_.SetRotate(originalRotation + yanEngine::Vector3{0, .22f, 0});
            game->camera_.Update();
            const auto turnedOff = captureTracer("tracer-rifle-turned-off", false);
            const auto turnedOn = captureTracer("tracer-rifle-turned", true);
            const auto width = turnedOn.GetMetadata().width;
            const auto projectX = [&](const yanEngine::Vector3& point) {
                const auto& vp = game->camera_.GetViewProjectionMatrix();
                const float w = point.x * vp.m[0][3] + point.y * vp.m[1][3] + point.z * vp.m[2][3] + vp.m[3][3];
                return (.5f + .5f * StagePoint(point, vp).x / w) * static_cast<float>(width);
            };
            const auto [left, right] = std::minmax({projectX(segments[0].tail), projectX(segments[0].head)});
            constexpr float glowMargin = 42.0f;
            const auto firstX = static_cast<size_t>(std::max(0.0f, left - glowMargin));
            const auto lastX = static_cast<size_t>(std::min(static_cast<float>(width), right + glowMargin));
            check(compare(turnedOff, turnedOn, firstX, lastX).brighter > 10 &&
                compare(turnedOff, turnedOn, 0, firstX).brighter == 0 &&
                compare(turnedOff, turnedOn, lastX).brighter == 0, "Rifle tracer escaped its projected path after turning");
            game->camera_.SetRotate(originalRotation);
            game->camera_.Update();

            // Later in flight the same shot should occupy only the moving
            // tail near its head, even while the held model is recovering.
            game->UpdateWeaponEffects(.034f, {});
            game->bullets_.Update(.034f, stage, noEnemies, {});
            check(!active.empty(), "Rifle did not reach the follow-through frame");
            check(BuildBulletTracerSegments(active.front(), 0, stage, segments) == 1 &&
                StageLength(active.front().tracer->muzzle - muzzle[0]) < .001f && StageLength(modelMuzzle() - muzzle[0]) > .005f &&
                std::abs(StageLength(segments[0].head - segments[0].tail) - weapon->tracer->trailLength) < .001f &&
                offVisualRay(segments[0].head) < .001f && offVisualRay(segments[0].tail) < .001f,
                "Rifle tracer left its fixed muzzle-to-target path after launch");
            const auto followOff = captureTracer("tracer-rifle-follow-through-off", false);
            const auto followOn = captureTracer("tracer-rifle-follow-through", true);
            const float muzzleX = projectX(muzzle[0]);
            const float tailX = projectX(segments[0].tail);
            const float headX = projectX(segments[0].head);
            const size_t launchProbe = static_cast<size_t>(std::round(std::lerp(muzzleX, tailX, .25f)));
            const size_t headProbe = static_cast<size_t>(std::round(headX));
            check(std::abs(muzzleX - tailX) > 55.0f && launchProbe > 6 && launchProbe + 6 < width &&
                headProbe > 12 && headProbe + 12 < width &&
                compare(followOff, followOn, launchProbe - 6, launchProbe + 6).brighter == 0 &&
                compare(followOff, followOn, headProbe - 12, headProbe + 12).brighter > 4,
                "Rifle pixels did not stay near the moving head, or the beam reached back to the muzzle");
            captureTracer("tracer-rifle-follow-through-debug", true, {}, true);
            recordTrajectory("flight", segments[0]);

            StageHit expectedImpact;
            check(stage.Raycast(bullet.tracer->origin, bullet.direction, weapon->range, expectedImpact), "Rifle missed the test wall");
            game->bullets_.Update(.06f, stage, noEnemies, {});
            const auto& stopped = game->bullets_.CaptureFinishedTracers();
            check(active.empty() && !stopped.empty() && stopped.back().bullet.tracer->hit &&
                BuildBulletTracerSegments(stopped.back().bullet, 0, stage, segments) == 1 &&
                StageLength(segments[0].head - segments[0].tail) <= weapon->tracer->trailLength + .001f &&
                offVisualRay(segments[0].tail) < .001f &&
                StageLength(segments[0].head - stopped.back().bullet.position) < .001f &&
                StageLength(segments[0].head - (bullet.tracer->origin + bullet.direction * expectedImpact.distance)) < .001f,
                "Rifle tracer did not end at its confirmed wall impact");
            captureTracer("tracer-rifle-impact-debug", true, {}, true);
            recordTrajectory("impact", segments[0]);
            std::ofstream(dir / "tracer-rifle-positions.csv") << "muzzle_screen_x,flight_tail_screen_x,flight_head_screen_x,impact_screen_x,impact_distance\n"
                << muzzleX << ',' << tailX << ',' << headX << ',' << projectX(segments[0].head) << ',' << expectedImpact.distance << '\n';
        }
        game->bullets_.Clear();
        check(!game->HasObjectBloomTargets(), "Cleared bullets retained the tracer Bloom layer");
    }
    // Feed the real particle draw with fixed endpoints. This isolates GPU
    // projection and post effects from muzzle placement and collision on the CPU.
    const auto cameraWorld = game->camera_.GetWorldMatrix();
    const auto streak = [&](const yanEngine::Vector3& viewTail, const yanEngine::Vector3& viewHead) {
        const auto tail = StagePoint(viewTail, cameraWorld);
        const auto head = StagePoint(viewHead, cameraWorld);
        yanEngine::Particles instance{};
        instance.translate = (tail + head) * .5f;
        instance.velocity = head - tail;
        instance.scale = {.006f, StageLength(instance.velocity), 1};
        instance.emissionDirection = {1.25f, .35f, .08f};
        instance.currentTime = .2f;
        instance.color = {1.65f, 1.55f, 1.25f, 1};
        return std::array{instance};
    };
    const auto nearOff = captureTracer("tracer-near-off", false);
    const yanEngine::Vector3 nearTail{-.014f, .012f, .035f};
    const auto hidden = compare(nearOff, captureTracer("tracer-inside-near-plane", false,
        streak(nearTail, {.032f, .012f, .075f})));
    const auto crossing = compare(nearOff, captureTracer("tracer-crossing-near-plane", false,
        streak(nearTail, {.032f, .012f, .16f})));
    const float edgeX = .992f * .34f / game->camera_.GetProjectionMatrix().m[0][0];
    const auto edgeImage = captureTracer("tracer-right-edge", false, streak({edgeX, .055f, .34f}, {edgeX, .135f, .34f}));
    const auto leftEdge = compare(nearOff, edgeImage, 0, 24);
    const auto rightEdge = compare(nearOff, edgeImage, edgeImage.GetMetadata().width - 24);
    report << "tracer,inside-near-plane,,,,," << hidden.brighter << ',' << hidden.darker << ',' << hidden.newlyWhite << '\n';
    report << "tracer,crossing-near-plane,,,,," << crossing.brighter << ',' << crossing.darker << ',' << crossing.newlyWhite << '\n';
    report << "tracer,right-edge,,,,," << rightEdge.brighter << ',' << rightEdge.darker << ',' << rightEdge.newlyWhite << '\n';
    report << "tracer,opposite-edge,,,,," << leftEdge.brighter << ',' << leftEdge.darker << ',' << leftEdge.newlyWhite << '\n';
    check(hidden.brighter == 0 && hidden.darker == 0, "Tracer between the eye and near plane leaked onto the screen");
    check(crossing.brighter > 10, "Near clipping removed the visible part of the tracer");
    check(rightEdge.brighter > 10 && leftEdge.brighter == 0, "Tracer bloom wrapped onto the opposite edge");
    app.Render()->ClearObjectPostLayer();
    auto& input = *app.GetInput();
    SetForegroundWindow(app.Win()->GetHwnd());
    input.SetCameraControlEnabled(true);
    std::ofstream shots(dir / "shots.txt");
    if (input.IsCameraControlEnabled() && input.HasFocus()) {
        game->suppressFireUntilRelease_ = false;
        const auto* single = game->weapons_.Find("pistol");
        check(single && game->player_.EquipWeapon(*single), "Single-shot test weapon missing");
        const auto before = game->shotCount_;
        input.prevLeftMouseDown_ = false;
        input.leftMouseDown_ = true;
        game->UpdateCombat(app, 0.0f, true);
        check(game->shotCount_ == before + 1 && game->PrepareMuzzleLight() != 0 &&
            game->activeMuzzleBounceLights_ > 0, "Normal single shot did not generate a bounce");
        const auto* automatic = game->weapons_.Find("smg");
        check(automatic && game->player_.EquipWeapon(*automatic), "Automatic test weapon missing");
        input.prevLeftMouseDown_ = true;
        uint32_t peak = 0;
        for (int32_t i = 0; i < 10; ++i) {
            game->UpdateCombat(app, 0.1f, true);
            game->PrepareMuzzleLight();
            peak = std::max(peak, game->activeMuzzleBounceLights_);
        }
        const auto rounds = game->shotCount_ - before - 1;
        check(rounds >= 3 && peak > 0 && peak <= yanEngine::localLighting::kMaxBounceLights,
            "Automatic fire did not generate capped bounce lighting");
        shots << "Single shot: 1\nAutomatic fire: " << rounds << " shots\nPeak active bounces: " << peak << '\n';
        input.leftMouseDown_ = input.prevLeftMouseDown_ = false;
    } else {
        shots << "Gameplay input skipped: test window did not receive focus\n";
    }
    input.SetCameraControlEnabled(false);
    game->heldMuzzleLightScale_ = 1.0f;
    check(game->PrepareMuzzleLight() != 0 && game->activeMuzzleBounceLights_ > 0, "Held-light fixture did not activate");
    app.Scenes().Change(app, "Title");
    check(app.ObjCom()->GetLocalLightAddress() == disabledAddress, "Scene change retained muzzle lighting");
    std::ofstream(dir / "result.txt") << "PASS\n";
}
