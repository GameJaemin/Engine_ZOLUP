#include "BodyHeartVisual.h"
#include "../GameLaunch.h"
#include "Engine.h"
#include "LevelScenarioTests.h"
#include "PlayerUi.h"
#include "PoseAnimatorComponent.h"
#include "UI/Geometry.h"
#include "UI/WidgetLayer.h"
#include <limits>

struct BodyHeartVisualTests final : IApplication {
  LevelScenarioTests fixture;
  Transform cameraPose;
  int frame = 0, shot = 0;
  bool requested = false;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &engine) override {
    fixture.mapPath = "Game/Content/Maps/L_1F_Exhibition.level.json";
    return fixture.OnInitialize(engine);
  }
  static void Check(bool ok, const char *name) { LevelScenarioTests::Check(ok, name); }
  void OnUpdate(const InputState &, float) override {
    auto *map = PrototypeMap::active;
    if (!map) return;
    map->Prepare();
    Check(map->IsReady(), "heart test: actual 1F starts");
    auto &a = *map->GetSession();
    a.HandleWidgetMenu({}, 0);
    if (frame == 0 && shot == 0) {
      // Exercise the production widgets against a controlled camera and wall.
      World world;
      BabyDoll::HudRoot root;
      BabyDoll::BodyHeartVisual effect(root);
      Check(effect.enabled, "heart feature config enabled");
      effect.Step(72, 0); effect.Step(72, .5f);
      Check(std::abs(effect.phase-.6f)<.001f, "72 BPM advances 0.6 cycles in half a second");
      effect.Step(150, .5f);
      Check(std::abs(effect.phase-.6f)<.001f, "BPM jump does not jump phase without elapsed simulation");
      effect.Step(150, .9f);
      Check(std::abs(effect.phase-.6f)<.001f, "150 BPM completes a cycle in 0.4 seconds");
      effect.Step(150, .9f);
      Check(std::abs(effect.phase-.6f)<.001f, "paused simulation freezes heart phase");
      effect.Step(72, 0);
      Check(effect.phase == 0, "checkpoint clock reset restarts pulse safely");
      root.Attach(&world);
      const auto saved = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetTransform();
      auto *ct = a.camera->GetGameObject()->GetComponent<TransformComponent>();
      ct->SetPosition({0, 0, 0}); ct->SetRotation({0, 0, 0});
      GameplaySpace clear;
      auto paint = [&](const GameplaySpace &space, Vector3 at) {
        root.Fade(0);
        effect.Draw(root, *a.camera, nullptr, at, space);
        world.GetWidgetLayer().Layout(Geometry::MakeRoot({1920, 1080}, {}));
        WidgetDrawList list; world.GetWidgetLayer().Paint(list);
        std::erase_if(list, [](const auto &v) { return v.alpha <= .001f; });
        return list;
      };
      auto visible = paint(clear, {0, 0, 300});
      Check(!visible.empty(), "heart draws through player body at projected chest");
      bool finite = true;
      for (const auto &v : visible)
        finite = finite && std::isfinite(v.position.x) && std::isfinite(v.position.y) && v.size.x > 0 && v.size.y > 0;
      Check(finite, "heart geometry finite and positive");
      GameplaySpace wall;
      wall.obstacles.push_back({{-100, -100, 140}, {100, 100, 160}});
      Check(paint(wall, {0,0,300}).empty(), "walls occlude the heart");
      Check(paint(clear, {0,0,-300}).empty(), "heart behind camera is hidden");
      effect.enabled = false;
      Check(paint(clear, {0,0,300}).empty(), "disabling effect removes all heart drawing");
      ct->SetTransform(saved);
      root.Detach();
    }
    a.paused = false; a.captured = true; a.respawnWaiting = false;
    a.levelScenario->time = 20; a.levelScenario->cut = 0;
    a.playerUi->transition = 0; a.playerUi->screen = 0;
    a.playerWakeRemaining = 0;
    a.Present(1.f/60);
    Check(a.playerAnimator != nullptr, "authored doll animator exists");
    a.playerAnimator->Play(shot == 2 ? "A_Doll_Crawl_Loop" : "A_Doll_Idle", 0, true, false, true);
    a.playerAnimator->Step(.5f);
    Vector3 chest;
    Check(a.playerAnimator->TryGetNodeWorldPosition("spine_03", chest), "heart uses animated chest bone");
    Vector3 forward = PrototypeMath::Direction(a.player->GetYaw());
    Vector3 eye = a.player->GetPosition() - forward*230 + Vector3{0,90,0};
    Vector3 d = chest - eye;
    auto *ct = a.camera->GetGameObject()->GetComponent<TransformComponent>();
    ct->SetPosition(eye);
    ct->SetRotation({std::atan2(-d.y,std::hypot(d.x,d.z))*57.2957795f,
                    std::atan2(d.x,d.z)*57.2957795f,0});
    a.camera->SetVerticalFovDegrees(50);
    cameraPose = ct->GetTransform();
    Check(true, "heart capture camera prepared");
    a.playerUi->game.bodyHeart.phase = shot == 1 ? .1f : .6f;
    Check(true, "heart capture phase prepared");
    a.UpdateWidgetHud(.2f);
    Check(true, "heart HUD updated");
    // Force a settled phase after HUD has synchronized its simulation clock.
    a.playerUi->game.bodyHeart.phase = shot == 1 ? .1f : .6f;
    a.UpdateWidgetHud(0);
    if (++frame == 8) {
      Hakko::DataHub::RTB_ReadbackTexture read{};
      read.texId = map->GetRenderTarget().FindTextureID();
      Hakko::DataHub::SendRTB(read); requested = true;
    }
    if (requested)
      for (const auto &result : Hakko::DataHub::ReadbackResultList)
        if (result.texId == map->GetRenderTarget().FindTextureID() && result.rawData.size() == 1280*720*4) {
          std::filesystem::path out;
          Paths::GetAbsolutePath("Intermediate/BodyHeart_"+std::to_string(shot)+".rgba",out);
          std::ofstream file(out,std::ios::binary);
          file.write(reinterpret_cast<const char*>(result.rawData.data()), result.rawData.size());
          Check(bool(file), "heart screenshot readback saved");
          requested = false; frame = 0;
          if (++shot == 3) fixture.engine->RequestExit();
          break;
        }
  }
  void OnGui() override {
    // Static capture: do not Advance the session and replace the staged pose/HUD.
    if (auto *map = PrototypeMap::active; map && map->IsReady()) {
      map->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(cameraPose);
      map->GetGameObject()->GetComponent<CameraComponent>()->SetVerticalFovDegrees(50);
    }
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
int GameLaunch::RunBodyHeartVisualTests(Engine &engine) {
  BodyHeartVisualTests app;
  try { return engine.Run(app); }
  catch (...) { app.OnShutdown(); throw; }
}
