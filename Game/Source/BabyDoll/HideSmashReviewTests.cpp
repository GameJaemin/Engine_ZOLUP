#include "HideSmashReviewTests.h"
#include "DataHub.h"
#include "DataHub_STB.h"
#include "Engine.h"
#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "HideTableComponent.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "PrototypeMapComponent.h"
#include "StitchBrainComponent.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

bool HideSmashReviewTests::OnInitialize(Engine &e) {
  fixture.mapPath = "Game/Content/Maps/L_1F_Exhibition.level.json";
  return fixture.OnInitialize(e);
}

void HideSmashReviewTests::OnUpdate(const InputState &, float) {
  auto *c = PrototypeMap::active;
  if (!c)
    return;
  c->Prepare();
  if (!c->IsReady())
    throw std::runtime_error("hide smash review: map failed");
  auto &a = *c->GetSession();
  a.paused = false; // the camera blends only while the game runs; this test alone steps it
  auto &s = *a.levelScenario;
  if (tables && !requested && waitFrames == 0) {
    UpdateTables(a);
    return;
  }
  if (!started) {
    started = true;
    auto *binding = a.ScenarioBinding("L1:hallhidewest");
    if (!binding || binding->table < 0)
      throw std::runtime_error("hide smash review: no hall hiding table");
    table = binding->table;
    auto &prop = *a.tables[table];
    const auto exits = prop.AvailableExits(a.space, a.config.playerRadius, a.config.playerHeight);
    if (exits.empty())
      throw std::runtime_error("hide smash review: table has no exit");
    s.cut = 0;
    s.visible = true;
    s.scriptMonster = false;
    a.aiEnabled = a.monsterPlaced = true;
    a.godMode = true; // the roll ends next to Stitch; keep the doll free
    prop.Restore({0, false, false}); // spent: this hide is the breakable one
    a.player->Teleport(exits.front());
    auto chase = a.brain->Capture();
    chase.movement.Reset(exits.front() + Vector3{600, 0, 0}, 0);
    chase.state = StitchState::Chase;
    chase.action = StitchAction::Moving;
    chase.destination = exits.front();
    a.brain->Restore(chase);
    a.Interact(table);
    std::printf("HIDE SMASH: hidden %d\n", int(a.player->GetMode() == PlayerMode::Hidden));
  }
  if (requested) {
    for (auto &result : Hakko::DataHub::ReadbackResultList)
      if (result.texId == c->GetRenderTarget().FindTextureID() && result.rawData.size() == 1280 * 720 * 4) {
        std::filesystem::path out;
        Paths::GetAbsolutePath(std::string(tables ? "Intermediate/HideTable_" : "Intermediate/HideSmash_") + std::to_string(shot) + ".rgba", out);
        std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char *>(result.rawData.data()), result.rawData.size());
        const auto eye = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform().position;
        const auto stitch = a.brain->GetPosition(), doll = a.player->GetPosition();
        std::printf("HIDE SMASH CAPTURE %d at %.2f s: mode %d action %d smashShot %d camera (%.0f %.0f %.0f) "
                    "stitch (%.0f %.0f %.0f) doll (%.0f %.0f %.0f) smashing %d shotEye (%.0f %.0f %.0f) aim (%.0f %.0f %.0f)\n",
                    shot, time, int(a.player->GetMode()), int(a.brain->GetAction()), int(a.smashShotSet), eye.x, eye.y,
                    eye.z, stitch.x, stitch.y, stitch.z, doll.x, doll.y, doll.z, int(a.IsOccupiedTableBeingSmashed()),
                    a.smashShotEye.x, a.smashShotEye.y, a.smashShotEye.z, a.smashShotAim.x, a.smashShotAim.y, a.smashShotAim.z);
        std::fflush(stdout);
        requested = false;
        if (++shot == 4) {
          fixture.engine->RequestExit();
          return;
        }
        break;
      }
    a.Present(0);
    return;
  }
  if (waitFrames > 0) {
    a.Present(0);
    if (--waitFrames == 0) {
      Hakko::DataHub::RTB_ReadbackTexture request{};
      request.texId = c->GetRenderTarget().FindTextureID();
      Hakko::DataHub::SendRTB(request);
      requested = true;
    }
    return;
  }
  // 1/60 s per rendered frame, two game steps, T held to stay hidden.
  for (int step = 0; step < 2; ++step) {
    PrototypeCommand held;
    held.interactHeld = true;
    a.Simulate(held, 1.f / 120);
    time += 1.f / 120;
    if (smashStart < 0 && a.brain->GetAction() == StitchAction::Smashing)
      smashStart = time;
    if (brokeAt < 0 && a.tables[table]->IsBroken())
      brokeAt = time;
  }
  a.Present(1.f / 60);
  // Hidden (just before he smashes), mid-smash, mid-roll, after the roll.
  const float due[] = {smashStart < 0 ? 1e9f : smashStart - .05f, smashStart < 0 ? 1e9f : smashStart + .7f,
                       brokeAt < 0 ? 1e9f : brokeAt + .6f, brokeAt < 0 ? 1e9f : brokeAt + 1.6f};
  if (shot < 4 && time >= due[shot])
    waitFrames = 3; // let the frozen frame render before the readback
  if (time > 30)
    throw std::runtime_error("hide smash review: Stitch never smashed the table");
}

void HideSmashReviewTests::UpdateTables(BabyDollApplication &a) {
  // 0, 1: exhibit room tutorial table outside, hidden in it; 2, 3: the hall table.
  ContentGameplayBinding *binding = nullptr;
  if (shot < 2) {
    float best = 1e9f;
    for (auto &b : a.contentScene->gameplay)
      if (b.table >= 0) {
        const float d = PrototypeMath::Distance(a.tables[b.table]->center, {-1999, 0, 2876});
        if (d < best) { best = d; binding = &b; }
      }
  } else
    binding = a.ScenarioBinding("L1:hallhidewest");
  if (!binding || binding->table < 0)
    throw std::runtime_error("hide table review: missing table");
  auto &prop = *a.tables[binding->table];
  if (settle == 0) {
    a.aiEnabled = a.monsterPlaced = false; // Stitch away: only the table
    a.levelScenario->cut = 0;
    if (a.player->GetMode() == PlayerMode::Hidden)
      a.Interact(a.occupiedTable);
    a.player->SetMode(PlayerMode::Moving);
    a.occupiedTable = -1;
    const auto exits = prop.AvailableExits(a.space, a.config.playerRadius, a.config.playerHeight);
    if (exits.empty())
      throw std::runtime_error("hide table review: table has no exit");
    a.player->Teleport(exits.front());
    outside = shot % 2 == 0;
    if (!outside) {
      a.Interact(binding->table);
    } else {
      // From the entry side, a little to one side, at eye height, looking at the case.
      Vector3 away = exits.front() - prop.center;
      away.y = 0;
      away = away / (std::max)(away.Length(), 1.f);
      const Vector3 side{-away.z, 0, away.x};
      const Vector3 eye = prop.center + away * 190 + side * 90 + Vector3{0, 135, 0}, aim = prop.center + Vector3{0, 60, 0};
      const auto d = aim - eye;
      auto *t = a.camera->GetGameObject()->GetComponent<TransformComponent>();
      t->SetPosition(eye);
      t->SetRotation({std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f, std::atan2(d.x, d.z) * 57.2957795f, 0});
      a.camera->SetVerticalFovDegrees(55);
      outsidePose = t->GetTransform();
      a.player->Teleport(prop.center + away * 700); // the doll out of the picture
    }
  }
  if (!outside) {
    PrototypeCommand held;
    held.interactHeld = true; // hiding lasts while T is held
    a.Simulate(held, 1.f / 60);
    a.Present(1.f / 60);
  }
  if (++settle == 90) { // 1.5 s for the hiding camera to settle
    settle = 0;
    time = float(shot);
    waitFrames = 3;
  }
}

void HideSmashReviewTests::OnGui() {
  fixture.OnGui();
  if (auto *c = PrototypeMap::active; c && c->IsReady()) {
    auto &a = *c->GetSession();
    if (tables && outside) {
      a.camera->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(outsidePose);
      a.camera->SetVerticalFovDegrees(55);
    }
    // The viewport renders from the map component's camera: give it the game's.
    const auto pose = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform();
    c->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(pose);
    c->GetGameObject()->GetComponent<CameraComponent>()->SetVerticalFovDegrees(a.camera->GetVerticalFovDegrees());
  }
}
