#pragma once
// --player-character-capture: reads back the authored player character
// (Characters.json) in Map_Prototype from a few angles and clips, to check
// facing, size, materials and skinning without a window to look at.
#include "LevelScenarioTests.h"
#include "PoseAnimatorComponent.h"

struct PlayerCharacterCaptureTests final : IApplication {
  LevelScenarioTests fixture;
  int frame = 0, shot = 0;
  bool requested = false;
  Transform pose;
  struct Shot { const char *clip; float time; float yawOffset; float distance; };
  // The start sits in a narrow aisle: stay near the facing direction.
  static constexpr Shot Shots[] = {
      {"A_Doll_Idle", 0.5f, 0, 190},          {"A_Doll_Idle", 0.5f, 18, 170},
      {"A_Doll_Walk", 0.2f, 15, 190},         {"A_Doll_Sprint", 0.1f, -15, 190},
      {"A_Doll_Crawl_Loop", 0.5f, 10, 190},   {"A_Doll_Hide_Idle", 1.0f, -10, 170},
      {"A_Doll_Interact_Door", 0.6f, 0, 190}, {"A_Doll_Wake_Sit", 0.5f, 0, 190}};
  static constexpr int ShotCount = sizeof(Shots) / sizeof(Shots[0]);
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  void OnUpdate(const InputState &, float) override {
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("capture map failed");
    auto &a = *c->GetSession();
    if (!a.playerAnimator)
      throw std::runtime_error("no authored player character (Characters.json)");
    a.paused = true;
    a.Present(1.f / 60);
    const Shot &s = Shots[shot];
    a.playerAnimator->Play(s.clip, 0, true, false, true);
    a.playerAnimator->Step(s.time);
    const Vector3 p = a.player->GetPosition();
    const Vector3 forward = PrototypeMath::Direction(a.player->GetYaw() + s.yawOffset);
    const Vector3 eye = p + forward * s.distance + Vector3{0, 95, 0};
    const Vector3 target = p + Vector3{0, 55, 0};
    const auto d = target - eye;
    auto *t = a.camera->GetGameObject()->GetComponent<TransformComponent>();
    t->SetPosition(eye);
    t->SetRotation({std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
                    std::atan2(d.x, d.z) * 57.2957795f, 0});
    a.camera->SetVerticalFovDegrees(50);
    pose = t->GetTransform();
    if (++frame == 10) {
      Hakko::DataHub::RTB_ReadbackTexture request{};
      request.texId = c->GetRenderTarget().FindTextureID();
      Hakko::DataHub::SendRTB(request);
      requested = true;
    }
    if (requested)
      for (auto &result : Hakko::DataHub::ReadbackResultList)
        if (result.texId == c->GetRenderTarget().FindTextureID() &&
            result.rawData.size() == 1280 * 720 * 4) {
          std::filesystem::path out;
          Paths::GetAbsolutePath("Intermediate/PlayerCharacter_" + std::to_string(shot) + ".rgba", out);
          std::ofstream f(out, std::ios::binary);
          f.write(reinterpret_cast<const char *>(result.rawData.data()), result.rawData.size());
          f.close();
          std::printf("PLAYER CHARACTER CAPTURE %d %s\n", shot, s.clip);
          std::fflush(stdout);
          requested = false;
          frame = 0;
          if (++shot == ShotCount) {
            fixture.engine->RequestExit();
            return;
          }
          break;
        }
  }
  void OnGui() override {
    fixture.OnGui();
    if (auto *c = PrototypeMap::active; c && c->IsReady()) {
      c->GetSession()->camera->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(pose);
      c->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(pose);
      c->GetGameObject()->GetComponent<CameraComponent>()->SetVerticalFovDegrees(50);
    }
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
