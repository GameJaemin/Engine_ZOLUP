#pragma once
#include "PlayerStartWalk.h"
#include "EditorWorldSession.h"
#include "EditorSelection.h"
#include "WorldContext.h"
#include "Viewport.h"
#include "Component/LightComponent.h"
#include "Component/AnimationComponent.h"
#include "Paths.h"
#include <format>
#include <fstream>
#include <stdexcept>

// --walk-mode-test: RenderMap.json's art and lighting plus only a Player Start
// (placed in mid-air) and two BoxColliders, in a disposable copy under
// Intermediate. RenderMap.json itself is only read and must stay unchanged.
class WalkModeTests final : public IApplication {
  class TestViewport final : public Viewport {
  public:
    InputState input;
    bool BuildGameInput(const InputState &, InputState &output) override {
      output = input;
      return true;
    }
  };
  struct LightState {
    ObjectID id;
    bool enabled;
    float intensity;
    Vector3 color;
  };

public:
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &value) override {
    engine = &value;
    LevelEditorPlay::host = engine;
    edit = &engine->CreateWorldContext();
    play = &engine->CreateWorldContext();
    session = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
    Check(Paths::GetAbsolutePath("Game/Content/Maps/RenderMap.json", source), "RenderMap path");
    original = Read(source);
    Check(!original.empty(), "read RenderMap.json");
    // Copy: the art map's objects plus a mid-air Player Start, a floor slab
    // whose top is the art floor (-86 cm) and one wall box.
    const auto end = original.rfind(']');
    Check(end != std::string::npos, "RenderMap objects array");
    const std::string added = R"(, {
  "id": "7a1d2c3e-0f41-4b5a-9c6d-1e2f3a4b5c61", "name": "Walk test Player Start",
  "prefab": "Game/Content/Prefabs/Kit/Player Start.prefab.json",
  "transform": {"position": [32.0, 250.0, 108.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}
}, {
  "id": "7a1d2c3e-0f41-4b5a-9c6d-1e2f3a4b5c62", "name": "Walk test floor collider",
  "components": [{"type": "TransformComponent", "fields": {"position": [32.0, -96.0, 108.0], "rotationQuaternion": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}},
                 {"type": "BoxColliderComponent", "fields": {"localCenter": [0.0, 0.0, 0.0], "localHalfExtents": [2000.0, 10.0, 2000.0]}}]
}, {
  "id": "7a1d2c3e-0f41-4b5a-9c6d-1e2f3a4b5c63", "name": "Walk test wall collider",
  "components": [{"type": "TransformComponent", "fields": {"position": [332.0, 64.0, 108.0], "rotationQuaternion": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}},
                 {"type": "BoxColliderComponent", "fields": {"localCenter": [0.0, 0.0, 0.0], "localHalfExtents": [10.0, 150.0, 300.0]}}]
})";
    Check(Paths::GetAbsolutePath("Intermediate/WalkMode/Maps/RenderMap_WalkTest.json", copy), "copy path");
    std::filesystem::create_directories(copy.parent_path());
    std::ofstream(copy, std::ios::binary) << original.substr(0, end) << added << original.substr(end);
    Check(session->OpenLevel(copy, selection), "editor opens the walk test copy");
    Check(session->StartPlay(selection), "editor Play");
    auto view = std::make_unique<TestViewport>();
    viewport = view.get();
    viewport->SetWorldContext(play);
    engine->AddViewport(std::move(view));
    return true;
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    viewport->input = {};
    auto &world = *play->GetWorld();
    if (frame == 1) {
      lights = Lights(world);
      Check(!lights.empty(), "RenderMap lights are in the Play world");
      Check(PlayerStartWalk::active == nullptr, "nothing walks before the host starts walk mode");
    }
    if (frame == 2) {
      PlayerStartWalk::StartAll();
      auto *c = PlayerStartWalk::active;
      Check(c && c->IsReady() && c->UsesBoxColliders(), "Player Start alone starts the third-person walk");
      Check(LevelEditorPlay::active == nullptr, "no LV01 walkthrough controller is used");
      const auto *visual = c->GetCharacter().GetVisual();
      Check(visual && visual->GetComponent<AnimationComponent>(), "animated third-person character (bear Doll)");
      const auto *camera = c->GetCharacter().GetCamera();
      Check(camera && world.GetActiveCamera() == camera, "third-person camera is the active camera");
      const auto p = c->GetPlayerPosition();
      Check(std::abs(p.y + 86.0f) < 1.0f && std::abs(p.x - 32) < 1 && std::abs(p.z - 108) < 1,
            "mid-air Player Start lands on the floor collider top (-86)");
      start = p;
      Check(SameLights(world), "walk mode adds or changes no light");
      bool boxes = false;
      const auto scene = PlayerStartWalk::BuildScene(world, boxes);
      float floor = 0;
      Check(boxes && scene.FindGround({32, 0, 400}, 0, -500, floor) && std::abs(floor + 86) < .1f &&
                scene.GetPenetration({32, -86, 400}, 26, 178).Length() < .01f &&
                scene.GetPenetration({332, -86, 108}, 26, 178).Length() > 1,
            "BoxCollider top is floor, tall BoxCollider blocks");
      PlayerStartWalk::StartAll();
      Check(PlayerStartWalk::active == c, "walk mode starts once");
    }
    if (frame >= 3 && frame < 40)
      viewport->input.PressKey(Key::W);
    if (frame == 40) {
      const auto p = PlayerStartWalk::active->GetPlayerPosition();
      Check(PrototypeMath::Distance(p, start) > 20, "W walks the player");
      Check(std::abs(p.y + 86.0f) < 1.0f, "player stays on the floor while walking");
      Check(SameLights(world), "lights unchanged after walking");
    }
    if (frame == 41) {
      session->StopPlay(selection);
      Check(PlayerStartWalk::active == nullptr && !play->GetWorld(), "Stop removes walk mode");
      // Second copy: the Player Start alone, no BoxCollider -> the art meshes.
      const std::string startOnly = R"(, {
  "id": "7a1d2c3e-0f41-4b5a-9c6d-1e2f3a4b5c64", "name": "Walk test Player Start",
  "prefab": "Game/Content/Prefabs/Kit/Player Start.prefab.json",
  "transform": {"position": [32.0, 250.0, 108.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}
})";
      const auto end = original.rfind(']');
      std::ofstream(copy, std::ios::binary) << original.substr(0, end) << startOnly << original.substr(end);
      Check(session->OpenLevel(copy, selection) && session->StartPlay(selection), "open and Play the start-only copy");
      viewport->SetWorldContext(play);
    }
    if (frame == 43) {
      PlayerStartWalk::StartAll();
      auto *c = PlayerStartWalk::active;
      Check(c && c->IsReady() && !c->UsesBoxColliders(), "no BoxCollider: walks on the mesh triangles");
      const auto p = c->GetPlayerPosition();
      Check(p.y < 240 && std::abs(p.x - 32) < 400 && std::abs(p.z - 108) < 400, "start-only copy lands on the art floor");
      Check(SameLights(*play->GetWorld()), "lights unchanged (start-only copy)");
      session->StopPlay(selection);
      Check(PlayerStartWalk::active == nullptr, "Stop removes walk mode (start-only copy)");
      Check(Read(source) == original, "RenderMap.json not modified");
      Log::Write(LogLevel::Info, "WalkModeTest",
                 std::format("PASS Player Start only / third-person bear Doll / lands on BoxCollider floor / wall blocks / W walks / lights unchanged / Stop / mesh fallback lands at y {:.1f} / RenderMap.json unchanged", p.y));
      engine->RequestExit();
      return;
    }
    if (frame == 42)
      lights = Lights(*play->GetWorld());
    if (PlayerStartWalk::active)
      PlayerStartWalk::active->RouteEditorInput(viewport->input);
    Check(frame < 600, "test timeout");
  }
  void OnGui() override {
    if (PlayerStartWalk::active)
      PlayerStartWalk::active->DrawPanel();
  }
  void OnShutdown() noexcept override {
    if (session)
      session->StopPlay(selection);
    selection.SetWorld(nullptr);
    session.reset();
    if (play)
      play->SetWorld(nullptr);
    if (edit)
      edit->SetWorld(nullptr);
    LevelEditorPlay::host = nullptr;
  }

private:
  static void Check(bool ok, const char *message) {
    if (!ok)
      throw std::runtime_error(std::string("Walk mode test: ") + message);
  }
  static std::string Read(const std::filesystem::path &path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
  }
  static std::vector<LightState> Lights(const World &world) {
    std::vector<LightState> result;
    for (const auto &o : world.GetGameObjects())
      for (const auto &c : o->GetComponents())
        if (const auto *l = dynamic_cast<const LightComponent *>(c.get()))
          result.push_back({o->GetObjectID(), l->IsEnabled(), l->GetIntensity(), l->GetColor()});
    return result;
  }
  bool SameLights(const World &world) const {
    const auto now = Lights(world);
    if (now.size() != lights.size())
      return false;
    for (std::size_t i = 0; i < now.size(); ++i)
      if (now[i].id != lights[i].id || now[i].enabled != lights[i].enabled ||
          now[i].intensity != lights[i].intensity || PrototypeMath::Distance(now[i].color, lights[i].color) > 0)
        return false;
    return true;
  }
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> session;
  EditorSelection selection;
  TestViewport *viewport = nullptr;
  std::filesystem::path source, copy;
  std::string original;
  std::vector<LightState> lights;
  Vector3 start{};
  int frame = 0;
};
