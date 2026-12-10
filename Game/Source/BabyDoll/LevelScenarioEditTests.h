#pragma once
#include "Component/DirectionalLightComponent.h"
#include "Component/SkyLightComponent.h"
#include "LevelScenarioTests.h"

// Render the saved edit World without constructing the gameplay session.
// Also verify that authoring lighting is confined to that World across
// Play/Stop.
struct LevelScenarioEditTests final : IApplication {
  struct ReviewViewport final : Viewport {
    bool BuildSceneView(SceneView &view) override {
      view.camera.position = {0, 2600, -2400};
      view.camera.rotation = Quaternion::CreateFromEulerAngles({47, 0, 0});
      view.camera.verticalFovDegrees = 55;
      view.camera.nearClipDistance = 5;
      view.camera.farClipDistance = 10000;
      return true;
    }
  };
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> editor;
  TextureRenderTarget2D target;
  int frame = 0;
  bool startingPlay = false;
  bool UsesGui() const noexcept override { return true; }
  static bool PreviewLights(World &world, bool expected) {
    for (auto &object : world.GetGameObjects())
      if (object->GetComponent<PrototypeEditorPreviewComponent>()) {
        auto *ambient = object->GetComponent<SkyLightComponent>();
        auto *sun = object->GetComponent<DirectionalLightComponent>();
        return ambient && sun && ambient->IsEnabled() == expected &&
               sun->IsEnabled() == expected;
      }
    return false;
  }
  bool OnInitialize(Engine &e) override {
    engine = &e;
    PrototypeMap::host = &e;
    edit = &e.CreateWorldContext();
    play = &e.CreateWorldContext();
    editor = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
    std::filesystem::path path;
    Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", path);
    LevelScenarioTests::Check(editor->OpenLevel(path, selection),
                              "open actual saved edit World");
    LevelScenarioTests::Check(PreviewLights(*edit->GetWorld(), true),
                              "graybox lighting is enabled before Play");
    LevelScenarioTests::Check(
        target.Initialize(L"BabyDoll.EditGraybox.Tests", 1280, 720),
        "edit render target");
    auto view = std::make_unique<ReviewViewport>();
    view->SetWorldContext(edit);
    view->SetRenderTarget(&target);
    e.AddViewport(std::move(view));
    return true;
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    if (startingPlay) {
      if (!play->GetWorld()->HasBegunPlay())
        return;
      LevelScenarioTests::Check(PreviewLights(*play->GetWorld(), false),
                                "preview lighting is disabled only in Play");
      if (PrototypeMap::active)
        PrototypeMap::active->Prepare();
      LevelScenarioTests::Check(
          PrototypeMap::active && PrototypeMap::active->IsReady(),
          "game still initializes with authoring lights disabled");
      editor->StopPlay(selection);
      LevelScenarioTests::Check(PreviewLights(*edit->GetWorld(), true),
                                "Stop preserves edit World lighting");
      engine->RequestExit();
      return;
    }
    if (frame == 24) {
      Hakko::DataHub::RTB_ReadbackTexture request{};
      request.texId = target.FindTextureID();
      Hakko::DataHub::SendRTB(request);
    }
    if (frame > 24)
      for (auto &result : Hakko::DataHub::ReadbackResultList)
        if (result.texId == target.FindTextureID() &&
            result.rawData.size() == 1280 * 720 * 4) {
          std::filesystem::path path;
          Paths::GetAbsolutePath("Intermediate/LevelScenario_EditGraybox.rgba",
                                 path);
          std::ofstream out(path, std::ios::binary);
          out.write(reinterpret_cast<const char *>(result.rawData.data()),
                    result.rawData.size());
          out.close();
          std::size_t visible = 0;
          for (std::size_t i = 0; i < result.rawData.size(); i += 4) {
            const int r = std::to_integer<unsigned char>(result.rawData[i]),
                      g = std::to_integer<unsigned char>(result.rawData[i + 1]),
                      b = std::to_integer<unsigned char>(result.rawData[i + 2]);
            if (r > 40 && std::abs(r - g) < 12 && std::abs(r - b) < 12)
              ++visible;
          }
          LevelScenarioTests::Check(
              visible > 1280 * 720 / 10,
              "edit render contains readable gray geometry");
          LevelScenarioTests::Check(editor->StartPlay(selection),
                                    "start actual editor Play clone");
          startingPlay = true;
          return;
        }
    if (frame > 300)
      throw std::runtime_error("Edit graybox readback timeout");
  }
  void OnShutdown() noexcept override {
    if (editor) {
      editor->StopPlay(selection);
      editor.reset();
    }
    selection.SetWorld(nullptr);
    target.Shutdown();
    PrototypeMap::active = nullptr;
    PrototypeMap::host = nullptr;
  }
};
