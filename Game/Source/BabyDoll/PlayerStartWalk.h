#pragma once
#include "ContentAuthoring.h"
#include "GameRig.h"
#include "LevelEditorPlayComponent.h"
#include "../ThirdPerson/ThirdPersonCharacter.h"
#include "AssetManager.h"
#include "Component/BoxColliderComponent.h"
#include "Component/CameraComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include <imgui.h>

// Walk mode: a map that has only a Player Start (no BabyDoll Game, no placed
// player or walkthrough controller) can still be walked in the editor's Play
// with the third-person character (XBot: Idle/Walk/Run, the same controls as
// --third-person). The character and its camera exist only in the Play World;
// Stop discards them. Collision comes from engine BoxColliderComponents placed
// in the map (each box becomes 12 triangles, rotation included); a map without
// any BoxCollider falls back to its mesh triangles. The start drops onto the
// floor below it, and no light, fog or sky is touched.
class ThirdPersonWalkComponent;
namespace PlayerStartWalk {
inline ThirdPersonWalkComponent *active = nullptr;
}

class ThirdPersonWalkComponent final : public SceneCapture2DComponent {
public:
  ~ThirdPersonWalkComponent() override {
    character.Abandon();
    if (PlayerStartWalk::active == this)
      PlayerStartWalk::active = nullptr;
  }
  bool Begin(ThirdPersonScene scene, const Vector3 &spawn, float yaw, const ThirdPersonConfig &config,
             bool boxes) {
    auto *owner = GetGameObject();
    if (!owner || ready)
      return false;
    usesBoxes = boxes;
    triangles = scene.GetTriangleCount();
    if (!character.Attach(owner->GetWorld(), std::move(scene), spawn, yaw, config))
      return false;
    ready = true;
    firstPanel = true;
    PlayerStartWalk::active = this;
    if (auto *camera = owner->GetComponent<CameraComponent>())
      (void)camera->SetClipDistances(5.0f, 10000.0f);
    FollowCamera();
    return true;
  }
  void EndPlay() override {
    ReleaseCapture();
    character.Abandon(); // the Play World is discarded as a whole
    ready = false;
    input = {};
    if (PlayerStartWalk::active == this)
      PlayerStartWalk::active = nullptr;
    SceneCapture2DComponent::EndPlay();
  }
  void Tick(float dt) override {
    if (!ready) {
      ReleaseCapture();
      return;
    }
    if (ImGui::GetCurrentContext())
      lastTickFrame = ImGui::GetFrameCount();
    const bool hosted = LevelEditorPlay::host != nullptr;
    const auto &state = hosted ? input : GetGameObject()->GetWorld().GetInput();
    character.Update(state, dt, true);
    FollowCamera();
  }
  // Called by the editor host before the stock editor updates. Same rules as
  // the third-person game: click the image to capture the mouse, Esc releases.
  void RouteEditorInput(const InputState &raw) {
    input = {};
    if (!ready)
      return;
    for (const auto &e : raw.GetFrameEvents())
      if (e.type == KeyEventType::Pressed && e.key == Key::Escape) {
        ReleaseCapture();
        return;
      }
    if (!focused && !captured)
      return;
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput)
      return;
    input = raw;
    if (!captured)
      input.ResetMouseInput();
    if (skipMouse) {
      input.ResetMouseInput();
      skipMouse = false;
    }
  }
  void DrawPanel() {
    if (!ready)
      return;
    const bool running = lastTickFrame == ImGui::GetFrameCount();
    if (!running)
      ReleaseCapture();
    ImGui::SetNextWindowSize({1000, 680}, ImGuiCond_FirstUseEver);
    if (firstPanel) {
      ImGui::SetNextWindowFocus();
      firstPanel = false;
    }
    if (ImGui::Begin("Walk Play")) {
      focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
      ImGui::TextUnformatted(running ? "WASD walk | Shift run | Click image: mouse look | Esc release | R reset"
                                     : "Paused - use the editor Play button to resume");
      ImGui::Text("Collision: %s (%zu triangles)", usesBoxes ? "BoxCollider" : "mesh triangles (no BoxCollider)",
                  triangles);
      auto size = ImGui::GetContentRegionAvail();
      size.x = (std::max)(1.0f, size.x);
      size.y = (std::max)(1.0f, (std::min)(size.y, size.x * 9.0f / 16.0f));
      size.x = (std::min)(size.x, size.y * 16.0f / 9.0f);
      if (const auto tex = GetRenderTarget().FindTextureID()) {
        ImGui::Image(static_cast<ImTextureID>(tex), size);
        if (running && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
          captured = true;
          skipMouse = true;
          if (LevelEditorPlay::host) {
            LevelEditorPlay::host->SetCursorConfined(true);
            LevelEditorPlay::host->SetCursorVisible(false);
          }
        }
      }
      if (!focused && !captured)
        input = {};
    } else {
      focused = false;
      ReleaseCapture();
      input = {};
    }
    ImGui::End();
  }
  bool IsReady() const { return ready; }
  bool UsesBoxColliders() const { return usesBoxes; }
  Vector3 GetPlayerPosition() const { return character.GetMotor().GetPosition(); }
  const ThirdPersonCharacter &GetCharacter() const { return character; }

private:
  // The capture renders from this object's camera: mirror the character camera.
  void FollowCamera() {
    const auto *source = character.GetCamera();
    auto *owner = GetGameObject();
    auto *camera = owner ? owner->GetComponent<CameraComponent>() : nullptr;
    if (!source || !camera)
      return;
    owner->GetComponent<TransformComponent>()->SetTransform(
        source->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform());
    (void)camera->SetVerticalFovDegrees(source->GetVerticalFovDegrees());
  }
  void ReleaseCapture() {
    if (captured && LevelEditorPlay::host) {
      LevelEditorPlay::host->SetCursorConfined(false);
      LevelEditorPlay::host->SetCursorVisible(true);
    }
    captured = false;
  }
  ThirdPersonCharacter character;
  InputState input;
  std::size_t triangles = 0;
  int lastTickFrame = -1;
  bool ready = false, usesBoxes = false, captured = false, focused = false, skipMouse = false, firstPanel = true;
};

namespace PlayerStartWalk {
inline bool HasOtherPlay(const World &world) {
  for (const auto &o : world.GetGameObjects()) {
    if (o->IsPendingDestroy())
      continue;
    if (o->GetComponent<PrototypeMapComponent>() || o->GetComponent<LevelEditorPlayComponent>() ||
        o->GetComponent<LevelWalkBodyComponent>() || o->GetComponent<ThirdPersonWalkComponent>())
      return true;
    if (const auto *rig = o->GetComponent<GameRigComponent>(); rig && rig->role == "player")
      return true;
  }
  return false;
}

// Adds every blocking BoxColliderComponent as its 12 world-space triangles.
inline std::size_t AddBoxColliders(const World &world, ThirdPersonScene &scene) {
  std::size_t boxes = 0;
  for (const auto &object : world.GetGameObjects()) {
    if (object->IsPendingDestroy())
      continue;
    const auto *box = object->GetComponent<BoxColliderComponent>();
    const auto *t = object->GetComponent<TransformComponent>();
    if (!box || !t)
      continue;
    const auto preset = box->GetCollisionPresetName();
    if (preset == "NoCollision" || preset == "Trigger" || preset.find("Overlap") != std::string_view::npos)
      continue;
    const auto m = t->GetWorldMatrix();
    const auto c = box->GetLocalCenter(), h = box->GetLocalHalfExtents();
    Vector3 p[8];
    for (int i = 0; i < 8; ++i)
      p[i] = m.TransformPoint(c + Vector3{(i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z});
    // Faces as corner quads; winding does not matter (queries are two-sided).
    constexpr int faces[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
    for (const auto &f : faces) {
      scene.AddTriangle(p[f[0]], p[f[1]], p[f[2]]);
      scene.AddTriangle(p[f[0]], p[f[2]], p[f[3]]);
    }
    ++boxes;
  }
  return boxes;
}

inline bool IsInsidePlayerStart(const GameObject *object) {
  for (; object; object = object->GetParent())
    if (object->GetComponent<PlayerStartContentComponent>())
      return true;
  return false;
}

// BoxColliders when the map has any, otherwise the map's mesh triangles.
inline ThirdPersonScene BuildScene(const World &world, bool &usesBoxes) {
  ThirdPersonScene scene;
  usesBoxes = AddBoxColliders(world, scene) > 0;
  if (usesBoxes) {
    scene.Finalize();
    return scene;
  }
  std::vector<GameObject *> roots;
  for (const auto &o : world.GetGameObjects())
    if (!o->IsPendingDestroy() && !o->GetParent() && !IsInsidePlayerStart(o.get()))
      roots.push_back(o.get());
  scene.Build(roots);
  return scene;
}

// Floor under the start: the highest one at or below start + 30 cm (a start
// slightly buried in the floor rises onto it; a ceiling above is not taken),
// otherwise the nearest floor above it.
inline std::optional<float> FindFloor(const ThirdPersonScene &scene, const Vector3 &start) {
  float y = 0;
  if (scene.FindGround(start, start.y + 30.0f, -1.0e6f, y))
    return y;
  for (float bottom = start.y + 30.0f; bottom < start.y + 10000.0f; bottom += 100.0f)
    if (scene.FindGround(start, bottom + 100.0f, bottom, y)) {
      for (float lower = 0; scene.FindGround(start, y - 0.01f, bottom, lower);) // lowest in the band
        y = lower;
      return y;
    }
  return std::nullopt;
}

// The Player Start's character when it has Idle/Walk/Run clips, else XBot.
inline ThirdPersonConfig CharacterConfig(const PlayerStartContentComponent &start) {
  ThirdPersonConfig config;
  const auto &asset = start.item.visualAsset;
  if (asset.ends_with(".gltf") || asset.ends_with(".glb"))
    if (const auto model = AssetManager::Get().LoadModel(asset)) {
      int clips = 0;
      for (const auto &clip : model->animations)
        clips += clip->GetName() == config.idleClip || clip->GetName() == config.walkClip ||
                 clip->GetName() == config.runClip;
      if (clips == 3)
        config.modelPath = asset;
      else
        Log::Write(LogLevel::Info, "WalkMode",
                   asset + " has no Idle/Walk/Run clips; walking with the third-person XBot");
    }
  return config;
}

// Starts walk mode for one Player Start of a playing World. Returns true when
// the third-person character is running.
inline bool Start(PlayerStartContentComponent &start) {
  auto *owner = start.GetGameObject();
  if (!owner || start.walkAttempted)
    return false;
  auto &world = owner->GetWorld();
  if (!world.HasBegunPlay())
    return false;
  start.walkAttempted = true;
  if (HasOtherPlay(world))
    return false;
  bool boxes = false;
  auto scene = BuildScene(world, boxes);
  const Transform pose = owner->GetComponent<TransformComponent>()->GetWorldTransform();
  Vector3 spawn = pose.position;
  if (const auto floor = FindFloor(scene, spawn))
    spawn.y = *floor + 30.0f; // the character searches 25 cm below this down
  else {
    Log::Write(LogLevel::Error, "WalkMode",
               boxes ? "Player Start walk mode needs a floor: add a flat BoxColliderComponent under the Player Start"
                     : "Player Start walk mode found no floor under the Player Start");
    return false;
  }
  Transform view = pose;
  if (const auto *camera = world.GetActiveCamera())
    view = camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform();
  auto *cameraObject = world.CreateGameObject(std::string("Walk view (Player Start)"), view);
  if (!cameraObject)
    return false;
  cameraObject->AddComponent(std::make_unique<CameraComponent>());
  auto component = std::make_unique<ThirdPersonWalkComponent>();
  (void)component->SetWidth(1280);
  (void)component->SetHeight(720);
  auto *walk = static_cast<ThirdPersonWalkComponent *>(cameraObject->AddComponent(std::move(component)));
  const bool ok =
      walk && walk->Begin(std::move(scene), spawn, pose.rotation.ToEulerAngles().yaw, CharacterConfig(start), boxes);
  Log::Write(ok ? LogLevel::Info : LogLevel::Error, "WalkMode",
             ok ? std::string("Third-person walk started from the Player Start (") +
                      (boxes ? "BoxCollider" : "mesh") + " collision)"
                : std::string("Walk mode could not start"));
  if (!ok)
    world.DestroyGameObject(cameraObject);
  return ok;
}

// Called by the editor host every frame; cheap when nothing is to do.
inline void StartAll() {
  if (PrototypeMap::active || LevelEditorPlay::active || active)
    return;
  const auto starts = PlayerStartRegistry::all; // Start creates objects
  for (auto *start : starts)
    if (start->GetGameObject() && !start->walkAttempted && start->GetGameObject()->GetWorld().HasBegunPlay() &&
        Start(*start))
      return;
}
} // namespace PlayerStartWalk
