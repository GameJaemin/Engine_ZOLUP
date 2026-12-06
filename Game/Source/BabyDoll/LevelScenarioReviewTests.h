#pragma once
#include "LevelScenarioTests.h"
struct LevelScenarioReviewTests final : IApplication {
  LevelScenarioTests fixture;
  bool basement = false;
  explicit LevelScenarioReviewTests(bool b1 = false) : basement(b1) {}
  int frame = 0, shot = 0;
  bool requested = false;
  Transform pose;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  void OnUpdate(const InputState &, float) override {
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("review map failed");
    auto &a = *c->GetSession();
    a.paused = true;
    a.Present(1.f / 60);
    auto &s = *a.levelScenario;
    if (basement) {
      s.chapter = 2;
      s.flags["power"] = shot >= 4;
      a.player->Teleport(s.Find("b1.landing")->transform.position);
      s.flags["ending"] = shot == 5;
      for (int n = 1; n <= 3; ++n)
        s.flags["ending.lights." + std::to_string(n)] = shot == 5;
      if(shot==6){a.ScenarioBinding("L2:0vjzctb9mrbl8")->door->Restore({false,true,1});a.StepContentGameplay(0);}
      a.RefreshScenarioVisuals();
    }
    const char *ids[] = {"L1:ul10we2moal6m", "toilet.m", "L1:lv4qmw2wxfogo",
                         "staff.door"};
    auto p = s.Find(ids[basement ? 0 : shot])->transform.position;
    Vector3 eye, target = p + Vector3{0, 20, 0};
    if (shot == 0) {
      eye = s.Find("player.start")->transform.position + Vector3{-100, 190, 70};
      target = p + Vector3{0, -30, 0};
    } else if (shot == 1)
      eye = p + Vector3{-100, 60, -300};
    else if (shot == 2) {
      eye = p + Vector3{-150, 150, -230};
      target = p + Vector3{0, 0, 0};
    } else
      eye = p + Vector3{-310, 70, -80};
    if (basement) {
      const Vector3 eyes[] = {{450, -455, -1310}, {-100, -430, -1020},
                              {-630, -1120, 350}, {-230, -1100, 430},
                              {650, -1090, 570},  {4100, -1370, 650}, {95,-1105,310}};
      const Vector3 targets[] = {{100, -500, -960},  {100, -1140, -250},
                                 {-500, -1190, 505}, {-230, -1210, 170},
                                 {795, -1175, 360},  {4100, -1550, -100}, {95,-1170,-80}};
      eye = eyes[shot];
      target = targets[shot];
    }
    const auto d = target - eye;
    auto *t = a.camera->GetGameObject()->GetComponent<TransformComponent>();
    t->SetPosition(eye);
    t->SetRotation({std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
                    std::atan2(d.x, d.z) * 57.2957795f, 0});
    a.camera->SetVerticalFovDegrees(62);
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
          Paths::GetAbsolutePath(std::string(basement
                                                 ? "Intermediate/B1Readable_"
                                                 : "Intermediate/Readable_") +
                                     std::to_string(shot) + ".rgba",
                                 out);
          std::ofstream f(out, std::ios::binary);
          f.write(reinterpret_cast<const char *>(result.rawData.data()),
                  result.rawData.size());
          f.close();
          std::printf("READABLE CAPTURE %d\n", shot);
          std::fflush(stdout);
          requested = false;
          frame = 0;
          ++shot;
          if (shot == (basement ? 7 : 4)) {
            fixture.engine->RequestExit();
            return;
          }
          break;
        }
  }
  void OnGui() override {
    fixture.OnGui();
    if (auto *c = PrototypeMap::active; c && c->IsReady()) {
      auto &a = *c->GetSession();
      a.camera->GetGameObject()
          ->GetComponent<TransformComponent>()
          ->SetTransform(pose);
      c->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(
          pose);
      c->GetGameObject()
          ->GetComponent<CameraComponent>()
          ->SetVerticalFovDegrees(62);
      // Render the actual ImGui HUD too; native scene readback excludes
      // overlays.
      a.levelScenario->cut = 0;
      a.DrawScenario();
    }
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
