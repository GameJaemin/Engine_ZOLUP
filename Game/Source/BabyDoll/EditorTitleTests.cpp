#include "EditorTitleTests.h"
#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "Prefab/Prefab.h"
#include "CheckpointWriter.h"
#include "ContentSceneState.h"
#include "EditorSelection.h"
#include "EditorWorldSession.h"
#include "Engine.h"
#include "IApplication.h"
#include "LevelScenario.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "PrototypeMapComponent.h"
#include "WorldContext.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <stdexcept>

struct EditorTitleTests final : IApplication {
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> editor;
  int frame = 0;
  Vector3 spawn;
  bool haveSpawn = false;
  bool compactChecked = false;
  bool UsesGui() const noexcept override { return true; }
  void OnGui() override {
    if (auto *map = PrototypeMap::active; map && map->IsReady())
      map->DrawPanel();
  }
  static void Check(bool ok, const char *message) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", message);
    if (!ok)
      throw std::runtime_error(message);
  }
  bool OnInitialize(Engine &value) override {
    engine = &value;
    PrototypeMap::host = engine;
    edit = &engine->CreateWorldContext();
    play = &engine->CreateWorldContext();
    editor = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
    std::filesystem::path path;
    Check(Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json",
                                 path) &&
              editor->OpenLevel(path, selection),
          "editor opens Map_Prototype for editing");
    Check(!PrototypeMap::active,
          "opening the editor map does not start gameplay");
    // A Title Camera dropped into the map frames the title (not saved).
    const auto titleKit = AssetManager::Get().LoadPrefab(
        "Game/Content/Prefabs/Kit/Title Camera.prefab.json");
    Check(titleKit != nullptr, "Title Camera kit prefab loads");
    Transform pose;
    pose.position = {123, 456, -789};
    pose.rotation = Quaternion::CreateFromEulerAngles({.pitch = 12, .yaw = 35});
    pose.scale = {2, 2, 2};
    Check(InstantiatePrefab(*edit->GetWorld(), *titleKit,
                            {.name = std::string(TitleCameraName),
                             .transform = pose}) != nullptr,
          "Title Camera can be placed in the editing map");
    Check(editor->StartPlay(selection),
          "editor toolbar Play creates the map Play copy");
    return true;
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    auto *map = PrototypeMap::active;
    if (!map) {
      Check(frame < 10, "Play creates the map runner");
      return;
    }
    map->PrepareForEditorPlay();
    Check(map->IsReady(), "editor Play prepares the native game session");
    auto &app = *map->GetSession();
    if (!haveSpawn) {
      spawn = app.player->GetPosition();
      haveSpawn = true;
    }
    InputState movement;
    movement.PressKey(Key::S);
    movement.PressKey(Key::W);
    app.OnUpdate(movement, 1.f / 60);
    if (frame == 3) {
      map->fullscreenPlay = false;
      map->resetPlayLayout = true;
    }
    if (frame == 4) {
      CheckPresentation(*map, app);
      compactChecked = true;
      map->fullscreenPlay = true;
      app.playerUi->resolution = 1;
    }
    if (frame < 5)
      return;
    Check(compactChecked,
          "compact editor Play size was checked before expanding");
    CheckPresentation(*map, app);
    Check(map->GetWidth() <= 1280 && map->GetHeight() <= 720,
          "selected 720p Game view fits the editor without upscaling its UI");
    Check(!map->standaloneGame && app.world.get() == play->GetWorld(),
          "title runs inside the editor-owned Play world");
    Check(app.StartScreenOpen() && app.paused && !app.captured &&
              app.levelScenario->time == 0 &&
              (app.player->GetPosition() - spawn).Length() < .001f,
          "editor Play waits at the title without advancing story or moving "
          "player");
    CheckTitleCamera(app);
    // Do not write a checkpoint during the automated Start action.
    auto writer = std::move(app.checkpointWriter);
    app.playerUi->selected = app.HasSavedRun() ? 1 : 0;
    InputState start;
    start.PressKey(Key::Enter);
    app.OnUpdate(start, 1.f / 60);
    app.checkpointWriter = std::move(writer);
    Check(!app.paused && app.captured && app.playerUi->transition > 0,
          "Start leaves the editor Play title through the normal camera "
          "transition");
    editor->StopPlay(selection);
    Check(!PrototypeMap::active && !play->GetWorld() && edit->GetWorld(),
          "Stop returns to the editing world without a running title");
    engine->RequestExit();
  }
  static constexpr const char *TitleCameraName = "Test Title Camera";
  void CheckTitleCamera(BabyDollApplication &app) {
    GameObject *placed = nullptr;
    for (const auto &object : play->GetWorld()->GetGameObjects())
      if (object->GetName() == TitleCameraName)
        placed = object.get();
    Check(placed != nullptr, "Play copy keeps the placed Title Camera");
    const auto want =
        placed->GetComponent<TransformComponent>()->GetWorldTransform();
    const auto got = app.camera->GetGameObject()
                         ->GetComponent<TransformComponent>()
                         ->GetWorldTransform();
    const auto forward = [](const Quaternion &q) {
      return Matrix4x4::CreateFromQuaternion(q).TransformPoint({0, 0, 1});
    };
    const Vector3 wantForward = forward(want.rotation),
                  gotForward = forward(got.rotation);
    Check((got.position - want.position).Length() < .5f &&
              wantForward.Dot(gotForward) > .9999f,
          "title camera uses the placed Title Camera's position and facing "
          "(scale ignored)");
    std::vector<GameObject *> nodes{placed};
    bool hidden = true;
    for (std::size_t n = 0; n < nodes.size(); ++n) {
      if (auto *mesh = nodes[n]->GetComponent<StaticMeshComponent>())
        hidden = hidden && !mesh->GetStaticMesh();
      for (auto *child : nodes[n]->GetChildren())
        nodes.push_back(child);
    }
    Check(hidden && nodes.size() > 1,
          "Title Camera gizmo meshes are hidden in Play");
  }
  static void CheckPresentation(PrototypeMapComponent &map,
                                BabyDollApplication &app) {
    const auto scale = ImGui::GetIO().DisplayFramebufferScale;
    const auto &r = app.nativeUiRect;
    const auto width = std::lround(r[2] * (std::max)(1.f, scale.x));
    const auto height = std::lround(r[3] * (std::max)(1.f, scale.y));
    Check(width >= 320 && height >= 180 && map.GetWidth() == width &&
              map.GetHeight() == height &&
              map.GetRenderTarget().GetWidth() == width &&
              map.GetRenderTarget().GetHeight() == height,
          "editor Play capture matches the displayed physical pixels after "
          "resizing");
  }
  void OnShutdown() noexcept override {
    if (editor)
      editor->StopPlay(selection);
    selection.SetWorld(nullptr);
    editor.reset();
    if (play)
      play->SetWorld(nullptr);
    if (edit)
      edit->SetWorld(nullptr);
    PrototypeMap::host = nullptr;
  }
};
int RunEditorTitleTests(Engine &engine) {
  EditorTitleTests app;
  try {
    return engine.Run(app);
  } catch (...) {
    app.OnShutdown();
    throw;
  }
}
