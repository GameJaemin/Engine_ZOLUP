#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "PropAnimationComponent.h"
#include "ConditionGlowComponent.h"
#include "LightStageComponent.h"
#include "EmergencyBeaconComponent.h"
#include "CardReaderComponent.h"
#include "ScreenVideoComponent.h"
#include "CameraCeilingComponent.h"
#include "LureMotion.h"
#include "MinigameDifficulty.h"
#include "PlayerUi.h"
#include "Paths.h"
#include <filesystem>
#include "GameRig.h"
#include "ObjectSoundAuthoring.h"
#include "ObjectSoundRings.h"
#include "ScenarioPerformance.h"
#include "BabyDollOnline.h"
#include "ContentSceneState.h"
#include "ScenarioOverlapTriggers.h"
#include "InteractionOverlaps.h"
#include "CheckpointWriter.h"

#include "HeartComponent.h"
#include "HearingComponent.h"
#include "OrbitCameraComponent.h"
#include "ThirdPersonCameraAuthoring.h"
#include "PlayerMoveComponent.h"
#include <random>
#include "PoseAnimatorComponent.h"
#include "StitchBrainComponent.h"
#include "RearCameraComponent.h"
#include "ProximityLightComponent.h"
#include "CaughtCameraComponent.h"
#include "VoxelDollComponent.h"
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "StitchVisualComponent.h"

#include "AssetManager.h"
#include "Animation/Sequence.h"
#include "Camera/CameraViewInfo.h"
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/ExponentialHeightFogComponent.h"
#include "Component/LightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/SequencePlayerComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/SkinComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Physics/JoltPhysicsScene.h"
#include "Prefab/Prefab.h"
#include "Renderer/Material.h"
#include "Renderer/RenderScene.h"
#include "Texture/Texture2D.h"
#include "World.h"

#include <imgui.h>
#include <rapidjson/document.h>

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <string_view>

#include "LayerNavigation.h"
#include "PatrolRouteAuthoring.h"
#include "BeltPath.h"
// Independently compiled game-only scenario adapter.
// State/rules live in LevelScenario.h; all presentation is replaceable
// ImGui/scene content.
ContentGameplayBinding *
BabyDollApplication::ScenarioBinding(const std::string &id) {
  for (auto &b : contentScene->gameplay)
    if (b.item.designID == id)
      return &b;
  return nullptr;
}
bool BabyDollApplication::ScenarioContains(const ContentItem &item,
                                           const Vector3 &p) const {
  Matrix4x4 inverse;
  if (!item.transform.ToMatrix().GetAffineInverse(inverse))
    return false;
  const Vector3 q = inverse.TransformPoint(p);
  return std::abs(q.x) <= item.halfExtents.x &&
         std::abs(q.y) <= item.halfExtents.y &&
         std::abs(q.z) <= item.halfExtents.z;
}
bool BabyDollApplication::ScenarioLooking(const ContentItem &target) const {
  CameraViewInfo view;
  if (!levelScenario || !camera || !player || !camera->GetCameraViewInfo(view))
    return false;
  const Vector3 point = target.transform.position;
  const Vector2 canvas = interactionPrompt.CanvasSize();
  Vector2 p;
  if (!view.ProjectWorldToScreen(point, canvas, p))
    return false; // behind the camera
  // 0 is the screen center, 1 the edge.
  const float radius = levelScenario->Tune("lookScreenRadius", .5f);
  if (std::abs(p.x / canvas.x * 2 - 1) > radius ||
      std::abs(p.y / canvas.y * 2 - 1) > radius)
    return false;
  const auto hit = world->GetPhysicsScene().Raycast(
      view.position, point, CollisionChannel::Pawn, player->GetGameObject());
  return !hit || ScenarioContains(target, hit->pointCm);
}
bool BabyDollApplication::ScenarioCondition(const std::string &text) const {
  if (!levelScenario)
    return false;
  auto &s = *levelScenario;
  for (auto token : LevelDesign::Split(text, ',')) {
    if (token.empty())
      continue;
    bool negate = token[0] == '!';
    if (negate)
      token.erase(0, 1);
    bool value = false;
    if (token == "chasing")
      value = brain->GetState() == StitchState::Chase;
    else if (token.starts_with("fired:"))
      value = s.fired.contains(token.substr(6));
    else if (token.starts_with("chapter:"))
      value = token.substr(8) == std::to_string(s.chapter);
    else if (token.starts_with("monsterInside:")) {
      auto *room = s.Find(token.substr(14));
      value =
          room && s.visible && ScenarioContains(*room, brain->GetPosition());
    } else if (token.starts_with("shutterClosed:")) {
      const auto it=s.shutters.find(token.substr(14));
      value=it!=s.shutters.end() && it->second.closed && !it->second.broken;
    } else if (token.starts_with("doorOpen:")) {
      // The door itself stands open (player, Stitch or script opened it), not
      // broken. Drives a door art's open clip (PropAnimation).
      const std::string id = token.substr(9);
      const auto found = std::find_if(contentScene->gameplay.begin(), contentScene->gameplay.end(),
                                      [&](const auto &b) { return b.door && b.item.designID == id; });
      value = found != contentScene->gameplay.end() && found->door->state.targetOpen &&
              !found->door->state.broken && !found->destroyed;
    } else if (token.starts_with("playerInside:")) {
      auto *room = s.Find(token.substr(13));
      value = room && ScenarioContains(*room, player->GetPosition());
    } else if (token.starts_with("looking:")) {
      auto *target = s.Find(token.substr(8));
      value = target && ScenarioLooking(*target);
    } else
      value = s.Flag(token);
    if (value == negate)
      return false;
  }
  return true;
}
void BabyDollApplication::ScenarioEvent(const std::string &event,
                                        const std::string &target) {
  if (!levelScenario)
    return;
  auto &s = *levelScenario;
  for (const auto &item : contentScene->document.items) {
    if (!genericContentMode && s.chapter == 1 && item.designID.starts_with("TRG02"))
      continue;
    if (!genericContentMode && s.chapter == 2 && item.designID.starts_with("TRG01"))
      continue;
    // mistake: the player made a wrong step (mistake sound) while standing in
    // this volume (TRG01_05 hall: a slip while Stitch smashes the radio).
    // Its target is ignored; the volume is the filter.
    const bool mistake = event == "mistake";
    if (!item.enabled || s.Flag("disabled:"+item.designID) || item.triggerEvent != event ||
        (!mistake && !item.triggerTarget.empty() && item.triggerTarget != target) ||
        (mistake && !ScenarioContains(item, player->GetPosition())) ||
        !ContentRootActive(item))
      continue;
    if (item.triggerOnce && s.fired.contains(item.designID))
      continue;
    if (!ScenarioCondition(item.triggerCondition))
      continue;
    if(s.runs.size()>=256)return;
    s.fired.insert(item.designID);
    s.runs.push_back(
        {item.designID, LevelDesign::Split(item.triggerActions, '\n')});
    s.runs.back().origin = item.designID;
    Log::Write(LogLevel::Info, "LevelScenario", "run " + item.designID + " (" + event + " " + target + ")");
  }
}
bool BabyDollApplication::ContentRootActive(const ContentItem &item) const {
  const auto it = contentScene->runtimeRoots.find(item.id);
  if (it == contentScene->runtimeRoots.end())
    return true;
  const GameObject *root = world->FindGameObject(it->second);
  return !root || root->IsActiveInHierarchy();
}
void BabyDollApplication::UpdateDevContentFolders() {
  const int state = (guideLightsEnabled ? 1 : 0) | (readImageManualEnabled ? 2 : 0);
  if (state == devContentFolderState)
    return;
  devContentFolderState = state;
  for (const auto &obj : world->GetGameObjects()) {
    const auto &folder = obj->GetFolderPath();
    if (folder == "Gameplay/Guide Lights")
      obj->SetActive(guideLightsEnabled);
    else if (folder == "Gameplay/Instruction Manual/Read Image")
      obj->SetActive(readImageManualEnabled);
    else if (folder == "Gameplay/Instruction Manual/Plain")
      obj->SetActive(!readImageManualEnabled);
  }
}
bool BabyDollApplication::InitializeScenario() {
  scenarioOverlaps.reset();
  interactionOverlaps.reset();
  interactionLatch = {};
  levelScenario = std::make_unique<LevelScenario>();
  scenarioEnvironmentDefaults.clear();
  b1LightPhase = -1;
  devContentFolderState = -1;
  floorFogChapter = 0; // the fogs keep their state: ApplyFloorFog sets them again for the chapter
  levelTransition = {};
  endingBlackout = endingBlackoutSeconds = 0; // a reopened map starts lit
  auto &s = *levelScenario;
  s.Bind(contentScene->document);
  // A floor map needs only its own chapter's anchors (1F: start and Stitch;
  // B1F: arrival, landing and the belt). The combined map needs all of them.
  if(!genericContentMode)for (auto id : {"player.start", "monster.1", "monster.2", "b1.start",
                  "b1.landing", "belt.start", "belt.finish"})
    if (std::string_view key = id; !(key == "player.start" || key == "monster.1" ? MapHasChapter(1) : MapHasChapter(2))) continue;
    else if (!s.Find(id)) {
      Log::Write(LogLevel::Error, "LevelScenario",
                 std::string("Missing required placement ") + id);
      return false;
    }
  std::filesystem::path rulesPath;
  if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/LevelDesign/Rules.json",
                              rulesPath))
    return false;
  std::ifstream rulesFile(rulesPath);
  std::string rulesText((std::istreambuf_iterator<char>(rulesFile)), {});
  rapidjson::Document rules;
  rules.Parse(rulesText.c_str());
  if (rules.HasParseError() || !rules.IsObject())
    return false;
  for (auto it = rules.MemberBegin(); it != rules.MemberEnd(); ++it)
    if (std::string(it->name.GetString()) != "version") {
      if (!it->value.IsNumber() || !std::isfinite(it->value.GetDouble()) ||
          it->value.GetDouble() <= 0 || it->value.GetDouble() > 10000)
        return false;
      s.tuning[it->name.GetString()] = it->value.GetFloat();
    }
  for(const auto& [key,value]:nativeRuleOverrides)s.tuning[key]=value;
  config.floorHeights.clear();
  for (auto &p : space.groundPatches)
    config.floorHeights.push_back(p.startHeight);
  std::sort(config.floorHeights.begin(), config.floorHeights.end());
  // A storey, not every walkable top: a raised stage or platform (the 1F photo
  // zone stage, 22 cm) stays on the floor below it. Counted as its own floor
  // it put everything above 22 cm on "another floor" (the glass elevator door
  // Stitch must open, sounds, lamps).
  config.floorHeights.erase(
      std::unique(config.floorHeights.begin(), config.floorHeights.end(),
                  [](float lower, float upper) { return upper - lower < 150.0f; }),
      config.floorHeights.end());
  // Prototype.json values the map's GameRulesComponent edits under the same key
  // (heart, sound, step rhythm, AI timing, hiding, camera, rear CCTV, caught).
  for (const auto &field : PrototypeTuningFields())
    if (field.editorLabel)
      if (auto it = s.tuning.find(field.key); it != s.tuning.end())
        config.*field.member = it->second;
  if (config.linkCalmToHideSuspicion)
    config.calmTime = config.hideSuspicionTime;
  config.maxSpeed = s.Tune("runSpeed", 680);
  config.minimumWalkSpeed = s.Tune("minimumWalkSpeed", 200);
  config.patrolSpeed = s.Tune("patrol1", 170);
  config.chaseSpeed = s.Tune("chase1", 400);
  config.suspiciousSpeed = s.Tune("investigate1", config.chaseSpeed);
  // Keep the map clearance: native traversal fails at 30cm (player) / 60cm (Stitch).
  config.monsterRadius = s.Tune("monsterRadius", 28);
  config.playerRadius = s.Tune("playerRadius", 28);
  config.lureDuration = s.Tune("lureDuration",10);
  orbit->SetFixedBlendSeconds(s.Tune("fixedCamBlendTime",.5f));
  if(!stitchVisual->ConfigureOpening(s.Tune("tentacleOpenStartDistance",1500),s.Tune("tentacleOpenFullDistance",650),s.Tune("tentacleOpenSpeed",.9f),s.Tune("tentacleCloseSpeed",.55f))){Log::Write(LogLevel::Error,"LevelScenario","촉수 수치에서 열리기 시작 거리는 완전히 열리는 거리보다 커야 한다");return false;}
  config.lureDistance = s.Tune("lureDistance", s.Tune("lureSpeed", 50) * config.lureDuration);
  space.navigationCell = s.Tune("navigationCell", 20);
  if (std::string error; !ValidatePrototypeConfig(config, error)) {
    Log::Write(LogLevel::Error, "LevelScenario",
               "게임 설정 · 공통 수치(GameRulesComponent): " + error);
    return false;
  }
  exitGoalEnabled = false;
  hearing->SetSoundSpace(&space);
  for (auto &b : contentScene->gameplay) {
    if(b.item.behavior==ContentBehavior::Lure){b.item.mechanismSeconds=b.item.role=="radio"?s.Tune("radioCrackleSeconds",3.2f)+s.Tune("radioDuration",10):config.lureDuration;b.item.mechanismRadius=s.Tune("lureRadius",4500);}
    if (b.door) {
      const bool open = b.item.triggerCondition == "열림";
      b.door->Restore({b.item.initiallyLocked && b.door->keyID != 0, open,
                       open ? 1.f : 0.f});
    }
  }
  // Source geometry is authoritative. Low passage volumes reject the 296cm
  // creature and the standing player (120cm): only the crawl action (75cm)
  // passes. One 1F link is a cabinet the player may also walk into.
  for (const auto &item : contentScene->document.items) {
    if (item.soundPassThrough)
      for (auto &o : space.obstacles) {
        auto c = (o.minimum + o.maximum) * .5f;
        if ((c - item.transform.position).Length() < 2)
          o.blocksSound = false;
      }
    if (item.role == "passage")
      space.obstacles.push_back(
          {item.transform.position -
               Vector3{item.halfExtents.x, 150, item.halfExtents.z},
           item.transform.position +
               Vector3{item.halfExtents.x, 150, item.halfExtents.z},
           true, false,
           item.designID != "L1:tnnifsh3oe1tb" ? 90.f : 140.f,
           false});
    if (item.role == "shutter")
      s.shutters[item.designID] = {};
  }
  for (auto &b : contentScene->gameplay)
    if ((b.door || b.table >= 0 || b.item.breakable) &&
        b.obstacle < space.obstacles.size())
      space.obstacles[b.obstacle].navigationDynamic = true;
  config.cameraDistance = s.Tune("cameraDistance", 430);
  config.runningCameraDistance = s.Tune("runningCameraDistance", 560);
  config.cameraShoulder = s.Tune("cameraShoulder", 35);
  // The placed character's own camera (Player prefab) wins over GameRules.
  if (const auto *view = playerObject ? playerObject->GetComponent<ThirdPersonCameraComponent>() : nullptr)
    view->Apply(config);
  orbit->Reset(player->GetPosition() + Vector3{0, config.cameraAimHeight, 0}, playerStartYaw,
               config);
  // Game start: either foot (S or .) may take the first step. The random
  // first-foot rule applies only to restarts after being caught.
  player->ResetFootOrder();
  if (!scenarioAssistVisual)
    scenarioAssistVisual = GameRig::FindPart(playerObject, "Chick assist cap");
  if (!scenarioAssistVisual)
    scenarioAssistVisual = RigBox("Chick assist cap", {0, 145, 0}, {58, 20, 50},
                                  "Game/Content/BabyDoll/Materials/Rig/ChickCap.material.json", playerVisual);
  // Prepare grids during level loading, not during the first late chase.
  // Dynamic door/prop changes invalidate routes without rebuilding these grids.
  // Level_Main keeps B1F 3000 cm below 1F: prepare both floors there.
  for (float floor : config.floorHeights)
    if (floor >= -1280 || SplitFloorsByHeight()) {
      auto navigation =
          LayerNavigation::AgentFloor(space, floor, config.monsterRadius);
      if (!navigation.groundPatches.empty())
        (void)LayerNavigation::Get(navigation, config.monsterRadius, 296);
    }
  // The objective guide routes the player over the whole map with the same grid.
  if (!space.groundPatches.empty())
    (void)LayerNavigation::Get(space, config.playerRadius, config.playerHeight);

  if(genericContentMode){s.visible=monsterPlaced;s.scriptMonster=false;aiEnabled=monsterPlaced;brain->Reset(monsterStart);s.objective="주변을 살펴보세요";}
  else {aiEnabled = false;monsterPlaced = false;brain->Reset(MapHasChapter(1) ? s.Find("monster.1")->transform.position : monsterStart);s.visible = false;}
  if (!InitializeScenarioStitches()) return false;
  if (!genericContentMode && !ValidateStitchAccess()) return false;
  if (!genericContentMode && !MapHasChapter(1)) EnterBasementChapter();
  scenarioOverlaps = std::make_unique<ScenarioOverlapTriggers>(*world);
  if (!scenarioOverlaps->Initialize(contentScene->document, player->GetPosition(),
                                     &contentScene->placedRoots)) {
    scenarioOverlaps.reset();
    return false;
  }
  ScenarioEvent("start");
  interactionOverlaps = std::make_unique<InteractionOverlaps>(*world);
  if (!interactionOverlaps->Initialize(contentScene->document, contentScene->runtimeRoots, scenarioOverlaps->PlayerProbe()))
    return false;
  interactionOverlaps->Synchronize(player->GetPosition());
  RefreshScenarioVisuals();
  checkpoint.scenarioState = s.Encode();
  return true;
}
void BabyDollApplication::ApplyFirstFootRule() {
  if (!levelScenario || onlineMode || !PlayerMoveComponent::randomFirstFoot)
    return;
  std::random_device device;
  player->RequireFirstFoot(static_cast<int>(device() & 1u));
}
void BabyDollApplication::CloseScenarioRead() {
  auto &s = *levelScenario;
  auto id = s.readID;
  if (s.mini.mode == "pamphlet" || s.mini.mode == "sign" || s.mini.mode == "map")
    audio.PlayInterface("paper_close"); // 읽기 창이 닫히는 순간(일시정지 판정과 무관하게 들리게)
  s.readID.clear();
  s.mini.mode.clear();
  ScenarioEvent("readClose", id);
  SetCaptured(true);
}

bool BabyDollApplication::ScenarioMapPaused() const {
  // Local only: online the host clock keeps both PCs in step.
  if (!levelScenario || levelScenario->readID.empty() || OnlineActive())
    return false;
  const auto &mode = levelScenario->mini.mode;
  return (mode == "pamphlet" || mode == "sign" || mode == "map") &&
         levelScenario->Tune("mapViewPause", 1) > .5f;
}

int BabyDollApplication::ScenarioDoorBreakKnocks(const DoorComponent &door) const {
  const auto &s = *levelScenario;
  return door.BreakKnocks(int(s.Tune("normalDoorBreakCount", 2) + .5f),
                          int(s.Tune("reinforcedDoorBreakCount", 10) + .5f));
}
void BabyDollApplication::ScenarioBreak(const std::string &id) {
  auto &s = *levelScenario;
  s.flags["broken:" + id] = true;
  Vector3 at = player->GetPosition();
  // Radios and lure dolls sound their own "Break" row (Config/ObjectSounds.json
  // radio/lure -> Config/AudioCues.json radio_break/lure_break, or the
  // object's authored sound rows); everything else keeps the fracture cue.
  std::string soundKind;
  if (auto *b = ScenarioBinding(id)) {
    // A lure breaks where it lies now (it may have been carried and dropped).
    at = b->item.behavior == ContentBehavior::Lure ? b->lurePosition : b->item.transform.position;
    // Stitch's arm lands on what he breaks (radio, duck, door, shutter):
    // the camera thuds. A scripted break far from him does not.
    if (PrototypeMath::Distance(brain->GetPosition(), at) <= 300)
      StitchImpactShake(at);
    if (b->item.role == "radio")
      soundKind = "radio";
    else if (b->item.behavior == ContentBehavior::Lure)
      soundKind = "lure";
    if (!soundKind.empty() && b->destroyed)
      return; // already broken: no second crash
    b->destroyed = true;
    if (b->door) {
      // v5 5.1.3: a broken door stays open for good (no close, no use, no
      // sound or path blocking); its mesh hides with destroyed.
      b->door->Break();
    }
    if (b->table >= 0) {
      tables[b->table]->Break();
      ApplyTableVisuals();
      if (occupiedTable == b->table)
        LeaveTable(true);
    }
    if (b->obstacle < space.obstacles.size())
      space.obstacles[b->obstacle].enabled = false;
    if (!soundKind.empty()) {
      objectSounds->Trigger(b->item.id, soundKind, "Break", at);
      return;
    }
    // 문·셔터는 부수고 들어오는 소리, 바리케이드는 박스·유리·판자가 무너지는 소리.
    if (b->door) {
      PlayReplicatedCue("door_break", at);
      return;
    }
    if (id.find("barricade") != std::string::npos) {
      PlayReplicatedCue("barricade_break", at);
      return;
    }
  }
  PlayReplicatedCue("table_break", at);
}
// repair|<id>: undoes break|<id>. A "restart" trigger uses it to replay a
// scripted break the checkpoint was saved after (the B1 doll-room door).
void BabyDollApplication::ScenarioRepair(const std::string &id) {
  auto &s = *levelScenario;
  s.flags.erase("broken:" + id);
  auto *b = ScenarioBinding(id);
  if (!b)
    return;
  b->destroyed = false;
  if (b->door) {
    b->door->Restore({b->item.role == "shutter", false, 0.f});
    if (b->item.role == "shutter") {
      auto &sh = s.shutters[id];
      sh.closed = true;
      sh.broken = false;
      sh.bash = 0;
    }
  }
  if (b->obstacle < space.obstacles.size())
    space.obstacles[b->obstacle].enabled = true;
}
// The scenario does not step while the respawn waits for a key, so the
// leading repair|/spawn| lines of the "restart" runs (from firstRun on) apply
// here at once: the door and Stitch are in place on the waiting screen. A
// knock| right after leaves him already raising his arm at the door; the knock
// line itself still runs once play resumes.
void BabyDollApplication::ApplyRestartPrelude(std::size_t firstRun) {
  auto &s = *levelScenario;
  for (std::size_t index = firstRun; index < s.runs.size(); ++index) {
    auto &run = s.runs[index];
    for (; run.next < run.lines.size(); ++run.next) {
      const auto args = LevelDesign::Split(run.lines[run.next]);
      if (args.size() < 2)
        break;
      if (args[0] == "repair")
        ScenarioRepair(args[1]);
      // 재시작 트리거가 flag|doll.alarm|1 처럼 플래그로 시작하면 여기서 멈춰 repair|가
      // 키 입력 뒤에야 돌았다(인형창고 강화문이 대기 화면에서 안 보임). 부수 동작이 없는
      // 플래그는 바로 넣고, chase·head.severed처럼 스티치를 바꾸는 플래그는 실행 때 둔다.
      else if (args[0] == "flag" && args[1] != "chase" && args[1] != "head.severed")
        s.flags[args[1]] = args.size() < 3 || args[2] != "0";
      else if (args[0] == "spawn" && args[1] != "trigger" && args[1] != "player") {
        const auto *at = s.Find(args[1]);
        if (!at)
          break;
        brain->Reset(at->transform.position);
        s.visible = true;
        s.flags["monster.active"] = true;
        s.scriptMonster = true;
      } else
        break;
    }
    // 대사·목표 줄 뒤의 knock|도 문 앞에서 팔을 든 자세로 기다리게 한다(그 줄들은 실행 때 돈다).
    std::size_t peek = run.next;
    while (peek < run.lines.size() &&
           (run.lines[peek].starts_with("say|") || run.lines[peek].starts_with("objective|")))
      ++peek;
    if (peek < run.lines.size() && run.lines[peek].starts_with("knock|")) {
      auto snap = brain->Capture();
      snap.action = StitchAction::Smashing;
      brain->Restore(snap);
    }
  }
  StepContentGameplay(0);
}
bool BabyDollApplication::UseScenarioInteraction(ContentGameplayBinding &b) {
  auto &s = *levelScenario;
  const auto &i = b.item;
  const auto &role = i.role;
  if (b.destroyed)
    return true;
  if(i.role=="switch")return true; // interact event was queued by UseContentGameplay.
  if(role=="conveyor") {
    auto matrix=i.transform.ToMatrix();auto start=matrix.TransformPoint(i.entryPoint),end=matrix.TransformPoint(i.exitPoint);
    auto route=space;if(b.obstacle<route.obstacles.size())route.obstacles[b.obstacle].enabled=false;
    if(!ScenarioCondition(i.activationCondition)||!route.CanTraverse(player->GetPosition(),start,config.playerRadius,config.playerHeight)||!route.CanTraverse(start,end,config.playerRadius,config.playerHeight)) {s.subtitle="이동 경로가 막혔거나 조건이 충족되지 않았다";return true;}
    s.ride=3;s.rideID=i.designID;s.rideElapsed=0;player->Teleport(start);return true;
  }
  if(i.reusableDevice&&(role=="generator"||role=="convpanel")) {
    // 제어판: 발전기 가동 뒤 카드키를 옆 리더기에 먼저 대야 조작을 시작할 수 있다.
    if(DeviceAwaitsCard(i)&&ScenarioConditionWithoutCards(i.activationCondition)){
      const bool card=ScenarioCondition(i.activationCondition);
      CardReaderComponent::Notify(i.designID,card);
      PlayReplicatedCue(card?"card_accept":"door_locked",i.transform.position);
      if(card){s.flags[i.designID+".card"]=true;s.subtitle="카드를 인식했다. 제어판을 조작할 수 있다";s.saveRequested=true;}
      else s.subtitle="카드 리더기가 빨갛다. 카드키가 필요하다";
      return true;
    }
    if(!ScenarioCondition(i.activationCondition)){
      s.subtitle="이 장치는 아직 작동할 수 없다.";
      if(role=="generator")PlayReplicatedCue("generator_fail",i.transform.position); // 엑셀 G1: 퓨즈 없이 시동 → 헛돎
      return true;
    }
    if(!i.completionFlag.empty()&&s.Flag(i.completionFlag)){s.subtitle="이미 완료된 장치다";return true;}
    s.mini={};s.mini.mode=role;s.mini.source=i.designID;s.mini.misses=s.deviceMisses[i.designID];
    LevelDesign::SeedMiniGame(s.mini,i.designID,s.time);
    if(role=="generator")s.mini.successes=s.deviceProgress[i.designID]; // design: progress survives Esc
    s.mini.vx=i.puzzleBallX;s.mini.vy=i.puzzleBallY;s.readID=i.designID;SetCaptured(false);return true;
  }
  if (role == "card1" || role == "card2") {
    s.flags[role] = true;
    b.acquired = true;
    PlayReplicatedCue("pickup_card", player->GetPosition());
    // B1F LV02: card1 is the LV2 card (conveyor door), card2 the LV3 card
    // (control panel and cargo elevator). 1F keeps the staff card wording.
    if (s.chapter == 2)
      s.subtitle = role == "card1" ? "LV2 카드키를 얻었다"
                                   : "LV3 카드키를 얻었다 (손은 비어 있다)";
    else
      s.subtitle = role == "card1"
                       ? "임시 직원 카드를 얻었다"
                       : "마스터 카드 권한을 얻었다 (손은 비어 있다)";
    s.saveRequested = true;
    return true;
  }
  if (role == "slot") {
    // A slot with its own completionFlag is a placed device (B1F upper battery
    // slot): keyID names the part it takes, the flag records the connection
    // and successSignal runs its triggers. Without one it is the lower
    // connector slot, which signals "power".
    const bool placed = !i.completionFlag.empty();
    if (s.Flag(placed ? i.completionFlag : "power")) {
      s.subtitle = "회로는 이미 연결되어 있다";
      return true;
    }
    if (!inventory->Contains(placed ? i.keyID : 102)) {
      s.subtitle = placed ? "배터리 커넥터를 들고 와 끊어진 전선 사이에 끼우자"
                          : "연결 부품을 끊어진 전선 끝으로 가져가자";
      PlayReplicatedCue("fuse_spark", i.transform.position); // 엑셀 G2: 끊어진 연결부에서 스파크
      return true;
    }
    inventory->Consume();
    // 엑셀 G2: 철컥 → (0.3초 뒤, 큐 지연) 전기가 차오름
    PlayReplicatedCue("fuse_insert", i.transform.position);
    PlayReplicatedCue("fuse_powerup", i.transform.position);
    if (placed) {
      s.flags[i.completionFlag] = true;
      if (!i.successSignal.empty())
        ScenarioEvent("signal", i.successSignal);
      return true;
    }
    ScenarioEvent("signal", "power");
    return true;
  }
  // B1F V04 LV02_09 / TRG02_15: a card reader that opens the door whose
  // openedBy names it (the conveyor door). It needs its activationCondition
  // (power and the LV2 card); the prompt already refuses when that fails.
  if (role == "doorReader") {
    ContentGameplayBinding *door = nullptr;
    for (auto &other : contentScene->gameplay)
      if (other.door && !other.destroyed && other.item.openedBy == i.designID)
        door = &other;
    if (!door)
      return true;
    if (!ScenarioCondition(i.activationCondition)) {
      CardReaderComponent::Notify(i.designID, false);
      PlayReplicatedCue("door_locked", i.transform.position);
      return true;
    }
    CardReaderComponent::Notify(i.designID, true);
    PlayReplicatedCue("card_accept", i.transform.position);
    // Design doc C5: a story card this reader needs (named in its
    // activationCondition) leaves the card slot when its consumeOnUse is on.
    for (const auto &token : LevelDesign::Split(i.activationCondition, ','))
      if (token == "card1" || token == "card2")
        for (const auto &card : contentScene->gameplay)
          if (card.item.role == token && card.item.consumeOnUse)
            s.flags[token] = false;
    if (!door->door->state.broken && !door->door->state.targetOpen) {
      s.flags["unlocked:" + door->item.designID] = true;
      door->door->SetState(false, true, door->door->state.opening);
      door->door->state.unlockedOnce = true;
      objectSounds->Trigger(door->item.id, "door", "Open",
                            door->item.transform.position);
      ScenarioEvent("open", door->item.designID);
    }
    return true;
  }
  // Decided 2026-12-08: the staff room keycard door opens only from its inner
  // card reader (role staffLever), with the temporary staff card. The reader
  // opens the door; that card use is the door's first unlock (v5 5.1.3). The
  // card is not used up here: the stair door reader still needs it.
  if (role == "staffLever") {
    if (!s.Find("staff.room") ||
        !ScenarioContains(*s.Find("staff.room"), player->GetPosition())) {
      s.subtitle = "직원실 안쪽 카드 리더기를 사용하자";
      return true;
    }
    if (!s.Flag("card1") && !s.Flag("stairs.unlocked")) {
      CardReaderComponent::Notify(i.designID, false);
      PlayReplicatedCue("door_locked", i.transform.position);
      s.subtitle = "임시 직원 카드가 필요하다";
      return true;
    }
    CardReaderComponent::Notify(i.designID, true);
    PlayReplicatedCue("card_accept", i.transform.position);
    if (auto *door = ScenarioBinding("staff.door"); door && door->door) {
      if (!door->door->state.broken && !door->door->state.targetOpen) {
        door->door->SetState(false, true, door->door->state.opening);
        door->door->state.unlockedOnce = true;
        objectSounds->Trigger(door->item.id, "door", "Open",
                              door->item.transform.position);
        ScenarioEvent("open", door->item.designID);
      }
      if (!s.Flag("staff.opened"))
        s.subtitle = "카드를 인식했다. 문이 열린다";
      s.flags["staff.opened"] = true;
    }
    return true;
  }
  if (role == "staffDoor") {
    // From inside the staff room only the reader works (no door prompt either).
    if (s.Find("staff.room") &&
        ScenarioContains(*s.Find("staff.room"), player->GetPosition()))
      return true;
    if (!s.Flag("staff.opened")) {
      s.subtitle = "이 문은 안쪽 카드 리더기로만 열린다";
      return true;
    }
  }
  if (role == "stairsDoor") {
    if (s.Flag("stairs.unlocked")) {
      b.door->Use(0);
      return true;
    }
    if (!s.Flag("card1")) {
      CardReaderComponent::Notify(i.designID, false);
      PlayReplicatedCue("door_locked", i.transform.position);
      s.subtitle = "임시 직원 카드가 필요하다";
      return true;
    }
    CardReaderComponent::Notify(i.designID, true);
    PlayReplicatedCue("card_accept", i.transform.position);
    s.flags["card1"] = false;
    s.flags["stairs.unlocked"] = true;
    // The card unlock is this keycard door's first unlock (v5 5.1.3).
    b.door->Unlock(true);
    return true;
  }
  if (role == "cargo") {
    s.flags["cargo.inspected"] = true;
    if (!s.Flag("card2") || !s.Flag("elevator.power") || !s.Flag("belt.up")) {
      s.subtitle = "화물 엘리베이터에는 전원과 마스터 카드가 필요하다";
      return true;
    }
    // Design: the reader needs the card held for a moment; walking away
    // cancels it. The ending starts in StepScenario once the read completes.
    if (!s.Flag("cargo.started") && s.cargoRead <= 0) {
      s.cargoRead = .001f;
      s.cargoReader = i.designID;
      s.subtitle = "카드 읽는 중... 리더기 가까이에 있자";
    }
    return true;
  }
  if (role == "generator" || role == "convpanel" || role == "secpanel" ||
      role == "pamphlet" || role == "sign" || role == "map") {
    // Design: power is the only hard requirement. Confining Stitch first is
    // the advised order (the alarm calls him), not a lock.
    if (role == "generator" && !s.Flag("power")) {
      s.subtitle = "발전기가 움직이지 않는다. 끊어진 전선부터 연결하자";
      PlayReplicatedCue("generator_fail", i.transform.position);
      return true;
    }
    if (role == "generator" && s.Flag("elevator.power")) {
      s.subtitle = "엘리베이터 전원은 이미 켜져 있다";
      return true;
    }
    if (role == "convpanel" &&
        (!s.Flag("power") || !s.Flag("card2") || !s.Flag("elevator.power"))) {
      s.subtitle =
          "전원 복구, 카드 습득, 엘리베이터 전원 공급을 먼저 하자";
      return true;
    }
    if (role == "convpanel" && s.Flag("belt.up"))
      return true;
    s.readID = i.designID;
    if (role == "pamphlet" || role == "sign" || role == "map")
      audio.PlayInterface("paper_open"); // 지도 보기는 게임을 멈추므로 메뉴 소리로 낸다
    if (role == "sign" && i.designID == "L2:qi7yxytpniozg")
      s.flags["poster.read"] = true; // LV02_06 -> LV02_07
    if (role == "secpanel" && i.monitoredShutter.empty()) s.flags["security.learned"] = true; // story lesson only
    s.mini.mode = role;
    s.mini.source = i.designID;
    if (role == "generator") {
      s.stage = 15;
      LevelDesign::SeedMiniGame(s.mini, i.designID, s.time);
      s.mini.successes = s.deviceProgress[i.designID];
    }
    if (role == "convpanel") {
      s.stage = 17;
      LevelDesign::SeedMiniGame(s.mini, i.designID, s.time);
      s.mini.running = false;
      s.mini.index = 0;
    }
    SetCaptured(false);
    return true;
  }
  if (role == "beltDown" || role == "beltUp") {
    if (s.ride > 0)
      return true; // already riding (walk-in boarding may have started it)
    if (role == "beltUp" &&
        (!s.Flag("belt.up") || !s.Flag("card2") || !s.Flag("elevator.power"))) {
      s.subtitle = "화물 엘리베이터에 전원을 넣은 뒤 벨트를 역회전하자";
      return true;
    }
    if (role == "beltDown" && s.Flag("belt.up")) {
      s.subtitle = "벨트가 이제 위로 움직인다";
      return true;
    }
    s.ride = role == "beltDown" ? 1.f : 2.f;
    s.rideID = i.designID;
    // 상행: 하행 때 켜 둔 신호탑을 끄고, 올라가며 지나가는 구간마다 다시 켠다(StepScenario 벨트 신호탑).
    if (role == "beltUp")
      for (std::size_t n = 1; n < beltTowerLit.size(); ++n)
        s.flags["belt.tower." + std::to_string(n)] = false;
    s.rideElapsed = 0;
    s.beltS = -1; // StepBeltRide starts from where the player stands
    s.beltU = 0;
    s.alarmCount = 0;
    s.stage = s.ride == 1 ? 4 : 18;
    s.scriptMonster = true;
    traversal->Reset(config.hangDuration);
    player->SetMode(PlayerMode::Moving);
    return true;
  }
  if (b.door) {
    if (role == "shutter" && s.shutters[i.designID].closed) {
      s.subtitle = "방화셔터가 내려와 있다";
      return true;
    }
    bool wasOpen = b.door->state.targetOpen;
    bool chasing = brain->GetState() == StitchState::Chase;
    // A door with an unlock condition opens only after the condition held
    // once; no key bypasses it.
    if (!i.unlockCondition.empty() && !s.Flag("unlocked:" + i.designID) &&
        !ScenarioCondition(i.unlockCondition)) {
      s.subtitle = "잠겨 있다. 먼저 다른 일이 일어나야 한다";
      PlayReplicatedCue("door_locked", i.transform.position);
      return true;
    }
    if (!b.door->Use(inventory->Get(1))) {
      s.subtitle = "잠겨 있다";
      PlayReplicatedCue("door_locked", i.transform.position);
      return true;
    }
    objectSounds->Trigger(i.id, "door", wasOpen ? "Close" : "Open",
                          i.transform.position);
    if(!wasOpen)ScenarioEvent("open",i.designID);
    if (wasOpen) {
      s.closedID = i.designID;
      ScenarioEvent("close", i.designID);
      if (i.designID == "toilet.f" || i.designID == "toilet.m")
        ScenarioEvent("close", "toilets");
      const bool trap =
          i.designID == "staff.door" &&
          ScenarioCondition(
              "monsterInside:staff.room,!playerInside:staff.room");
      // v5 5.1.3: a keycard door the player never unlocked stays a wall for
      // Stitch (no knocking); every other door is knocked until it breaks.
      if ((chasing || trap) && !StitchDoorBlocked(b))
        StartScenarioKnock(i, trap);
    }
    return true;
  }
  return false;
}
// After a death the checkpoint must not keep an accidental trap. Every closed
// fire shutter opens again except the intended confinement (doll.shutter while
// "confined"). If Stitch was saved inside a room we just opened, he restarts
// from his chapter start instead of beside the player's way. Returns where
// Stitch should restart.
Vector3 BabyDollApplication::FreeStrandedShutters(const Vector3 &monsterPosition) {
  auto &s = *levelScenario;
  Vector3 restart = monsterPosition;
  for (auto &[id, sh] : s.shutters) {
    // 인형창고 강화문은 경보(doll.alarm) 전에는 맵이 닫아 둔 그대로다. 컨베이어
    // 체크포인트에서 다시 시작해도 열린 채로 내려오지 않고, 도착하면 스티치가 내려친다.
    if (!sh.closed || sh.broken ||
        (id == "doll.shutter" && (s.Flag("confined") || !s.Flag("doll.alarm"))) ||
        (id == "stairs.shutter" && s.chapter == 2))
      continue;
    sh.closed = false;
    sh.bash = 0;
    if (auto *b = ScenarioBinding(id); b && b->door)
      b->door->Restore({false, true, 1});
    const auto *door = s.Find(id);
    const auto *room = door ? s.Find(door->ownerRoom.empty() ? door->triggerTarget : door->ownerRoom) : nullptr;
    if (room && ScenarioContains(*room, monsterPosition))
      if (const auto *start = s.Find(s.chapter == 2 ? "monster.2" : "monster.1"))
        restart = start->transform.position;
    Log::Write(LogLevel::Info, "LevelScenario", "Checkpoint restore opened shutter " + id);
  }
  return restart;
}
Vector3 BabyDollApplication::SafeScenarioRestart(const Vector3 &monster, const Vector3 &playerAt) const {
  // Same margin as the stock restart: the heart-fear radius, and at least two
  // seconds of chase before he can reach the player.
  const float clearance = (std::max)(config.heartFearRadius, config.catchDistance + config.chaseSpeed * 2.0f);
  const auto standable = [&](const Vector3 &p) {
    const auto ground = space.GroundHeight(p, p.y + 1);
    return ground && std::abs(*ground - p.y) < 2 && space.IsFree(p, config.monsterRadius, 296);
  };
  const auto clear = [&](const Vector3 &p) { return PrototypeMath::Distance(p, playerAt) >= clearance; };
  if (clear(monster) && standable(monster))
    return monster;
  // Places Stitch is meant to be: every placed patrol route, his current route
  // and the chapter starts.
  std::vector<Vector3> candidates = brain->GetPatrolRoute(playerAt.y);
  for (const auto &object : world->GetGameObjects())
    if (const auto *route = object->GetComponent<PatrolRouteComponent>(); route && !object->IsPendingDestroy())
      for (const auto &p : PatrolRouteAuthoring::Collect(*route).points)
        candidates.push_back(p);
  // Not monster.1: the 1F start is inside the elevator, whose door he can
  // never open or break, so a restart there would shut him in for good.
  for (const char *id : {"monster.2"})
    if (const auto *start = levelScenario->Find(id))
      candidates.push_back(start->transform.position);
  // Prefer his floor (stairs and lifts are long detours), then any floor.
  for (const bool sameFloor : {true, false}) {
    std::optional<Vector3> best;
    for (const auto &p : candidates)
      if ((!sameFloor || std::abs(p.y - playerAt.y) < 300) && clear(p) && standable(p) &&
          (!best || PrototypeMath::Distance(p, monster) < PrototypeMath::Distance(*best, monster)))
        best = p; // the nearest safe spot to where he was keeps the pressure on
    if (best) {
      Log::Write(LogLevel::Info, "LevelScenario", "Checkpoint restore moved Stitch away from the respawn");
      return *best;
    }
  }
  return monster;
}
void BabyDollApplication::ApplyFloorFog() {
  if (!levelScenario || !world || genericContentMode || !SplitFloorsByHeight())
    return;
  const int chapter = levelScenario->chapter;
  if (chapter == floorFogChapter)
    return;
  floorFogChapter = chapter;
  for (const auto &object : world->GetGameObjects()) {
    auto *fog = object->GetComponent<ExponentialHeightFogComponent>();
    const auto *transform = object->GetComponent<TransformComponent>();
    if (!fog || !transform || object->IsPendingDestroy())
      continue;
    const bool basement = transform->GetWorldPosition().y < -100;
    const ObjectID &id = object->GetObjectID();
    if (basement != (chapter == 2)) {
      if (fog->IsEnabled()) {
        fog->SetEnabled(false);
        floorFogOff.push_back(id);
      }
    } else if (const auto it = std::find(floorFogOff.begin(), floorFogOff.end(), id); it != floorFogOff.end()) {
      fog->SetEnabled(true);
      floorFogOff.erase(it);
    }
  }
  // QA B1-03: the renderer keeps the brightest 63 local lights per view. On
  // B1F, looking level, the 1F lights straight above (brightened by their
  // upper.generator.on stage) took those slots and the lower floor went dark.
  // The floor the player is not on keeps its lights off.
  for (const auto &object : world->GetGameObjects()) {
    const auto *transform = object->GetComponent<TransformComponent>();
    if (!transform || object->IsPendingDestroy())
      continue;
    LightComponent *light = object->GetComponent<PointLightComponent>();
    if (!light)
      light = object->GetComponent<SpotLightComponent>();
    if (!light)
      continue;
    // Lights carried by the player (local fill) or Stitch go with them between
    // floors: at the chapter change the player can still stand on 1F, and the
    // fill light, once switched off here, kept that as its setting on B1F.
    bool carried = false;
    for (const GameObject *up = object.get(); up && !carried; up = up->GetParent())
      carried = up == playerObject || up == monsterObject;
    if (carried)
      continue;
    const bool basement = transform->GetWorldPosition().y < -100;
    const ObjectID &id = object->GetObjectID();
    if (basement != (chapter == 2)) {
      if (light->IsEnabled()) {
        light->SetEnabled(false);
        floorLightsOff.push_back(id);
      }
    } else if (const auto it = std::find(floorLightsOff.begin(), floorLightsOff.end(), id); it != floorLightsOff.end()) {
      light->SetEnabled(true);
      floorLightsOff.erase(it);
    }
  }
}

void BabyDollApplication::ApplyScenarioEnvironment() {
  if (!levelScenario || !world)
    return;
  ApplyFloorFog();
  const auto &s = *levelScenario;
  UpdateB1Lighting();
  UpdateDevContentFolders();
  // "skylight:<id>" / "fog:<id>" -> the value the scenario asks for.
  std::map<std::string, float> wanted;
  for (const std::string kind : {"skylight:", "fog:"})
    for (auto it = s.flags.lower_bound(kind); it != s.flags.end() && it->first.starts_with(kind); ++it) {
      const auto colon = it->first.rfind(':');
      if (it->second && colon > kind.size())
        wanted[it->first.substr(0, colon)] = std::strtof(it->first.c_str() + colon + 1, nullptr);
    }
  std::set<std::string> keys;
  for (const auto &[key, value] : wanted)
    keys.insert(key);
  for (const auto &[key, value] : scenarioEnvironmentDefaults)
    keys.insert(key);
  for (const auto &key : keys) {
    const auto colon = key.find(':');
    const auto id = ObjectID::Parse(std::string_view(key).substr(colon + 1));
    GameObject *object = id ? world->FindGameObject(*id) : nullptr;
    if (!object)
      continue;
    auto *sky = key.starts_with("skylight:") ? object->GetComponent<SkyLightComponent>() : nullptr;
    auto *fog = key.starts_with("fog:") ? object->GetComponent<ExponentialHeightFogComponent>() : nullptr;
    if (!sky && !fog)
      continue;
    const float current = sky ? sky->GetIntensity() : fog->GetDensity();
    const auto asked = wanted.find(key);
    if (asked != wanted.end())
      scenarioEnvironmentDefaults.try_emplace(key, current);
    const float target = asked != wanted.end() ? asked->second : scenarioEnvironmentDefaults[key];
    if (std::abs(current - target) <= 1e-6f)
      continue;
    if (sky)
      sky->SetIntensity(target);
    else
      fog->SetDensity(target);
  }
}
// v5 5.1.3 (2008): Stitch knocks on a shut door once per doorKnockInterval
// and breaks it on its kind's knock (normal 2, reinforced/unlocked keycard 10)
// in StepScenario. A trapped Stitch roars first and again after breaking out.
// Approach point: the creature's current side of the door.
void BabyDollApplication::StartScenarioKnock(const ContentItem &i, bool trapped) {
  auto &s = *levelScenario;
  Log::Write(LogLevel::Info, "LevelScenario", "Stitch knocks on " + i.designID);
  s.knockTrapped = trapped;
  s.knockBroken = false;
  s.knockRoar = 0;
  if (trapped) {
    s.knockRoar = config.roarTime;
    PlayReplicatedCue("roar", brain->GetPosition());
  }
  // A chase (scripted chase flag included) resumes as a chase after the
  // knocks; an investigation resumes toward its sound.
  s.knockChase = brain->GetState() == StitchState::Chase || s.Flag("chase");
  s.knockID = i.designID;
  s.knockTime = 0;
  s.knockCount = 0;
  s.knockApproachBest = 1e9f;
  s.knockApproachStall = 0;
  // His side of the door, along its thin axis in the door's own frame (a
  // turned door's thin axis is not world x or z).
  const auto frame = i.transform.ToMatrix();
  Matrix4x4 inverse;
  Vector3 local{};
  if (frame.GetAffineInverse(inverse))
    local = inverse.TransformPoint(brain->GetPosition());
  Vector3 offset{};
  if (i.halfExtents.x < i.halfExtents.z)
    offset.x = (local.x < 0 ? -1.f : 1.f) * (i.halfExtents.x + config.monsterRadius + 12);
  else
    offset.z = (local.z < 0 ? -1.f : 1.f) * (i.halfExtents.z + config.monsterRadius + 12);
  s.knockPoint = frame.TransformPoint(offset);
  s.knockPoint.y = brain->GetPosition().y;
  s.flags["chase"] = false;
}
// v5 5.1.3: after a pursuer's knocks, or when the player opens the door
// mid-knock, Stitch comes through chasing toward the player.
void BabyDollApplication::ChaseAfterKnock() {
  brain->ChangeState(StitchState::Chase);
  auto snap = brain->Capture();
  snap.destination = player->GetPosition();
  snap.action = StitchAction::Moving;
  brain->Restore(snap);
}
bool BabyDollApplication::UseScenarioDoor(ContentGameplayBinding &b, float) {
  if (!b.door || b.door->IsPassable())
    return false;
  if (b.item.role == "shutter" &&
      levelScenario->shutters[b.item.designID].closed)
    // Collision/pathfinding blocks this opening. Proximity alone must not
    // freeze travel past a neighbouring closed shutter; alarms drive bashing.
    return false;
  if (levelScenario->knockID == b.item.designID)
    return true;
  // v5 5.1.3 (2008): a keycard door the player has not unlocked yet cannot be
  // passed in any state (monsterCannotOpen: never). The door-wait rule below
  // handles the stand-off.
  if (StitchDoorBlocked(b))
    return false;
  // v5 5.0 (confirmed 2026-12-08): Stitch opens locked doors too. Card doors
  // are kept out of his patrol routes, so while patrolling he leaves a locked
  // door shut; once suspicious or chasing he opens it like any other door.
  if (b.door->state.locked && brain->GetState() == StitchState::Patrol)
    return false;
  // v5 5.0·5.1.3: suspicious or chasing, every shut door is knocked on until
  // it breaks (no knock-then-open any more); patrol opens it calmly in
  // doorOpenTimePatrol (1.5 s, design check pending).
  // A door with break art (Door_Break, PropAnimation broken:<id>) is never
  // opened quietly by Stitch: in every state he knocks it down, so the break
  // clip plays and the frame and fallen leaves stay.
  if ((brain->GetState() != StitchState::Patrol || KeepsBrokenArt(b.item.designID)) &&
      !b.door->state.targetOpen && !b.item.designID.empty()) {
    // A door he just failed to reach for knocking is left alone for a while.
    if (levelScenario->knockSkipTime > 0 && levelScenario->knockSkipID == b.item.designID)
      return false;
    // Busy knocking elsewhere: this door stays shut (never a quick open).
    if (levelScenario->knockID.empty())
      StartScenarioKnock(b.item);
    return true;
  }
  b.door->OpenForMonster(brain->GetState() == StitchState::Patrol,
                         levelScenario->Tune("doorOpenTimePatrol", 1.5f));
  return !b.door->IsPassable();
}
namespace {
// 컷신이 직접 움직이는 게임 객체의 슬롯 이름. 시퀀스 변환기가 Unreal 바인딩 표시 이름으로 만든다.
// 시퀀스에 그 슬롯이 없으면 그 객체는 그 컷신과 무관하다.
constexpr std::string_view ScenarioSequenceStitchSlot = "Stitch (sequence)";
constexpr std::string_view ScenarioSequencePlayerSlot = "Player doll (sequence)";
// root의 앞(+z) 방향을 게임 yaw(도)로 바꾼다.
float ScenarioSequenceYaw(const TransformComponent &root) {
  const Vector3 forward = Matrix4x4::CreateFromQuaternion(root.GetRotationQuaternion()).TransformPoint({0.0f, 0.0f, 1.0f});
  return std::atan2(forward.x, forward.z) * 57.2957795f;
}
}
bool BabyDollApplication::StartScenarioSequence(const std::string &name, bool toEnd, bool holdLastFrame) {
  SequencePlayerComponent *found = nullptr;
  const std::string file = name + ".sequence.json";
  for (const auto &object : world->GetGameObjects())
    if (auto *candidate = object->GetComponent<SequencePlayerComponent>();
        candidate && candidate->GetSequence() &&
        std::filesystem::path(candidate->GetSequence()->GetPath()).filename().string() == file) {
      found = candidate;
      break;
    }
  if (!found) {
    Log::Write(LogLevel::Warning, "LevelScenario", "sequence: no player in the map holds " + file);
    return false;
  }
  // The player is stopped here, so a false return means the sequence has no
  // such slot: that game object is not part of this cutscene.
  // The player track only frames the shot: when it ends the player goes back
  // to where the cutscene found them (QA EVT-02).
  sequencePlayerReturn = std::pair{player->GetPosition(), player->GetYaw()};
  sequenceDrivesMonster = found->SetBindingOverride(ScenarioSequenceStitchSlot, monsterObject->GetComponent<TransformComponent>());
  sequenceDrivesPlayer = found->SetBindingOverride(ScenarioSequencePlayerSlot, playerObject->GetComponent<TransformComponent>());
  for (const auto &[slot, bound] : {std::pair{ScenarioSequenceStitchSlot, sequenceDrivesMonster}, std::pair{ScenarioSequencePlayerSlot, sequenceDrivesPlayer}})
    if (!bound)
      Log::Write(LogLevel::Info, "LevelScenario", "sequence: " + file + " has no slot '" + std::string(slot) + "'; that object is left to the game");
  if (!sequenceDrivesMonster && !sequenceDrivesPlayer) {
    Log::Write(LogLevel::Warning, "LevelScenario", "sequence: " + file + " drives neither Stitch nor the player");
    return false;
  }
  if (!found->Play(holdLastFrame)) {
    found->ResetBindingOverrides();
    sequenceDrivesMonster = sequenceDrivesPlayer = false;
    return false;
  }
  scenarioSequence = found->GetGameObject()->GetObjectID();
  sequenceLights.clear();
  for (TransformComponent *bound : found->GetBindings())
    if (bound && bound->GetGameObject()->GetComponent<ProximityLightComponent>())
      sequenceLights.push_back(bound->GetGameObject()->GetObjectID());
  if (sequenceDrivesMonster) {
    // The cutscene brings Stitch in, and he stays the script's until a later
    // line hands him back.
    auto &s = *levelScenario;
    s.visible = true;
    s.flags["monster.active"] = true;
    s.scriptMonster = true;
  }
  if (toEnd)
    found->GoToEnd();
  // Play applied the first (or, skipping, the last) values: take the bound
  // objects from there now, not from where the game left them.
  FollowScenarioSequence();
  return true;
}
bool BabyDollApplication::ScenarioSequencePlaying() {
  if (!scenarioSequence)
    return false;
  GameObject *object = world->FindGameObject(*scenarioSequence);
  auto *player = object ? object->GetComponent<SequencePlayerComponent>() : nullptr;
  return player && player->IsPlaying();
}
bool BabyDollApplication::ScenarioSequenceHoldingLastFrame() const {
  const auto *object = scenarioSequence ? world->FindGameObject(*scenarioSequence) : nullptr;
  const auto *sequencePlayer = object ? object->GetComponent<SequencePlayerComponent>() : nullptr;
  return sequencePlayer && sequencePlayer->IsHoldingLastFrame();
}
void BabyDollApplication::SkipScenarioSequence() {
  if (!scenarioSequence)
    return;
  if (GameObject *object = world->FindGameObject(*scenarioSequence))
    if (auto *player = object->GetComponent<SequencePlayerComponent>())
      player->GoToEnd();
  FollowScenarioSequence();
}
void BabyDollApplication::StopScenarioSequence() {
  if (!scenarioSequence)
    return;
  if (GameObject *object = world->FindGameObject(*scenarioSequence))
    if (auto *player = object->GetComponent<SequencePlayerComponent>()) {
      player->Stop();
      player->ResetBindingOverrides();
    }
  scenarioSequence.reset();
  sequencePlayerReturn.reset();
  sequenceDrivesMonster = sequenceDrivesPlayer = false;
  // The restored flags decide which lights are off.
  sequenceLights.clear();
}
void BabyDollApplication::FollowScenarioSequence() {
  if (!scenarioSequence)
    return;
  // The cutscene wrote the bound roots; the game state follows them so
  // sounds, distances and lights use where they are seen, and the game goes
  // on from the last value without a jump (no interpolation from old values).
  if (sequenceDrivesMonster) {
    const TransformComponent *root = monsterObject->GetComponent<TransformComponent>();
    auto snap = brain->Capture();
    snap.movement.Reset(root->GetPosition(), ScenarioSequenceYaw(*root) - visualYawOffset);
    brain->Restore(snap);
    previousMonsterPosition = brain->GetPosition();
    previousMonsterYaw = brain->GetYaw();
  }
  if (sequenceDrivesPlayer) {
    // The player root has no yaw offset (Present writes player->GetYaw() as is).
    const TransformComponent *root = playerObject->GetComponent<TransformComponent>();
    player->Teleport(root->GetPosition());
    player->SetYaw(ScenarioSequenceYaw(*root));
    previousPlayerPosition = player->GetPosition();
    previousPlayerYaw = player->GetYaw();
  }
  GameObject *object = world->FindGameObject(*scenarioSequence);
  auto *sequencePlayer = object ? object->GetComponent<SequencePlayerComponent>() : nullptr;
  if (sequencePlayer && (sequencePlayer->IsPlaying() || sequencePlayer->IsHoldingLastFrame()))
    return;
  if (sequencePlayer)
    sequencePlayer->ResetBindingOverrides();
  // 컷신이 끝 값으로 끈 조명은 게임이 꺼진 채로 넘겨받는다(Keep State). 켜진 조명은 게임 근접 반응으로 돌아간다.
  for (const ObjectID &id : sequenceLights)
    if (GameObject *lightObject = world->FindGameObject(id))
      if (const auto *light = lightObject->GetComponent<LightComponent>(); light && light->GetIntensity() <= 0.0f)
        levelScenario->flags["lightoff:" + id.ToString()] = true;
  sequenceLights.clear();
  if (sequenceDrivesPlayer && sequencePlayerReturn) {
    player->Teleport(sequencePlayerReturn->first);
    player->SetYaw(sequencePlayerReturn->second);
    previousPlayerPosition = player->GetPosition();
    previousPlayerYaw = player->GetYaw();
  }
  sequencePlayerReturn.reset();
  scenarioSequence.reset();
  sequenceDrivesMonster = sequenceDrivesPlayer = false;
}
BabyDollApplication::StitchControl BabyDollApplication::CurrentStitchControl() const {
  const auto &s = *levelScenario;
  if (!s.visible)
    return StitchControl::Hidden;
  if (s.scriptMonster || s.ride > 0 || s.monsterBelt >= 0)
    return StitchControl::Script;
  if (!s.knockID.empty())
    return StitchControl::Knock;
  if (s.Flag("alarm.driving"))
    return StitchControl::AlarmPursuit;
  if (!s.doorWaitID.empty())
    return StitchControl::BarrierWait;
  if (std::any_of(s.lures.begin(), s.lures.end(), [](const auto &l) { return l.smash >= 0; }))
    return StitchControl::LureSmash;
  return StitchControl::Brain;
}
// Confirmed 2026-12-08: Stitch cannot open or break a card door
// (monsterCannotOpen), even while chasing. When he reaches one that is shut
// with the player on the far side, he stands waiting in front of it for
// cardDoorWaitSeconds, then gives up the pursuit and returns to patrol. If
// the player comes back to his side, or the door opens, the wait ends and
// the normal AI resumes.
// The same stand-off holds at a no-entry room (the 1F toilets): with the
// player inside, he waits at the spot outside its entrance (StitchApproach)
// and gives up with "noentry.giveup" (Docs/Stitch_출입제한_설계.md R3).
// smashloop|<id> (hall radio after the TRG01_04 cinematic): while his AI
// patrols, Stitch walks to <id> and smashes it again and again, each strike
// landing with a thud (smashStrikeTime, then just before smashTime, so his
// own table-smash ending and roar never run), resting smashLoopRest between
// swings. A sound or a chase takes him away; back on patrol he returns.
void BabyDollApplication::StepSmashLoop(float dt) {
  auto &s = *levelScenario;
  const ContentItem *target = nullptr;
  for (auto &[k, v] : s.flags)
    if (v && k.starts_with("smashloop:"))
      target = s.Find(k.substr(10));
  if (!target || !s.visible || CurrentStitchControl() != StitchControl::Brain ||
      brain->GetState() != StitchState::Patrol) {
    s.smashLoopTime = -1;
    return;
  }
  const Vector3 at = target->transform.position;
  Vector3 gap = at - brain->GetPosition();
  gap.y = 0;
  if (s.smashLoopTime < 0) {
    // Back from a chase or a checkpoint on another route: head for it.
    const Vector3 stand{at.x, brain->GetPosition().y, at.z};
    if (PrototypeMath::Distance(brain->GetDestination(), stand) > 60)
      brain->SetPatrolRoute({stand}, 0.0f);
    if (gap.Length() > s.Tune("lureBreakDistance", 130) ||
        config.FloorAt(brain->GetPosition().y) != config.FloorAt(at.y))
      return;
    s.smashLoopTime = 0;
    auto face = brain->Capture();
    face.movement.Reset(face.movement.GetPosition(),
                        gap.Length() > 1 ? std::atan2(gap.x, gap.z) * 57.2957795f : face.movement.GetYaw());
    brain->Restore(face);
  }
  const float before = s.smashLoopTime;
  s.smashLoopTime += dt;
  const float last = config.smashTime - 0.05f;
  if (before < last) {
    for (float hit : {config.smashStrikeTime, last})
      if (before < hit && s.smashLoopTime >= hit) {
        if (hit < last) { // only the first strike of each swing thuds
          StitchImpactShake(at, 0.75f);
          // 타격 순간에 맞출 연출용(예: Level_Main 메인홀 소등). 신호는 "smash.strike:<대상 designID>"이고 대본 attack의 타격도 같다.
          // 휘두를 때마다 나가므로 받는 트리거는 한 번만 실행으로 둔다.
          ScenarioEvent("signal", "smash.strike:" + target->designID);
        }
        PlayReplicatedCue("door_knock", at);
      }
    auto strike = brain->Capture();
    if (s.smashLoopTime < last) {
      strike.action = StitchAction::Smashing;
      strike.actionTime = s.smashLoopTime;
    } else {
      strike.action = StitchAction::Waiting;
      strike.actionTime = 0;
    }
    brain->Restore(strike);
  } else if (s.smashLoopTime >= last + s.Tune("smashLoopRest", 0.8f))
    s.smashLoopTime = -1;
}
void BabyDollApplication::StepBarrierWait(float dt) {
  auto &s = *levelScenario;
  const auto control = CurrentStitchControl();
  const bool pursuing = contentScene && brain->GetState() != StitchState::Patrol &&
                        (control == StitchControl::Brain || control == StitchControl::BarrierWait);
  std::string blockingID, giveUp = "carddoor.giveup";
  if (pursuing)
    for (const auto &b : contentScene->gameplay) {
      const auto &i = b.item;
      if (!b.door || (!i.monsterCannotOpen && b.door->MonsterCanBreak()) ||
          b.door->state.targetOpen ||
          b.door->IsPassable() ||
          config.FloorAt(i.transform.position.y) !=
              config.FloorAt(brain->GetPosition().y) ||
          PrototypeMath::Distance(brain->GetPosition(), i.transform.position) >
              s.Tune("cardDoorWaitRadius", 250))
        continue;
      Matrix4x4 inverse;
      if (!i.transform.ToMatrix().GetAffineInverse(inverse))
        continue;
      const Vector3 m = inverse.TransformPoint(brain->GetPosition());
      const Vector3 p = inverse.TransformPoint(player->GetPosition());
      const bool thinX = i.halfExtents.x < i.halfExtents.z;
      if ((thinX ? m.x * p.x : m.z * p.z) < 0) {
        blockingID = i.designID;
        break;
      }
    }
  bool nearEntrance = false;
  if (pursuing && blockingID.empty())
    if (const auto *room = StitchNoEntryRoom(player->GetPosition());
        room && config.FloorAt(player->GetPosition().y) == config.FloorAt(brain->GetPosition().y) &&
        !InStitchNoEntry(brain->GetPosition())) {
      const Vector3 at = brain->GetPosition();
      const float toEntrance = PrototypeMath::Distance(at, StitchApproach(player->GetPosition()));
      // A door frame or prop can keep him short of the entrance spot, where he
      // would walk in place against it. Near the entrance, half a second without
      // moving 20 cm counts as arrived: he stands and waits instead.
      nearEntrance = toEntrance <= s.Tune("noEntryStallRadius", 300);
      if (nearEntrance) {
        Vector3 moved = at - s.noEntryStallFrom;
        moved.y = 0;
        if (moved.Length() > 20) {
          s.noEntryStallFrom = at;
          s.noEntryStall = 0;
        } else
          s.noEntryStall += dt;
      }
      if (toEntrance <= s.Tune("noEntryWaitRadius", 60) ||
          (nearEntrance && s.noEntryStall >= s.Tune("noEntryStallSeconds", .5f))) {
        blockingID = room->designID.empty() ? std::string("noentry") : room->designID;
        giveUp = "noentry.giveup";
      }
    }
  if (!nearEntrance) {
    s.noEntryStallFrom = brain->GetPosition();
    s.noEntryStall = 0;
  }
  if (blockingID.empty()) {
    s.doorWaitID.clear();
    s.doorWait = 0;
    return;
  }
  if (s.doorWaitID != blockingID) {
    s.doorWaitID = blockingID;
    s.doorWait = 0;
    auto snap = brain->Capture();
    snap.action = StitchAction::Waiting;
    snap.destination = brain->GetPosition();
    // His AI does not step while he waits, so the last speed would keep the
    // walk clip running in place: stop him, facing the player.
    Vector3 toPlayer = player->GetPosition() - brain->GetPosition();
    toPlayer.y = 0;
    snap.movement.Reset(snap.movement.GetPosition(), toPlayer.Length() > 1
                                                         ? std::atan2(toPlayer.x, toPlayer.z) * 57.2957795f
                                                         : snap.movement.GetYaw());
    brain->Restore(snap);
  }
  s.doorWait += dt;
  if (s.doorWait < s.Tune("cardDoorWaitSeconds", 3))
    return;
  s.flags["chase"] = false;
  brain->ChangeState(StitchState::Patrol);
  s.doorWaitID.clear();
  s.doorWait = 0;
  ScenarioEvent("signal", giveUp);
}
// Returns true when this tick is fully owned by a sequence or belt ride.
bool BabyDollApplication::StepScenario(PrototypeCommand &command, float dt) {
  scenarioOverlaps->MovePlayer(player->GetPosition());
  if(interactionOverlaps)interactionOverlaps->Synchronize(player->GetPosition());
  ScenarioPerformance::Scope profile("Scenario");
  auto &s = *levelScenario;
  s.time += dt;
  if (levelTransition.Active()) {
    command = {}; // leaving: no walking while the screen fades out
    levelTransition.elapsed += dt;
    if (levelTransition.elapsed >= levelTransition.seconds) {
      if (levelTransition.inPlace)
        FinishFloorTransition();
      else
        RequestLevel(levelTransition.level, levelTransition.arrival);
    }
  }
  arrivalFade = (std::max)(0.f, arrivalFade - dt);
  if (s.chapter == 2)
    if (const auto *room = s.Find("control.room"); room && ScenarioContains(*room, player->GetPosition()))
      s.flags["control.visited"] = true;
  // LV02 play flow: walking into the feed-elevator mouth boards the
  // descending belt, and walking west off the box stairs boards the ascending
  // one once it runs upward. The interact prompt still works as well.
  if (s.chapter == 2 && s.ride <= 0 && s.mini.mode.empty() && !s.moving &&
      player->GetMode() == PlayerMode::Moving && !traversal->IsActive()) {
    for (const char *id : {"belt.top", "belt.bottom"}) {
      auto *belt = ScenarioBinding(id);
      // boardOnEnter off (design doc C4): this belt boards only through [타기].
      if (!belt || !belt->item.enabled || !belt->item.boardOnEnter)
        continue;
      Matrix4x4 inverse;
      if (!belt->item.transform.ToMatrix().GetAffineInverse(inverse))
        continue;
      const Vector3 q = inverse.TransformPoint(player->GetPosition());
      const auto &h = belt->item.halfExtents;
      // The descending belt (the first ride) also boards anywhere its [타기]
      // prompt reaches: walking up to the feed-elevator mouth is enough.
      Vector3 flat = player->GetPosition() - belt->item.transform.position;
      const float rise = std::abs(flat.y);
      flat.y = 0;
      const bool inside = (std::abs(q.x) <= h.x && std::abs(q.z) <= h.z &&
                           std::abs(q.y) <= (std::max)(h.y, 150.f)) ||
                          (belt->item.role == "beltDown" && rise <= 150.f &&
                           flat.Length() <= belt->item.interactionRadius);
      const std::string edge = std::string("belt.edge:") + id;
      if (!inside) {
        s.flags[edge] = false;
        continue;
      }
      const bool down = belt->item.role == "beltDown";
      const bool ready = down ? !s.Flag("belt.up")
                              : s.Flag("belt.up") && s.Flag("card2") &&
                                    s.Flag("elevator.power");
      if (ready) {
        UseScenarioInteraction(*belt);
        break;
      }
      if (!s.Flag(edge))
        s.subtitle = down ? "벨트가 위로 올라오고 있다 · 내려갈 수 없다"
                          : "벨트가 아래로만 돌고 있다 · 제어실 컨베이어 "
                            "제어판에서 방향을 바꿔야 한다";
      s.flags[edge] = true;
    }
  }
  auto &M = s.mini;
  const ContentItem defaultDevice;
  const auto* sourceDevice=s.Find(M.source);
  const auto& device=sourceDevice?*sourceDevice:defaultDevice;
  // 설정 '미니게임 난이도'를 반영한 성공 수·판정 폭·컨베이어 시간. 화면(UpdateMinigameScreens)도 같은 값을 쓴다.
  const auto tuning=LevelDesign::TuneMiniGame(device,playerUi&&playerUi->easyMinigame);
  std::vector<std::pair<std::string,std::string>> emittedEvents;
  // A solved generator / control panel stays on screen in its finished (green)
  // state for a moment, then closes and sends its signal (QA UI-01/02).
  constexpr float SolvedHoldSeconds = 0.8f;
  const auto completeDevice = [&] {
    const bool generator = M.mode == "generator";
    M.mode.clear();
    M.result = 0;
    M.resultTime = 0;
    s.readID.clear();
    if(device.reusableDevice&&!device.completionFlag.empty())s.flags[device.completionFlag]=true;
    ScenarioEvent("signal", device.reusableDevice?device.successSignal:(generator?"generator.done":"belt.done"));
    SetCaptured(true);
  };
  config.catchDistance = s.Tune(s.chapter == 1 ? "catchDistance1" : "catchDistance2",130.f);
  config.patrolSpeed = s.Tune(s.chapter == 1 ? "patrol1" : "patrol2",
                              170.f);
  config.chaseSpeed = s.Tune(s.chapter == 1 ? "chase1" : "chase2",
                             400.f);
  config.suspiciousSpeed = s.Tune(
      s.chapter == 1 ? "investigate1" : "investigate2", config.chaseSpeed);
  s.flags["alarm.driving"] = false;
  // A passage is now passed in one interaction (instant exit): treat that tick
  // like having crawled through it.
  const bool passedPassage = passageUsed;
  passageUsed = false;
  if (player->GetMode() == PlayerMode::Hidden || traversal->IsHidden() || passedPassage)
    s.flags["chase"] = false;
  if (s.chapter == 1 && !genericContentMode) {
    const auto advance = [&](int stage, const char *objective) {
      if (s.stage < stage) {
        s.stage = stage;
        s.sectionDeaths = 0;
        s.objective = objective;
      }
    };
    if (s.stage == 6 && (traversal->IsHidden() || passedPassage))
      advance(7, "Follow the cabinet passage to the exhibition room");
    if (!s.Flag("glass.breached") && occupiedTable >= 0) {
      const auto *tutorial = ScenarioBinding("L1:lv4qmw2wxfogo");
      if (tutorial && tutorial->table == occupiedTable &&
          player->GetMode() == PlayerMode::Hidden) {
        s.flags["tutorial.hidden"] = true;
        advance(8, "Release interact to leave through the right-hand arrow");
      }
    }
    if (s.Flag("tutorial.hidden") && s.stage == 8 &&
        player->GetMode() == PlayerMode::Moving) {
      s.flags["tutorial.complete"] = true;
      advance(
          9,
          "Open-bottom tables are hiding places; solid display cases are not");
    }
    if (s.ExhibitTableBroken() && !s.moving && s.runs.empty())
      advance(
          11,
          "Wait in hiding, then cross the exhibition to the customer lounge");
    if (s.Flag("staff.opened") && !s.fired.contains("TRG01_10"))
      for (const auto &binding : contentScene->gameplay)
        if (binding.item.designID == "L1:lv6spsc3lkr2a" && binding.acquired &&
            inventory->Holds(binding.item.keyID))
          advance(14, "Place the wind-up chick inside the staff room, then "
                      "leave through its open shop-side door");
    if (s.stage == 12 && s.Find("staff.room") &&
        ScenarioContains(*s.Find("staff.room"), player->GetPosition()))
      advance(
          13,
          "Open the shop-side door from the inside and collect the staff card");
  }
  // "player" names the player's own position, so a step placed inside a
  // prefab (e.g. a glass patch's noise) needs no designID and survives copies.
  const auto point = [&](const std::string &id) {
    if (id == "player")
      return player->GetPosition();
    auto *i = s.Find(id);
    return i ? i->transform.position : player->GetPosition();
  };
  if (s.cargoRead > 0) {
    if (s.Flag("cargo.started")) {
      s.cargoRead = 0;
    } else if (Vector3 away = player->GetPosition() - point(s.cargoReader);
               (away.y = 0, away.Length()) > s.Tune("cargoReadRange", 230)) {
      s.cargoRead = 0;
      s.subtitle = "카드 인식이 취소되었다. 리더기 가까이에 있자";
    } else if ((s.cargoRead += dt) >= s.Tune("cargoReadSeconds", 1)) {
      s.cargoRead = 0;
      s.flags["cargo.started"] = true;
      s.scriptMonster = true;
      s.subtitle = "카드가 인식되었다";
      // 카드 승인 → 화물 엘리베이터 작동·멈춤·딩·문 열림 (05_Event Elevator_Arrive_02, 주차장식 슬라이드 문)
      PlayReplicatedCue("card_accept", point(s.cargoReader));
      PlayReplicatedCue("elevator_cargo", point(s.cargoReader));
      ScenarioEvent("signal", "cargo");
    }
  }
  // knock|<id>: one thud and shake per knockInterval until the count is done.
  if (!s.knockScriptID.empty()) {
    s.knockScriptTime += dt;
    const int due = (std::min)(s.knockScriptCount, int(s.knockScriptTime / s.knockScriptInterval));
    while (s.knockScriptDone < due) {
      ++s.knockScriptDone;
      PlayReplicatedCue("door_knock", point(s.knockScriptID));
      StitchImpactShake(point(s.knockScriptID), 0.75f);
    }
    if (s.knockScriptDone >= s.knockScriptCount)
      s.knockScriptID.clear();
  }
  // attack|<id>: each swing of the scripted smash lands like the smashloop
  // swings (first strike at smashStrikeTime thuds, the camera shakes).
  if (s.attackTime >= 0) {
    if (!s.scriptMonster || brain->GetAction() != StitchAction::Smashing)
      s.attackTime = -1;
    else {
      const float swing = std::max(.1f, config.smashTime);
      const float before = std::fmod(s.attackTime, swing);
      s.attackTime += dt;
      const float now = std::fmod(s.attackTime, swing);
      if ((before < config.smashStrikeTime && now >= config.smashStrikeTime) ||
          (now < before && config.smashStrikeTime <= now)) {
        Vector3 at = brain->GetPosition();
        auto *t = ScenarioBinding(s.moveID);
        if (t)
          at = t->item.transform.position;
        StitchImpactShake(at, 0.75f);
        // smashloop 타격과 같은 신호(타격 순간 연출용, 대상 designID를 붙인다).
        ScenarioEvent("signal", "smash.strike:" + s.moveID);
        // A hiding table takes the first blow like the AI's smash: its damaged
        // look and a cracking thud; the break| that follows splits it.
        if (t && t->table >= 0 && !t->destroyed && !tables[t->table]->IsBroken()) {
          if (!tables[t->table]->IsDamaged())
            tables[t->table]->Strike();
          PlayReplicatedCue("table_hit", tables[t->table]->center);
        } else if (t && t->item.designID.find("barricade") != std::string::npos)
          PlayReplicatedCue("barricade_hit", at); // 가구 바리케이드(TRG01_08)를 내려칠 때: 박스·판자가 흔들리는 타격음
        else
          PlayReplicatedCue("door_knock", at);
      }
    }
  }
  FollowScenarioProps();
  // Card readers that stay green once their step is done (V04 card reader lights).
  // 매 프레임 도는 곳이라 월드 전체 대신 World의 타입별 목록을 훑는다.
  for (CardReaderComponent *reader : world->GetComponentsOfType<CardReaderComponent>())
    if (!reader->greenCondition.empty() && !reader->GetGameObject()->IsPendingDestroy())
      reader->Hold(ScenarioCondition(reader->greenCondition));
  // Monitor screens that start their video once a scenario condition holds.
  for (ScreenVideoComponent *screen : world->GetComponentsOfType<ScreenVideoComponent>())
    if (!screen->condition.empty() && !screen->GetGameObject()->IsPendingDestroy())
      screen->Follow(ScenarioCondition(screen->condition));
  // Meshes that glow while a scenario condition holds (pipes carrying current).
  for (ConditionGlowComponent *glow : world->GetComponentsOfType<ConditionGlowComponent>())
    if (!glow->condition.empty() && !glow->GetGameObject()->IsPendingDestroy())
      glow->Follow(ScenarioCondition(glow->condition),
                   !glow->reverseCondition.empty() && ScenarioCondition(glow->reverseCondition));
  // Lights that change with the story (B1F: start → upper generator → doll-room alarm).
  FollowLightStages();
  // Next place to guide the player to (developer tools "길 안내 표시"); records arrivals.
  FollowNavGuide(dt);
  // Door unlock condition (Inspector field): the door stays locked until the
  // condition holds, then unlocks once for good. The flag survives checkpoints.
  for (auto &b : contentScene->gameplay)
    if (b.door && !b.item.unlockCondition.empty() && !b.destroyed &&
        !s.Flag("unlocked:" + b.item.designID)) {
      if (ScenarioCondition(b.item.unlockCondition)) {
        s.flags["unlocked:" + b.item.designID] = true;
        b.door->SetState(false, b.door->state.targetOpen, b.door->state.opening);
      } else if (!b.door->state.locked)
        b.door->SetState(true, b.door->state.targetOpen, b.door->state.opening);
    }
  // UI intents are consumed exactly once, on the simulation clock.
  const auto intents = std::exchange(s.intents, {});
  for (auto &intent : intents) {
    auto parts = LevelDesign::Split(intent);
    auto op = parts[0];
    if (op == "close" && M.result == 1) {
      completeDevice(); // closing during the green hold keeps the success
    } else if (op == "close") {
      CloseScenarioRead();
    } else if (M.result == 1 && (op == "press" || op == "color")) {
      // solved: further presses do nothing while it shows green
    } else if (op == "shutter" && parts.size() > 1) {
      auto *b = ScenarioBinding(parts[1]);
      if (b && b->item.role == "shutter") {
        auto &sh = s.shutters[parts[1]];
        if (!sh.broken) {
          sh.closed = !sh.closed;
          sh.bash = 0;
          if (sh.closed && parts[1] == "L2:k32b7y9emqtde") s.flags["control.secured"] = true;
          if (!sh.closed)
            b->door->Restore({false, true, 1});
          objectSounds->Trigger(b->item.id, "door",
                                sh.closed ? "Close" : "Open",
                                b->item.transform.position);
          if (sh.closed && parts[1] == "doll.shutter" &&
              ScenarioCondition("monsterInside:doll.room"))
            ScenarioEvent("signal", "confined");
        }
      }
    } else if (op == "press" && M.mode == "generator") {
      if (M.Press(tuning.window,tuning.windowBonus)) {
        PlayReplicatedCue("puzzle_input_l", player->GetPosition());
        s.deviceProgress[M.source] = M.successes;
        if (M.successes >= tuning.generatorCount) {
          // 엑셀 G5 완료 철컥 → 약 0.3초 뒤 발전기 시동(큐 지연). 가동 루프는 PresentScenarioDeviceSounds.
          PlayReplicatedCue("puzzle_complete", player->GetPosition());
          PlayReplicatedCue("generator_start", device.transform.position);
          s.deviceProgress.erase(M.source);
          M.result = 1;
          M.resultTime = SolvedHoldSeconds;
        }
      } else
        PlayReplicatedCue("puzzle_wrong", player->GetPosition());
    } else if (op == "color" && parts.size() > 1 && M.mode == "convpanel") {
      auto *src = s.Find(M.source);
      int result =
          M.Input(parts[1] == "B" ? 0 : 1, src ? tuning.conveyorSeconds : 10,device.puzzleCount,device.puzzleMistakes);
      if(device.reusableDevice)s.deviceMisses[M.source]=M.misses;
      // 엑셀 G5: 왼쪽(B)·오른쪽(P) 입력음, 틀리면 부저, 완료 철컥 → 제어판 가동(G6, 큐 지연)
      if (result == 0)
        PlayReplicatedCue(parts[1] == "B" ? "puzzle_input_l" : "puzzle_input_r", player->GetPosition());
      else if (result < 0)
        PlayReplicatedCue("puzzle_wrong", player->GetPosition());
      if (result == 1) {
        PlayReplicatedCue("puzzle_complete", player->GetPosition());
        PlayReplicatedCue("control_panel_power", device.transform.position);
        M.result = 1;
        M.resultTime = SolvedHoldSeconds;
      }
      if (result == -2) {
        s.alarmTime = device.alarmSeconds;s.alarmSource=M.source;
        s.flags["alarm.generator"] = false;
        ScenarioEvent("signal", device.reusableDevice?device.failureSignal:"belt.alarm");
      }
    }
  }
  if (!s.readID.empty() && M.result == 1) {
    // Solved and showing green: no input, no timer, no alarm; close when the hold ends.
    if (command.interact)
      s.intents.push_back("close");
    command = {};
    M.resultTime -= dt;
    if (M.resultTime <= 0)
      completeDevice();
  } else if (!s.readID.empty()) {
    // 발전기: P1의 발 버튼(왼발, S)이 판정이고 사용 키(T)는 닫기다
    // (UI 기획 '미니게임 화면 ① 발전기').
    if (M.mode == "generator")
      for (int foot : command.feet)
        if (foot == 0)
          s.intents.push_back("press");
    if (command.interact && (M.mode == "generator" || M.mode == "convpanel" ||
                             M.mode == "pamphlet" || M.mode == "sign" ||
                             M.mode == "map"))
      s.intents.push_back("close");
    if (M.mode == "convpanel")
      for (int foot : command.feet)
        s.intents.push_back(foot == 0 ? "color|B" : "color|P");
    command = {};
    if (M.mode == "generator") {
      M.marker = std::fmod(M.marker + dt * tuning.markerSpeed, 2.f);
      float triangle = M.marker > 1 ? 2 - M.marker : M.marker;
      M.ballX += M.vx * dt;
      M.ballY += M.vy * dt;
      if (M.ballX < .1f || M.ballX > .9f)
        M.vx = -M.vx;
      if (M.ballY < .1f || M.ballY > .9f)
        M.vy = -M.vy;
      bool tracking =
          std::hypot(s.cursor.x - M.ballX, s.cursor.y - M.ballY) < device.puzzleTrackRadius;
      M.track = std::clamp(M.track + (tracking ? device.puzzleTrackGain : -device.puzzleTrackLoss) * dt, 0.f, 1.f);
      // Keep the actual phase separate from the reflected indicator used for
      // timing.
      (void)triangle;
      s.alarmTime = device.reusableDevice?device.alarmSeconds:2.4f;s.alarmSource=M.source;
      s.flags["alarm.generator"] = true;
    }
    // UI 기획 '미니게임 화면 ② 컨베이어 제어판': 열면 바로 시작한다.
    if (M.mode == "convpanel" && !M.running)
      M.Start(tuning.conveyorSeconds, device.puzzleCount);
    if (M.mode == "convpanel" && M.running) {
      M.time -= dt;
      if (M.time <= 0) {
        // 시간 초과는 실수 1칸 (판과 차례는 그대로, 시간만 다시 채운다).
        M.time = tuning.conveyorSeconds;
        int result = M.Fail(device.puzzleMistakes);
        if(device.reusableDevice)s.deviceMisses[M.source]=M.misses;
        PlayReplicatedCue("puzzle_wrong", player->GetPosition());
        if (result == -2) {
          s.alarmTime = device.alarmSeconds;s.alarmSource=M.source;
        s.flags["alarm.generator"] = false;
          ScenarioEvent("signal", device.reusableDevice?device.failureSignal:"belt.alarm");
        }
      }
    }
    if (M.mode != "generator" && M.mode != "convpanel" && M.mode != "secpanel")
      return true;
  }
  // Cutscene skip (Space / Enter while the view is locked). Every run that holds
  // a shot is fast-forwarded in this tick: shots and waits end, moves with a
  // shot place Stitch on their goal. Flags, breaks, patrols and checkpoints still
  // run in order, so the story state is the same as watching the cutscene. The
  // fast-forward stops at a plain move| (no shot): that walk is played.
  // Walk the scripted move to its end at once, with the same pathing and
  // collision as the watched move (never teleport into furniture).
  auto placeMonster = [&](Vector3 goal) {
    auto snap = brain->Capture();
    const float speed = s.moveID == "radio.target" ? s.Tune("radioApproachSpeed", 400) : config.chaseSpeed;
    // As in the watched move: a goal on furniture (the radio on its console)
    // is reached on the floor under it.
    if (config.FloorAt(goal.y) == config.FloorAt(snap.movement.GetPosition().y))
      goal.y = snap.movement.GetPosition().y;
    for (int n = 0; n < 20 * 60 && (n == 0 || !snap.movement.HasArrived()); ++n) {
      const Vector3 from = snap.movement.GetPosition();
      auto floor = LayerNavigation::AgentFloor(
          space, config.floorHeights[config.FloorAt(from.y)], config.monsterRadius);
      snap.movement.Step(goal, speed, 1.f / 60, config, floor);
      // No route (turning on the spot is not stuck): the watched move opens
      // the doors he is allowed through (the 1F entrance starts him behind
      // the glass elevator's locked door). Skipping swings them fully open at
      // once; none left to open ends it. Door reach is measured on the floor
      // plan: a door's position is its leaf centre, half a door height up
      // (the taller 1F elevator door was out of reach in 3D, Stitch shut in).
      if (snap.movement.HasArrived() || !snap.movement.GetPath().empty() || !contentScene)
        continue;
      bool opened = false;
      for (auto &b : contentScene->gameplay) {
        if (!b.door || b.door->IsPassable() || StitchDoorBlocked(b) ||
            config.FloorAt(b.item.transform.position.y) != config.FloorAt(from.y) ||
            std::hypot(b.item.transform.position.x - from.x, b.item.transform.position.z - from.z) > 185.0f)
          continue;
        if (!b.door->state.targetOpen && KeepsBrokenArt(b.item.designID)) {
          // Skipped: the knocks he would have landed break the door at once.
          b.door->Break();
          ScenarioBreak(b.item.designID);
          ScenarioEvent("break", b.item.designID);
        } else if (!b.door->state.targetOpen) {
          b.door->OpenForMonster(true, s.Tune("doorOpenTimePatrol", 1.5f));
          objectSounds->Trigger(b.item.id, "door", "Open", b.item.transform.position);
        }
        for (int k = 0; k < 40 && !b.door->IsPassable(); ++k)
          b.door->Step(.1f, false);
        opened = true;
      }
      if (!opened)
        break;
      StepContentGameplay(0); // moves the leaves and frees their collision
      snap.movement.InvalidatePath();
    }
    auto motion = snap.movement.CaptureMotion();
    motion.linearSpeed = motion.actualSpeed = motion.turnVelocity = 0;
    snap.movement.RestoreMotion(motion);
    brain->Restore(snap);
  };
  if (command.skip && (s.cut > 0 || (s.moving && s.moveID == "radio.target") || scenarioSequence)) {
    command.pulse = command.interact = false; // Space must not also make noise
    s.cut = 0;
    SkipScenarioSequence();
    if (s.moving && s.knockID.empty()) {
      placeMonster(s.moveToGoal ? s.moveGoal : point(s.moveID));
      s.moving = false;
      s.moveToGoal = false;
    }
    for (auto &run : s.runs) {
      const bool cinematic = std::any_of(run.lines.begin(), run.lines.end(), [](const std::string &line) {
        return line.starts_with("shot|") || line.starts_with("sequence|") || (line.starts_with("move|") && LevelDesign::Split(line).size() > 2);
      });
      if (cinematic) {
        run.skipping = true;
        run.wait = 0;
        run.arrive = false;
      }
    }
    Log::Write(LogLevel::Info, "LevelScenario", "Cutscene skipped");
  }
  // Runs own their sequence cursor, so interrupted one-shot events resume after
  // save/load.
  FollowScenarioSequence();
  if (s.cut > 0)
    s.cut = std::max(0.f, s.cut - dt);
  if (endingBlackoutSeconds > 0)
    endingBlackout = (std::min)(endingBlackoutSeconds, endingBlackout + dt);
  if (s.moving && s.knockID.empty()) {
    auto snap = brain->Capture();
    const float speed = s.moveID == "radio.target"
                            ? s.Tune("radioApproachSpeed", 400)
                            : config.chaseSpeed;
    auto movementFloor = LayerNavigation::AgentFloor(
        space, config.floorHeights[config.FloorAt(brain->GetPosition().y)],
        config.monsterRadius);
    const Vector3 from = brain->GetPosition();
    // A scripted target can be a prop on furniture (the 1F radio sits on a
    // console top). Stitch walks to the floor under it: on his own floor the
    // goal takes his height, or 3D arrival would never be reached.
    Vector3 goal = s.moveToGoal ? s.moveGoal : point(s.moveID);
    if (config.FloorAt(goal.y) == config.FloorAt(from.y))
      goal.y = from.y;
    snap.movement.Step(goal, speed, dt, config, movementFloor);
    brain->Restore(snap);
    // The AI's door handling is off while a script drives Stitch, so a shut
    // door in his way would stop a scripted walk for good: the 1F entrance
    // starts him behind the glass elevator's locked door. When he cannot
    // move, he opens the nearby doors he is allowed through, locked or not.
    // Content stepping waits out a locked cinematic (see the return below),
    // so those doors are swung here until they let him through. Reach is on
    // the floor plan (see placeMonster above).
    const bool stuck = !snap.movement.HasArrived() &&
                       PrototypeMath::Distance(from, brain->GetPosition()) < .01f;
    const bool contentWaits = s.cut > 0 || s.moveID == "radio.target";
    bool doorSwung = false;
    if (contentScene)
      for (auto &b : contentScene->gameplay) {
        if (!b.door || b.door->IsPassable() || StitchDoorBlocked(b) ||
            config.FloorAt(b.item.transform.position.y) != config.FloorAt(from.y) ||
            std::hypot(b.item.transform.position.x - from.x, b.item.transform.position.z - from.z) > 185.0f)
          continue;
        if (stuck && !b.door->state.targetOpen && KeepsBrokenArt(b.item.designID)) {
          // Break art: he knocks it down (the move waits while he knocks).
          if (s.knockID.empty())
            StartScenarioKnock(b.item);
          continue;
        }
        if (stuck && !b.door->state.targetOpen) {
          b.door->OpenForMonster(true, s.Tune("doorOpenTimePatrol", 1.5f));
          objectSounds->Trigger(b.item.id, "door", "Open", b.item.transform.position);
        }
        if (contentWaits && b.door->state.targetOpen) {
          b.door->Step(dt, false);
          doorSwung = true;
        }
      }
    if (doorSwung)
      StepContentGameplay(0); // moves the leaf and frees its collision
    s.moveTimeout -= dt;
    if (snap.movement.HasArrived()) {
      s.moving = false;
      s.moveToGoal = false;
    } else if (s.moveTimeout <= 0) {
      s.moving = false;
      s.moveToGoal = false;
      s.flags["movement.failed"] = true;
      s.subtitle =
          "Scenario movement blocked; inspect authored collision near " +
          s.moveID;
      Log::Write(LogLevel::Warning, "LevelScenario", s.subtitle);
    }
  }
  // Flag "pathtables" (1F, set by TRG01_08): walking to a sound he heard,
  // Stitch breaks a hiding table that lies across the straight line there
  // (his body width): first blow damages it, the second splits it, then he
  // walks on to the sound (pathresume). Broken tables are passed by. A map
  // that never sets the flag keeps the old behaviour.
  if (s.Flag("pathtables") && s.visible && !s.scriptMonster && !s.moving && s.cut <= 0 &&
      brain->GetState() == StitchState::Suspicious && brain->GetAction() == StitchAction::Moving &&
      std::none_of(s.runs.begin(), s.runs.end(), [](const auto &r) { return r.source == "pathtable"; })) {
    const Vector3 from = brain->GetPosition(), goal = brain->GetDestination();
    Vector3 shift = goal - s.pathTableGoal;
    shift.y = 0;
    if (!s.pathTableChecked || shift.Length() > 30) {
      s.pathTableChecked = true;
      s.pathTableGoal = goal;
      const ContentGameplayBinding *hit = nullptr;
      float hitT = 2;
      for (const auto &b : contentScene->gameplay) {
        if (b.table < 0 || b.destroyed || b.item.designID.empty() || tables[b.table]->IsBroken() ||
            config.FloorAt(b.item.transform.position.y) != config.FloorAt(from.y))
          continue;
        Matrix4x4 inverse;
        if (!b.item.transform.ToMatrix().GetAffineInverse(inverse))
          continue;
        const Vector3 p0 = inverse.TransformPoint(from), p1 = inverse.TransformPoint(goal);
        const Vector3 &scale = b.item.transform.scale;
        const float half[2] = {b.item.halfExtents.x + config.monsterRadius / (std::max)(.01f, std::abs(scale.x)),
                               b.item.halfExtents.z + config.monsterRadius / (std::max)(.01f, std::abs(scale.z))};
        const float start[2] = {p0.x, p0.z}, delta[2] = {p1.x - p0.x, p1.z - p0.z};
        float t0 = 0, t1 = 1;
        for (int axis = 0; axis < 2 && t0 <= t1; ++axis) {
          if (std::abs(delta[axis]) < 1e-4f) {
            if (std::abs(start[axis]) > half[axis])
              t1 = -1;
            continue;
          }
          float a = (-half[axis] - start[axis]) / delta[axis], c = (half[axis] - start[axis]) / delta[axis];
          if (a > c)
            std::swap(a, c);
          t0 = (std::max)(t0, a);
          t1 = (std::min)(t1, c);
        }
        if (t0 <= t1 && t0 < hitT) {
          hitT = t0;
          hit = &b;
        }
      }
      if (hit)
        Log::Write(LogLevel::Info, "LevelScenario", "pathtable break " + hit->item.designID);
      if (hit)
        s.runs.push_back({"pathtable",
                          {"break|" + hit->item.designID,
                           "pathresume|" + std::to_string(goal.x) + "|" + std::to_string(goal.y) + "|" + std::to_string(goal.z)}});
    }
  } else if (brain->GetState() != StitchState::Suspicious)
    s.pathTableChecked = false;
  // A single ordered script interpreter; no code evaluation or external process
  // execution.
  for (auto &run : s.runs) {
    // Timed shots run in parallel with movement, rather than starting their
    // countdown after arrival and adding a second delay to the cinematic.
    run.wait -= dt;
    if (run.arrive && (s.moving || ScenarioSequencePlaying()))
      continue;
    run.arrive = false;
    int budget = 32;
    while (run.wait <= 0 && run.next < run.lines.size() && budget-- > 0) {
      auto args = LevelDesign::Split(run.lines[run.next++]);
      if (args.empty() || args[0].empty())
        continue;
      auto a = [&](int n) -> std::string {
        return n < int(args.size()) ? args[n] : "";
      };
      auto num = [&](int n, float fallback) {
        try {
          return std::stof(a(n));
        } catch (...) {
          return fallback;
        }
      };
      auto op = a(0);
      // "trigger" = the volume that started this run (the glass patch stepped on).
      const auto where = [&](const std::string &id) {
        return id != "trigger" ? id : run.origin.empty() ? std::string("player") : run.origin;
      };
      if(op=="objectiveCustom"){s.objective=a(1);s.objectiveTarget=a(2);s.flags["ui.customObjective"]=true;continue;}
      if(op=="signal") {emittedEvents.emplace_back("signal",a(1));continue;}
      if(op=="door"||op=="shutter"||op=="enable") {
        if(auto* target=ScenarioBinding(a(1))) {
          if(op=="enable") {
            bool active=a(2)!="0";s.flags["disabled:"+a(1)]=!active;target->item.enabled=active;
            if(target->table>=0)deletedTables[target->table]=!active;
            if(target->obstacle<space.obstacles.size())space.obstacles[target->obstacle].enabled=active&&!(target->door&&target->door->IsPassable());
          } else if(target->door) {
            const bool wasOpen=target->door->state.targetOpen;
            bool open=a(2)=="open";bool locked=a(2)=="unlock"?false:target->door->state.locked;
            if(op=="shutter") {auto& sh=s.shutters[a(1)];if(sh.broken)continue;sh.closed=!open;sh.bash=0;locked=!open;}
            if(a(2)=="unlock"){s.flags["unlocked:"+a(1)]=true;target->door->SetState(false,target->door->state.targetOpen,target->door->state.opening);}
            else if(op=="shutter")target->door->Restore({locked,open,open?1.f:0.f});
            else target->door->SetState(locked,open,open?1.f:0.f);
            if(wasOpen!=target->door->state.targetOpen)emittedEvents.emplace_back(target->door->state.targetOpen?"open":"close",a(1));
          }
        }continue;
      }
      if (op == "flag") {
        s.flags[a(1)] = a(2) != "0";
        if (a(1) == "head.severed")
          s.visible = false;
        if (a(1) == "chase") {
          auto snap = brain->Capture();
          snap.state = StitchState::Chase;
          snap.action = StitchAction::Moving;
          snap.destination = player->GetPosition();
          brain->Restore(snap);
          s.scriptMonster = false;
        }
      } else if (op == "say")
        s.subtitle = a(1);
      else if (op == "radiosay") {
        // radiosay|radioID|text : typed above the radio (v5 4.8 / 8.6).
        s.radioSayID = a(1);
        s.radioSay = a(2);
        s.radioSaySince = s.time;
      } else if (op == "lightoff") {
        // lightoff|<light object id>[,<id>...][|0] : those lights go dark at
        // once and stay dark, even with Stitch beside them (no flicker); |0
        // lights them again. Object ids, since light names hold '|'. Kept as
        // flags so checkpoints restore them. Every other light keeps the
        // Stitch proximity flicker.
        // 네 번째 칸 <cue>는 켜져 있던 조명이 꺼지는 순간 낼 AudioCues 이름이다(lightoff|<ids>|1|spark).
        // 비우면 lamp_burst(전구 터짐, 엑셀 A4 스파크 폭발), none이면 소리를 내지 않는다.
        const std::string cue = a(3).empty() ? "lamp_burst" : a(3);
        for (const auto &id : LevelDesign::Split(a(1), ','))
          if (!id.empty()) {
            const bool off = a(2) != "0";
            // 컷신 건너뛰기 중에는 소리와 스파크를 내지 않는다.
            if (off && !s.Flag("lightoff:" + id) && !run.skipping)
              if (const auto object = ObjectID::Parse(id))
                if (auto *light = world->FindGameObject(*object)) {
                  if (cue != "none")
                    if (const auto *transform = light->GetComponent<TransformComponent>())
                      PlayReplicatedCue(cue, transform->GetWorldTransform().position);
                  // 같은 순간 그 조명의 스파크 VFX도 한 번 터뜨린다(호스트 화면만).
                  if (auto *lamp = light->GetComponent<ProximityLightComponent>())
                    lamp->RequestSparkBurst();
                }
            s.flags["lightoff:" + id] = off;
          }
      } else if (op == "lightsout" || op == "darken") {
        // Removed: radius / whole-map blackouts. Older maps that still hold
        // these lines load and run them as nothing.
      } else if (op == "skylight" || op == "fog") {
        // skylight|<object id>|<intensity>, fog|<object id>|<density> : one
        // value per object, kept as a flag "<op>:<id>:<value>".
        const std::string prefix = op + ":" + a(1) + ":";
        for (auto &[k, v] : s.flags)
          if (k.starts_with(prefix))
            v = false;
        s.flags[prefix + a(2)] = true;
      }
      else if (op == "objective")
        s.objective = a(1);
      else if (op == "stage") {
        int stage = int(num(1, 1));
        if (stage != s.stage)
          s.sectionDeaths = 0;
        s.stage = stage;
      } else if (op == "wait") {
        if (run.skipping)
          continue;
        run.wait = num(1, 1);
        break;
      } else if (op == "shot") {
        s.cameraID = a(1);
        s.subtitle = a(3);
        if (run.skipping)
          continue;
        s.cut = num(2, 2);
        if (s.cameraID == "b1.power.tour") {
          b1TourDuration = s.cut;
          auto *view = camera->GetGameObject()->GetComponent<TransformComponent>();
          b1TourStart = view->GetPosition();
          const auto forward = view->GetForwardVector();
          b1TourYaw = std::atan2(forward.x, forward.z) * 57.2957795f;
          b1TourPitch = std::atan2(-forward.y, std::hypot(forward.x, forward.z)) * 57.2957795f;
        }
        if (a(1) == "player.start" && playerUi && playerUi->transition > 0) { s.cut = playerUi->transitionDuration; }
        run.wait = s.cut;
        break;
      } else if (op == "sequence") {
        // sequence|<sequence name>: the cutscene moves the game Stitch itself
        // (his slot is bound to him) and the run waits for its end; skipping
        // applies its last values at once. Stitch stays the script's until a
        // later line hands him back.
        // sequence|name|holdLastFrame keeps the last shot under the ending fade.
        if (!StartScenarioSequence(a(1), run.skipping, a(2) == "holdLastFrame"))
          continue;
        if (run.skipping)
          continue;
        run.arrive = true;
        break;
      } else if (op == "spawn") {
        // spawn|point|ifInactive : only bring Stitch in if no earlier step did
        // (e.g. the player skipped the pamphlet scene).
        if (a(2) == "ifInactive" && s.Flag("monster.active"))
          continue;
        brain->Reset(point(where(a(1))));
        s.visible = true;
        s.flags["monster.active"] = true;
        s.scriptMonster = true;
      } else if (op == "move") {
        s.moveID = where(a(1));
        s.moveToGoal = false;
        // A plain move (no shot of its own) is gameplay, not cutscene: the
        // player walks while Stitch does. A skip ends before it, so Stitch
        // walks there as when the cutscene is watched instead of appearing
        // at its goal at once (TRG01_08: the table next to the stepped glass).
        if (run.skipping && args.size() <= 2)
          run.skipping = false;
        if (run.skipping) {
          placeMonster(point(s.moveID));
          s.scriptMonster = true;
          continue;
        }
        s.moving = true;
        s.scriptMonster = true;
        s.moveTimeout = 20;
        run.arrive = true;
        if (args.size() > 2) {
          // Optional parallel shot: movement completes during this locked view.
          s.cameraID = s.moveID;
          s.cut = run.wait = num(2, 8);
          s.subtitle = a(3);
        }
        break;
      } else if (op == "attack") {
        s.scriptMonster = true;
        s.moveID = a(1);
        auto snap = brain->Capture();
        snap.action = StitchAction::Smashing;
        snap.actionTime = 0;
        // Swing at the target, not wherever the walk left him facing.
        if (ScenarioBinding(a(1))) {
          Vector3 face = point(a(1)) - snap.movement.GetPosition();
          face.y = 0;
          if (face.Length() > 1)
            snap.movement.Reset(snap.movement.GetPosition(), std::atan2(face.x, face.z) * 57.2957795f);
        }
        brain->Restore(snap);
        s.attackTime = 0;
      } else if (op == "blackout") {
        // blackout|seconds|cue (the ending): the screen fades to black over
        // seconds and stays black (the To Be Continued screen draws over it).
        // cue is a 2D sound in AudioCues.json; one not there yet plays nothing.
        endingBlackoutSeconds = (std::max)(.01f, num(1, 1.5f));
        endingBlackout = run.skipping ? endingBlackoutSeconds : 0.f;
        s.subtitle.clear();
        s.cameraID.clear();
        if (!a(2).empty() && !audio.PlayInterface(a(2)))
          Log::Write(LogLevel::Info, "LevelScenario", "blackout: no sound for cue " + a(2) + " yet");
        if (run.skipping)
          continue;
        s.cut = endingBlackoutSeconds; // no HUD or player input while it darkens
        run.wait = endingBlackoutSeconds;
        break;
      } else if (op == "hunt") {
        // hunt|<door or shutter id> (QA B1-10): the pursuer goes to his side of
        // it and knocks it down, then comes through chasing. The security-room
        // vent uses it so a chase is not lost by crawling in.
        auto *b = ScenarioBinding(a(1));
        if (run.skipping || !b || !b->door || b->door->state.broken || !s.visible || !s.knockID.empty())
          continue;
        StartScenarioKnock(b->item);
        s.knockChase = true;
      } else if (op == "knock") {
        // knock|<door or shutter id>[|count] (design doc 2.4, C3): Stitch,
        // already spawned in front of it, knocks count times, one every
        // knockInterval, each with a thud and a shake. count defaults to the
        // object's inspector value breakKnockCount, else its kind's GameRules
        // count. The run waits for the last knock; break|<id> follows it.
        const auto *target = s.Find(a(1));
        int count = int(num(2, 0) + .5f);
        if (count <= 0 && target)
          count = target->breakKnockCount;
        if (count <= 0) {
          auto *b = ScenarioBinding(a(1));
          count = b && b->door ? ScenarioDoorBreakKnocks(*b->door)
                               : int(s.Tune("reinforcedDoorBreakCount", 10) + .5f);
        }
        const float interval = (std::max)(.05f, target && target->knockInterval > 0
                                                    ? target->knockInterval
                                                    : s.Tune("doorKnockInterval", 1));
        if (run.skipping)
          continue;
        s.scriptMonster = true;
        s.moveID = a(1);
        auto snap = brain->Capture();
        snap.action = StitchAction::Smashing;
        brain->Restore(snap);
        s.knockScriptID = a(1);
        s.knockScriptTime = 0;
        s.knockScriptInterval = interval;
        s.knockScriptCount = (std::max)(1, count);
        s.knockScriptDone = 0;
        run.wait = s.knockScriptCount * interval + .05f;
        break;
      } else if (op == "break") {
        // break|<hiding table> (TRG01_08): Stitch does not split a table from
        // across the room. He walks up beside it, swings (the first blow
        // cracks it), and the table breaks as the second blow lands. The
        // steps run as attack| / wait| / break|<id>|now right after this line.
        auto *tb = a(2) != "now" ? ScenarioBinding(a(1)) : nullptr;
        // 이미 부서진 책상은 건너뛴다. 휴게실 진입(PATROL01_SHOP)이 소리를 따라
        // 부수다 남은 책상을 차례대로 마저 부술 때, 부순 책상에서 다시 소리가 나지 않게 한다.
        if (tb && tb->table >= 0 && tb->destroyed)
          continue;
        std::optional<Vector3> stand;
        if (tb && tb->table >= 0 && !tb->destroyed && s.visible &&
            config.FloorAt(tb->item.transform.position.y) == config.FloorAt(brain->GetPosition().y)) {
          const auto &item = tb->item;
          const Matrix4x4 frame = item.transform.ToMatrix();
          Matrix4x4 inverse;
          if (frame.GetAffineInverse(inverse)) {
            const Vector3 at = brain->GetPosition();
            const Vector3 center = frame.TransformPoint(Vector3{});
            const Vector3 local = inverse.TransformPoint(at);
            const float base = std::atan2(local.x, local.z);
            const auto floorSpace = LayerNavigation::AgentFloor(
                space, config.floorHeights[config.FloorAt(at.y)], config.monsterRadius);
            // His side of the table first, then around it; a little further
            // out if props crowd every side.
            for (float extra : {0.f, 40.f, 80.f}) {
              for (float turn : {0.f, .5f, -.5f, 1.f, -1.f, 1.6f, -1.6f, 2.3f, -2.3f, 3.1416f}) {
                const float dx = std::sin(base + turn), dz = std::cos(base + turn);
                const float edge = (std::min)(
                    std::abs(dx) > 1e-3f ? item.halfExtents.x / std::abs(dx) : 1e9f,
                    std::abs(dz) > 1e-3f ? item.halfExtents.z / std::abs(dz) : 1e9f);
                const Vector3 rim = frame.TransformPoint(Vector3{dx * edge, 0, dz * edge});
                Vector3 out{rim.x - center.x, 0, rim.z - center.z};
                if (out.Length() < 1)
                  continue;
                Vector3 p = rim + out / out.Length() *
                                      (config.monsterRadius + s.Tune("tableSmashGap", 35) + extra);
                p.y = at.y;
                if (floorSpace.IsFree(p, config.monsterRadius, 296)) {
                  stand = p;
                  break;
                }
              }
              if (stand)
                break;
            }
          }
        }
        if (stand) {
          run.lines.insert(run.lines.begin() + std::ptrdiff_t(run.next),
                           {"attack|" + a(1), "wait|" + std::to_string((std::max)(.1f, config.smashTime - .05f)),
                            "break|" + a(1) + "|now"});
          s.moveID = a(1);
          s.moveGoal = *stand;
          s.moveToGoal = true;
          s.scriptMonster = true;
          if (run.skipping) {
            placeMonster(*stand);
            s.moveToGoal = false;
            continue;
          }
          Vector3 gap = *stand - brain->GetPosition();
          gap.y = 0;
          if (gap.Length() <= 40) {
            s.moveToGoal = false; // already beside it: swing at once
            continue;
          }
          s.moving = true;
          s.moveTimeout = 10;
          run.arrive = true;
          break;
        }
        ScenarioBreak(a(1));
        if (a(2) == "now" && s.attackTime >= 0) {
          // The table is split: the swing ends here, no blow on its pieces.
          s.attackTime = -1;
          auto snap = brain->Capture();
          snap.action = StitchAction::Waiting;
          snap.actionTime = 0;
          brain->Restore(snap);
        }
      }
      else if (op == "repair")
        ScenarioRepair(a(1));
      else if (op == "board") {
        // board|<belt id>: put the player on the belt's first path point
        // (ue.belt.0, else belt.start / belt.finish for the up belt) facing
        // down it, and start the ride (the conveyor door opening boards the
        // first descending ride at once).
        auto *belt = ScenarioBinding(a(1));
        if (!belt || s.ride > 0)
          continue;
        // The same door event may have started other runs after this one
        // (TRG02_15: conveyor.open + checkpoint). Let them run first, then save
        // their checkpoint here, in front of the door: a save cannot happen on
        // the belt, so a shredder death would otherwise go back to an older one.
        if (std::any_of(s.runs.begin(), s.runs.end(), [&](const auto &other) {
              return &other != &run && other.next == 0 && !other.lines.empty();
            })) {
          --run.next;
          run.wait = .001f;
          break;
        }
        CommitScenarioCheckpoint();
        const bool up = belt->item.role == "beltUp";
        const auto *from = s.Find(up ? "belt.finish" : "ue.belt.0");
        if (!from)
          from = s.Find(up ? "belt.finish" : "belt.start");
        const auto *next = up ? nullptr : s.Find("ue.belt.1");
        if (from) {
          player->Teleport(from->transform.position);
          if (next) {
            const Vector3 heading = next->transform.position - from->transform.position;
            if (heading.x * heading.x + heading.z * heading.z > 1)
              player->SetYaw(std::atan2(heading.x, heading.z) * 57.2957795f);
          }
        }
        UseScenarioInteraction(*belt);
      }
      else if (op == "smashloop") {
        // smashloop|<id>[|0]: Stitch stays at <id> (the broken hall radio)
        // and keeps smashing it on his own AI until patrol| or |0 ends it.
        // He still hears and chases; afterwards he comes back to it.
        for (auto &[k, v] : s.flags)
          if (k.starts_with("smashloop:"))
            v = false;
        s.smashLoopTime = -1;
        if (a(2) != "0") {
          s.flags["smashloop:" + a(1)] = true;
          s.flags["chase"] = false;
          brain->ChangeState(StitchState::Patrol);
          // On the floor below it (the radio sits on a stand).
          brain->SetPatrolRoute({Vector3{point(a(1)).x, brain->GetPosition().y, point(a(1)).z}}, 0.0f);
          auto walk = brain->Capture();
          walk.action = StitchAction::Moving; // not the scripted attack's Smash
          walk.actionTime = 0;
          // A player sound held back during the scripted Smash would start a chase
          // on the next step; the smash loop ignores player sounds.
          if (walk.deferredSound && walk.deferredSound->player) { walk.deferredSound.reset(); }
          brain->Restore(walk);
          s.scriptMonster = false;
        }
      } else if (op == "patrol") {
        s.flags["chase"] = false;
        for (auto &[k, v] : s.flags)
          if (k.starts_with("smashloop:"))
            v = false;
        s.smashLoopTime = -1;
        ApplyScenarioPatrolRoute(a(1));
        brain->ChangeState(StitchState::Patrol);
        auto patrol = brain->Capture();
        patrol.action = StitchAction::Moving;
        patrol.actionTime = 0;
        brain->Restore(patrol);
        s.scriptMonster = false;
      } else if (op == "noise") {
        // noise|point|radius|cue : cue defaults to glass_step; radius 0 = sound only;
        // cue "-" = no sound effect, only the stimulus Stitch hears (a lure to a spot
        // whose sound already played, e.g. the stepped glass at the end of TRG01_08).
        // point "player" = where the player stands; "trigger" = the volume that started the run.
        if (a(3) != "-")
          PlayReplicatedCue(a(3).empty() ? "glass_step" : a(3), point(where(a(1))));
        if (num(2, 1500) > 0)
          hearing->Emit(point(where(a(1))), num(2, 1500), SoundKind::Forced, false,
                        config.FloorAt(player->GetPosition().y), false, false, 10,
                        StitchState::Suspicious);
        // 유리를 밟은 소리(기본 큐)는 스티치가 듣는 범위를 노란 링으로 보여 준다.
        if (num(2, 1500) > 0 && (a(3).empty() || a(3) == "glass_step") && objectRings) {
          const Vector3 at = point(where(a(1)));
          objectRings->Show("glass.noise", {at.x, player->GetPosition().y, at.z}, num(2, 1500), 1.8f, false, true);
        }
      } else if (op == "heart")
        s.forceHeart = a(1) == "max";
      else if (op == "checkpoint") {
        // checkpoint|yaw : optional respawn facing (v5 4.14 SpawnFacing).
        s.saveRequested = true;
        s.saveFacing = a(1).empty() ? -1.f : num(1, -1);
      }
      else if (op == "pathresume") {
        // pathresume|x|y|z : end of a path-table break (flag "pathtables").
        // He goes on investigating the sound he was walking to.
        auto snap = brain->Capture();
        snap.state = StitchState::Suspicious;
        snap.action = StitchAction::Moving;
        snap.actionTime = 0;
        snap.stateTime = 0;
        snap.destination = Vector3{num(1, snap.destination.x), num(2, snap.destination.y), num(3, snap.destination.z)};
        snap.movement.InvalidatePath();
        brain->Restore(snap);
        s.scriptMonster = false;
        s.moving = false;
        s.moveToGoal = false;
        s.pathTableChecked = false;
      }
      else if (op == "roar") {
        auto snap = brain->Capture();
        snap.action = StitchAction::Roaring;
        snap.actionTime = 0;
        brain->Restore(snap);
        s.scriptMonster = true;
        if (run.skipping)
          continue;
        run.wait = config.roarTime;
        break;
      } else if (op == "level") {
        // level|<map path>|<arrival designID>|<fade seconds>: fade out, then
        // the host loads the map. Later lines of this run do not run here.
        BeginLevelTransition(a(1), a(2), num(3, 1.f));
        run.next = run.lines.size();
        break;
      } else if (op == "chapter") {
        const int chapter = int(num(1, 2));
        // 1F floor map: B1F is its own map. The host loads it after this update.
        if (!genericContentMode && chapter == 2 && !mapNextLevel.empty()) {
          RequestLevel(mapNextLevel, {});
          run.next = run.lines.size();
          break;
        }
        s.chapter = chapter;
        s.stage = 1;
        if(genericContentMode)continue;
        EnterBasementChapter();
      } else if (op == "clear") {
        // Finish darkening before releasing the sequence camera, even when skipped.
        endingBlackout = endingBlackoutSeconds;
        StopScenarioSequence();
        progress.stage = EscapeStage::Cleared;
        clearTime = gameTime;
        paused = true;
        SetCaptured(false);
      }
    }
  }
  std::erase_if(s.runs, [](const auto &r) {
    return r.next >= r.lines.size() && r.wait <= 0 && !r.arrive;
  });
  for(const auto& [event,target]:emittedEvents)ScenarioEvent(event,target);
  if (s.Flag("ending") && !s.Flag("ending.started")) {
    s.flags["ending.started"] = true;
    ScenarioEvent("signal", "arrival");
  }
  if(s.ride==3) {
    command={};auto* device=s.Find(s.rideID);
    if(!device)s.ride=0;
    else {
      s.rideElapsed+=dt;float t=std::clamp(s.rideElapsed/device->mechanismSeconds,0.f,1.f);
      auto matrix=device->transform.ToMatrix();player->Teleport(Vector3::Lerp(matrix.TransformPoint(device->entryPoint),matrix.TransformPoint(device->exitPoint),t));
      if(t>=1){s.ride=0;if(!device->completionFlag.empty())s.flags[device->completionFlag]=true;if(!device->successSignal.empty())ScenarioEvent("signal",device->successSignal);}
    }
  }
  // Stepping off the down belt (ride 4): a short walk from the belt edge to
  // the landing spot, input held, then the usual arrival.
  if (s.ride == 4) {
    command = {};
    s.rideElapsed += dt;
    const float seconds = (std::max)(.1f, s.Tune("beltStepOffSeconds", .7f));
    const float t = std::clamp(s.rideElapsed / seconds, 0.f, 1.f);
    const Vector3 travel = s.beltStepTo - s.beltStepFrom;
    const float eased = t * t * (3 - 2 * t);
    if (std::hypot(travel.x, travel.z) > 1)
      player->SetYaw(PrototypeMath::ApproachAngle(player->GetYaw(),
                                                  std::atan2(travel.x, travel.z) * 57.2957795f,
                                                  PrototypeMath::Response(14.f, dt)));
    player->Place(s.beltStepFrom + travel * eased,
                  t < 1 ? std::hypot(travel.x, travel.z) / seconds : 0.f);
    if (t >= 1)
      FinishBeltRide(s.beltStepUp, &s.beltStepTo);
  }
  // 벨트 신호탑 (belt.seg.N 구간 → belt.tower.N). 하행은 구간 트리거가 켜고, 상행(ride 2)은 트리거를
  // 돌리지 않으므로 여기서 플레이어가 지나가는 구간의 탑을 켠다. 탑불이 켜지는 순간 스파크 "탁".
  for (std::size_t n = 1; n < beltTowerLit.size(); ++n) {
    const std::string seg = "belt.seg." + std::to_string(n), tower = "belt.tower." + std::to_string(n);
    const auto *volume = s.Find(seg);
    if (!volume)
      break;
    if (s.ride == 2 && !s.Flag(tower) && scenarioOverlaps->Contains(seg))
      s.flags[tower] = true;
    const bool lit = s.Flag(tower);
    if (lit && !beltTowerLit[n] && s.ride > 0)
      PlayReplicatedCue("spark", volume->transform.position);
    beltTowerLit[n] = lit;
  }
  // Both belts are walked on freely (StepBeltRide, after the player's own
  // step). Here the up ride (ride 2) only counts its warning lights.
  if (s.ride == 2) {
    s.rideElapsed += dt;
    {
      int count =
          std::min(5, int(s.rideElapsed / s.Tune("beltAlarmInterval", 1.15f)));
      while (s.alarmCount < count) {
        ++s.alarmCount;
        ScenarioEvent("signal", "belt.warning");
        if (s.alarmCount == 5) {
          s.monsterBelt = 0;
          s.beltLandTime = -1;
          ScenarioEvent("signal", "belt.monster");
        }
      }
    }
  }
  monsterBeltStepping = false;
  if (s.monsterBelt >= 0) {
    s.monsterBelt += dt;
    auto a = point("belt.finish"), b = point("belt.start");
    const float length = BeltPath::Length(a, b),
                speed = s.Tune("monsterBeltSpeed", 300);
    // He leaves the belt beside the conveyor door (not at its far end) and
    // walks out through the door to b1.top, like the player.
    const Vector3 top = point("b1.top");
    const float exitDistance = BeltExitDistance(a, b);
    const Vector3 exitPoint = BeltPath::Position(a, b, exitDistance / length);
    const float stepLength = std::hypot(top.x - exitPoint.x, top.z - exitPoint.z);
    const float total = exitDistance + stepLength;
    // CS02_03: Stitch rides up fast behind the player but never passes him.
    // While the player still rides up, Stitch stays monsterBeltGap cm behind
    // the player's belt distance, so he reaches b1.top only after the player
    // has stepped off (at least gap / speed seconds later).
    if (s.ride == 2 || (s.ride == 4 && s.beltStepUp)) {
      const float playerDistance = (std::max)(0.f, s.beltS);
      const float limit = (std::max)(
          0.f, playerDistance - s.Tune("monsterBeltGap", 600));
      s.monsterBelt = (std::min)(s.monsterBelt, limit / speed);
    } else if (s.ride <= 0) {
      // Landing grace: Stitch steps off the belt only beltLandGraceSeconds
      // after the player did, so the player is not caught right at the top.
      // He slows to reach the end exactly when the grace runs out.
      if (s.beltLandTime < 0)
        s.beltLandTime = s.time;
      const float wait = s.Tune("beltLandGraceSeconds", 5) - (s.time - s.beltLandTime);
      if (wait > 0) {
        const float before = (std::max)(0.f, s.monsterBelt - dt) * speed,
                    remaining = (std::max)(0.f, total - before),
                    step = (std::min)(dt * speed, remaining * dt / (std::max)(wait, dt));
        s.monsterBelt = (std::min)(s.monsterBelt,
                                   (std::min)(before + step, total - 1.f) / speed);
      }
    }
    const float travelled = s.monsterBelt * speed;
    auto snap = brain->Capture();
    Vector3 stitchAt, heading;
    if (travelled <= exitDistance) {
      // He climbs facing up the belt, toward the player riding ahead of him
      // (yaw = atan2(x, z) in degrees). The Climb clip plants his hands on the
      // shaft walls at his sides.
      stitchAt = BeltPath::Position(a, b, travelled / length);
      heading = b - a;
    } else {
      const float k = stepLength > 1 ? std::clamp((travelled - exitDistance) / stepLength, 0.f, 1.f) : 1.f;
      stitchAt = Vector3::Lerp(exitPoint, Vector3{top.x, exitPoint.y + (top.y - exitPoint.y) * k, top.z}, k);
      heading = top - exitPoint;
      monsterBeltStepping = true;
    }
    snap.movement.Reset(stitchAt, std::hypot(heading.x, heading.z) > 1
                                      ? std::atan2(heading.x, heading.z) * 57.2957795f
                                      : snap.movement.GetYaw());
    brain->Restore(snap);
    s.visible = true;
    s.scriptMonster = true;
    if (travelled >= total) {
      s.monsterBelt = -1;
      s.beltLandTime = -1;
      monsterBeltStepping = false;
      brain->Reset(top);
      brain->ChangeState(StitchState::Chase);
      s.flags["chase"] = true;
      s.scriptMonster = false;
    }
  }
  // Reach the blocked door before banging; the same rule serves both traps.
  // v5 5.1.3 (2008): one knock per doorKnockInterval; the door breaks on its
  // kind's knock. Confinement: roar -> knocks -> break -> roar. Opening the
  // door mid-knock (or mid-roar) is an instant chase.
  s.knockSkipTime = (std::max)(0.f, s.knockSkipTime - dt);
  if (!s.knockID.empty()) {
    auto *b = ScenarioBinding(s.knockID);
    const bool brokenOut = b && b->door && b->door->state.broken;
    if (!b || !b->door || (b->door->state.targetOpen && !(brokenOut && s.knockBroken))) {
      // v5 5.1.3: the player opening the door mid-knock is caught at once.
      if (b && b->door && b->door->state.targetOpen && !brokenOut && s.visible)
        ChaseAfterKnock();
      s.knockID.clear();
      s.knockRoar = 0;
      s.knockTrapped = s.knockBroken = false;
    } else {
      auto snap = brain->Capture();
      bool knockDone = false, gaveUp = false;
      if (s.knockRoar > 0) {
        snap.action = StitchAction::Roaring;
        s.knockRoar -= dt;
        if (s.knockRoar <= 0) {
          s.knockRoar = 0;
          if (s.knockBroken) {
            snap.action = StitchAction::Moving;
            knockDone = true;
          }
        }
      } else if (const float gap = PrototypeMath::Distance(brain->GetPosition(), s.knockPoint); gap > 18) {
        // A knock spot he cannot reach (behind a wall, inside a no-entry
        // room) must not hold him walking on the spot for ever.
        if (gap < s.knockApproachBest - 20) {
          s.knockApproachBest = gap;
          s.knockApproachStall = 0;
        } else if ((s.knockApproachStall += dt) >= (snap.movement.GetPath().empty() && s.knockApproachStall > dt
                                                        ? 1.f // no route there at all
                                                        : s.Tune("knockGiveUpSeconds", 4))) {
          Log::Write(LogLevel::Info, "LevelScenario", "Stitch cannot reach " + s.knockID + " to knock; gives up");
          gaveUp = knockDone = true;
          snap.movement.InvalidatePath();
          s.knockSkipID = s.knockID;
          s.knockSkipTime = s.Tune("knockGiveUpSeconds", 4) * 2.5f;
        }
        if (!gaveUp) {
          auto movementFloor = LayerNavigation::AgentFloor(
              space, config.floorHeights[config.FloorAt(brain->GetPosition().y)],
              config.monsterRadius);
          snap.movement.Step(s.knockPoint, config.chaseSpeed, dt, config,
                             movementFloor);
        }
        snap.action = StitchAction::Moving;
      } else {
        snap.action = StitchAction::Smashing;
        s.knockTime += dt;
        const float interval = b->door->knockIntervalOverride > 0 ? b->door->knockIntervalOverride
                                                                  : s.Tune("doorKnockInterval", 1);
        int count = int(s.knockTime / std::max(.01f, interval));
        if (count > s.knockCount) {
          s.knockCount = count;
          PlayReplicatedCue("door_knock", point(s.knockID));
          StitchImpactShake(point(s.knockID), 0.45f);
          if (b->door->Knock(ScenarioDoorBreakKnocks(*b->door))) {
            Log::Write(LogLevel::Info, "LevelScenario", "Stitch breaks " + s.knockID);
            const std::string id = s.knockID;
            ScenarioBreak(id);
            ScenarioEvent("break", id);
            if (s.knockTrapped) {
              s.knockBroken = true;
              s.knockRoar = config.roarTime;
              snap.action = StitchAction::Roaring;
              PlayReplicatedCue("roar", brain->GetPosition());
            } else {
              snap.action = StitchAction::Moving;
              knockDone = true;
            }
          }
        }
      }
      brain->Restore(snap);
      if (knockDone) {
        s.knockID.clear();
        s.knockTrapped = s.knockBroken = false;
      }
      // v5 5.1.3: through the broken door a pursuer comes chasing; an
      // investigating Stitch carries on to his sound.
      if (knockDone && s.knockChase)
        ChaseAfterKnock();
    }
  }
  // Generator/belt alarms are explicit forced noises, separate from normal
  // hearing.
  // Design: an alarm calls Stitch, and he keeps bashing the blocking shutter
  // after the noise stops until he gives up (brain back to Patrol) or starts
  // chasing the player.
  if (s.alarmTime > 0)
    s.flags["alarm.pursuit"] = true;
  else if (s.Flag("alarm.pursuit") &&
           brain->GetState() != StitchState::Suspicious)
    s.flags["alarm.pursuit"] = false;
  if (s.alarmTime > 0 || s.Flag("alarm.pursuit")) {
    auto target = point(s.alarmSource.empty()?(s.Flag("alarm.generator") ? "generator" : "belt.panel"):s.alarmSource);
    if (s.alarmTime > 0) {
      s.alarmTime -= dt;
      // 기획서 4.5: 유인용 인형·라디오 > 플레이어 > 사물(발전기 등). 장치 경보는
      // 사물 소리 순위라 유인용 인형이 먼저 끌고, 들리는 플레이어 소리도
      // 먼저 쫓는다. 들리는 범위는 그대로 같은 층 전체이며 벽에 막히지 않는다
      // (발전기: "거리와 관계없이 발전실로 의심 이동").
      hearing->Emit(target, 99999, SoundKind::Object, false,
                    config.FloorAt(target.y), false, true, 100,
                    StitchState::Suspicious, true);
    }
    // 숨어 있는(아직 나오지 않은) 스티치는 경보에 끌려가 셔터를 부수지 않는다.
    for (auto &[id, sh] : s.shutters)
      if (s.visible && sh.closed && !sh.broken) {
        if (const auto *door=s.Find(id); door && (!door->breakable || door->monsterCannotOpen)) continue;
        // Only the enclosing room's shutter or the alarm room's entrance
        // obstructs this alarm route. A neighbouring closed room is unrelated.
        if(const auto *door=s.Find(id);door&&(!door->ownerRoom.empty()||!door->triggerTarget.empty())) {
          const auto *room=s.Find(door->ownerRoom.empty()?door->triggerTarget:door->ownerRoom);
          if(room&&!ScenarioContains(*room,brain->GetPosition())&&!ScenarioContains(*room,target))continue;
        }
        auto p = point(id);
        if (config.FloorAt(brain->GetPosition().y) == config.FloorAt(p.y) &&
            PrototypeMath::Distance(brain->GetPosition(), p) < 600) {
          Vector3 delta = brain->GetPosition() - p;
          delta.y = 0;
          float distance = std::max(1.f, delta.Length());
          if (distance > 130) {
            auto snap = brain->Capture();
            Vector3 approach = p + delta * (90.f / distance);
            approach.y = brain->GetPosition().y;
            auto movementFloor = LayerNavigation::AgentFloor(
                space,
                config.floorHeights[config.FloorAt(brain->GetPosition().y)],
                config.monsterRadius);
            snap.movement.Step(approach, config.chaseSpeed, dt, config,
                               movementFloor);
            brain->Restore(snap);
            s.flags["alarm.driving"] = true;
            continue;
          }
          // Keep saved damage in the original seconds unit. Generator noise
          // gives time to learn five timings; explicit belt alarms keep their
          // original threat rate and previously accumulated damage.
          sh.bash += dt*s.Tune("shutterBreakSeconds",3.2f)/s.ShutterBreakDuration(s.Flag("alarm.generator"),id);
          if(int(s.time)!=int(s.time-dt))PlayReplicatedCue("door_knock",p);
          if (sh.bash >= s.Tune("shutterBreakSeconds", 3.2f)) {
            sh.closed = false;
            sh.broken = true;
            s.flags["alarm.pursuit"] = false;
            ScenarioBreak(id);
          }
        }
      }
  }
  StepSmashLoop(dt);
  const auto control = CurrentStitchControl();
  bool canStartLureSmash = control == StitchControl::Brain && !sequenceDrivesMonster;
  for (auto &l : s.lures) {
    l.elapsed += dt;
    l.next -= dt;
    auto *b = ScenarioBinding(l.id);
    if (!b)
      continue;
    // R7: a lure in a no-entry room (toilet) calls Stitch only to its
    // entrance. Once he has listened there for it, its sound is ignored and
    // he never breaks it through the wall. The sound itself still plays.
    const bool lureNoEntry = InStitchNoEntry(b->lurePosition);
    if (lureNoEntry && !l.unreachable && brain->GetState() == StitchState::Suspicious &&
        brain->GetAction() != StitchAction::Moving &&
        PrototypeMath::Distance(brain->GetDestination(), b->lurePosition) < 60) {
      l.unreachable = true;
      l.investigating = false;
    }
    // v5 4.7.1·4.7.2: Stitch breaks a lure doll or radio he finds within
    // LureBreakDist (130 cm, same floor). A broken one cannot be used again;
    // he then behaves as on reaching a sound while suspicious.
    // Each Smash clip has one strike. The second play breaks the lure.
    if (canStartLureSmash && !b->destroyed && !lureNoEntry && brain->GetState() != StitchState::Chase &&
        config.FloorAt(brain->GetPosition().y) == config.FloorAt(b->lurePosition.y) &&
        PrototypeMath::Distance(brain->GetPosition(), b->lurePosition) <=
            s.Tune("lureBreakDistance", 130)) {
      b->lureRemaining = 0; // the sound stops as he raises his arm
      audio.StopCue(l.radio ? "radio_loop" : "lure_duck");
      audio.StopCue("radio_on");
      l.smash = 0;
      canStartLureSmash = false;
      auto strike = brain->Capture();
      const Vector3 toLure = b->lurePosition - strike.movement.GetPosition();
      strike.movement.Reset(strike.movement.GetPosition(),
                            std::hypot(toLure.x, toLure.z) > 1 ? std::atan2(toLure.x, toLure.z) * 57.2957795f
                                                               : strike.movement.GetYaw());
      strike.action = StitchAction::Smashing;
      strike.actionTime = 0;
      brain->Restore(strike);
      continue;
    }
    if (l.smash >= 0) {
      const auto smashClip = stitchCharacter.clips.find("smash");
      const float clipDuration = animator && smashClip != stitchCharacter.clips.end()
                                     ? animator->GetClipDuration(smashClip->second) : 0.0f;
      const float cycle = clipDuration > 0.002f ? clipDuration : std::max(0.1f, config.smashTime);
      const float firstStrike = std::clamp(s.Tune("lureSmashStrike", config.smashStrikeTime),
                                           0.001f, cycle - 0.001f);
      const float secondStrike = cycle + firstStrike;
      const float before = l.smash;
      if (control != StitchControl::LureSmash || sequenceDrivesMonster ||
          (b->destroyed && before < secondStrike)) {
        l.smash = -1;
        continue;
      }
      l.smash += dt;
      if (before < firstStrike && l.smash >= firstStrike)
        StitchImpactShake(b->lurePosition, 0.75f);
      if (before < secondStrike && l.smash >= secondStrike) {
        ScenarioBreak(l.id);
        ScenarioEvent("signal", "lure.broken");
      }
      if (l.smash < 2 * cycle) {
        // Present the phase of the current play, including the second recovery.
        auto strike = brain->Capture();
        strike.action = StitchAction::Smashing;
        strike.actionTime = std::fmod(l.smash, cycle);
        brain->Restore(strike);
        continue;
      }
      l.smash = -1;
      // Breaking the source is the arrival of an investigated sound.
      auto arrived=brain->Capture();arrived.state=StitchState::Suspicious;arrived.action=StitchAction::Listening;arrived.actionTime=0;arrived.destination=brain->GetPosition();arrived.movement.InvalidatePath();brain->Restore(arrived);l.investigating=false;
      continue;
    }
    // Design: once Stitch heads for a lure he investigates it to the end.
    // After the sound stops he keeps that target (it still outranks the
    // player's noises) until he reaches it or lureInvestigateSeconds pass.
    if (l.elapsed >= b->item.mechanismSeconds || b->destroyed) {
      // The radio broadcast (19.8 s) is longer than its play time: cut it as
      // the lure falls silent. The duck's own run already winds down.
      if (l.radio && l.elapsed - dt < b->item.mechanismSeconds)
        audio.StopCue("radio_loop");
      Vector3 toLure = brain->GetDestination() - b->lurePosition;
      toLure.y = 0;
      if (!l.investigating && brain->GetState() == StitchState::Suspicious &&
          toLure.Length() < 60)
        l.investigating = true;
      if (l.investigating && !l.unreachable)
        hearing->Emit(b->lurePosition, b->item.mechanismRadius, SoundKind::Lure,
                      false, config.FloorAt(b->lurePosition.y), false, false,
                      1000, StitchState::Suspicious);
      continue;
    }
    // A lure (duck or radio) starts its sound lureSoundStart seconds after release.
    const float soundStart = ResolveLure(b->item).soundStart;
    if (l.elapsed < soundStart)
      continue;
    // Design: the radio crackles quietly first (3.2s), then plays loud for
    // the rest of its mechanismSeconds (13.2s total = 3.2 + 10). Both phases
    // follow its sound start.
    if (l.radio && l.elapsed - soundStart < s.Tune("radioCrackleSeconds", 3.2f)) {
      if (l.next <= 0 && l.crackles < 5) {
        // 라디오 켜기(다이얼 딸깍 → 치지직 2.4초) 한 번이 치지직 구간을 채운다.
        if (l.crackles == 0)
          PlayReplicatedCue("radio_on", b->lurePosition);
        l.crackles = 5;
        l.next = s.Tune("radioCrackleSeconds", 3.2f);
      }
      continue;
    }
    if (!l.unreachable)
      hearing->Emit(b->lurePosition, b->item.mechanismRadius, SoundKind::Lure,
                    false, config.FloorAt(b->lurePosition.y), false, false, 1000,
                    StitchState::Suspicious);
    // 오리·라디오가 울리는 동안 소리가 퍼지는 범위(스티치가 듣는 반경)를 노란 링으로 그린다.
    if (objectRings)
      objectRings->Show("lure:" + b->item.id, b->lurePosition, b->item.mechanismRadius, 0.15f);
    if (l.next <= 0) {
      // A lure's own Sound Wav / Sound Volume replace the shared tick.
      // Without one: the radio plays its music-box broadcast, the duck its
      // wind-up run (태엽 → 꽥 반복 → 풀림), once each; both stop when the
      // lure ends or breaks (StopCue in the smash and lure-end paths).
      if (l.radio || b->item.sound.wav.empty()) {
        l.next = 1e6f;
        PlayReplicatedCue(l.radio ? "radio_loop" : "lure_duck", b->lurePosition, l.radio ? 1.0f : b->item.sound.volume);
      } else {
        l.next = ResolveLure(b->item).soundInterval;
        PlayReplicatedCue("lure_tick", b->lurePosition, b->item.sound.volume, b->item.sound.wav);
      }
    }
  }
  std::erase_if(s.lures, [&](const auto &l) {
    auto *b = ScenarioBinding(l.id);
    if (!b)
      return true;
    if (l.smash >= 0)
      return false; // keep the attack through the second clip's recovery
    if (l.elapsed < b->item.mechanismSeconds && !b->destroyed)
      return false;
    Vector3 away = brain->GetPosition() - b->lurePosition;
    away.y = 0;
    return !l.investigating || away.Length() < s.Tune("lureArriveDistance", 150) ||
           brain->GetState() == StitchState::Chase ||
           l.elapsed >= b->item.mechanismSeconds + s.Tune("lureInvestigateSeconds", 10);
  });
  // Engine Begin/EndOverlap owns contact state. Consume it in document order
  // on the simulation tick, keeping cut/ride deferral and checkpoint inside
  // state separate from physical contact state. Never run scripts in callbacks.
  // The down belt (ride 1) is walked freely, so the volumes along it (belt.seg
  // -> signal tower lights) must fire while the player passes them.
  if (s.cut <= 0 && (s.ride <= 0 || s.ride == 1))
    for (const auto &item : contentScene->document.items) {
      if (item.triggerEvent != "enter" || !item.enabled || s.Flag("disabled:"+item.designID) ||
          !ContentRootActive(item))
        continue;
      if (!genericContentMode && ((s.chapter == 1 && item.designID.starts_with("TRG02")) ||
          (s.chapter == 2 && item.designID.starts_with("TRG01"))))
        continue;
      bool inside = scenarioOverlaps->Contains(item.designID);
      if (inside && !s.inside.contains(item.designID)) {
        // Dispatch just this volume (other overlapping enter volumes retain
        // their own tests).
        const auto *script =
            item.triggerTarget.empty() ? &item : s.Find(item.triggerTarget);
        if (script &&
            (!script->triggerOnce || !s.fired.contains(script->designID)) &&
            ScenarioCondition(item.triggerCondition) &&
            ScenarioCondition(script->triggerCondition)) {
          s.fired.insert(script->designID);
          s.runs.push_back({script->designID,
                            LevelDesign::Split(script->triggerActions, '\n')});
          s.runs.back().origin = item.designID; // the volume stepped into
          Log::Write(LogLevel::Info, "LevelScenario", "run " + script->designID + " (enter " + item.designID + ")");
        }
      }
      if (inside)
        s.inside.insert(item.designID);
      else
        s.inside.erase(item.designID);
    }
  for (const auto &i : contentScene->document.items)
    if (i.role == "oneway" && ScenarioContains(i, player->GetPosition())) {
      Matrix4x4 inverse;
      if (i.transform.ToMatrix().GetAffineInverse(inverse)) {
        auto q = inverse.TransformPoint(player->GetPosition());
        // Authored local +Z (exhibit) -> -Z (hall), including rotated
        // placements.
        if (q.z < 0) {
          q.z = -i.halfExtents.z - config.playerRadius - 5;
          player->Teleport(i.transform.ToMatrix().TransformPoint(q));
        }
      }
    }
  // heart|max (TRG01_05, the run to the toilets) is a scare for the player
  // only: it must not make the heartbeat a 15 m sound that sets Stitch on her.
  // He chases there only for what she does (a wrong step, a run).
  heart->SetForced(s.forceHeart);
  StepBarrierWait(dt);
  monsterPlaced = s.visible;
  FilterScenarioPatrol();
  aiEnabled = CurrentStitchControl() == StitchControl::Brain;
  // A checkpoint waits for the scripts in flight to finish, but not for the
  // ambient ones: lights, fog, subtitles and signals touch neither Stitch, the
  // camera nor the player, and runs are saved and resumed with the checkpoint.
  // LIGHT01_DEAD_SPARK re-signals itself for as long as the 1F rooms are dark,
  // which held every later checkpoint (toilet, exhibit) and a death went back
  // to the start of the map.
  const auto ambientRun = [](const LevelDesign::Run &run) {
    if (run.arrive)
      return false;
    for (std::size_t line = run.next; line < run.lines.size(); ++line) {
      const auto args = LevelDesign::Split(run.lines[line]);
      const std::string op = args.empty() ? std::string() : args[0];
      if (op.empty() || op == "wait" || op == "lightoff" || op == "skylight" || op == "fog" ||
          op == "signal" || op == "say" || op == "radiosay" || op == "objective" ||
          op == "objectiveCustom" || op == "stage")
        continue;
      if (op == "flag" && args.size() > 1 && args[1] != "chase" && args[1] != "head.severed")
        continue;
      return false;
    }
    return true;
  };
  if (s.saveRequested && s.cut <= 0 && std::all_of(s.runs.begin(), s.runs.end(), ambientRun))
    CommitScenarioCheckpoint();
  RefreshScenarioVisuals();
  // Do not release the player before the radio attack is armed, even if a
  // designer changes the cinematic route or speed beyond its nominal shot.
  return s.cut > 0 || (s.moving && s.moveID == "radio.target") || scenarioSequence || (s.ride > 0 && s.ride != 1 && s.ride != 2) ||
         progress.stage == EscapeStage::Cleared;
}
// LV02 down belt (design doc 2.3, C1). The player walks on the belt himself.
// It pushes him toward the shredder at beltDownSpeed; walking up cancels at
// most beltUpstreamAllowance of that, so he can hold his place but never climb.
// Sideways he moves freely within beltWidth. Stepping over the side inside the
// belt.side.exit volume gets off at b1.landing; reaching the end of the path
// (ue.belt.0, 1, 2 ... in order, else belt.start -> belt.finish) is the shredder.
void BabyDollApplication::StepBeltRide(float dt) {
  if (!levelScenario || (levelScenario->ride != 1 && levelScenario->ride != 2) ||
      player->GetMode() != PlayerMode::Moving || dt <= 0)
    return;
  auto &s = *levelScenario;
  // The up belt (ride 2) runs the same path the other way, carrying the
  // player to the top at beltUpSpeed; at the top he steps off to b1.top.
  const bool up = s.ride == 2;
  std::vector<Vector3> path;
  for (int n = 0; n < 32; ++n) {
    const auto *m = s.Find("ue.belt." + std::to_string(n));
    if (!m)
      break;
    path.push_back(m->transform.position);
  }
  if (path.size() < 2) {
    const auto *a = s.Find("belt.start"), *b = s.Find("belt.finish");
    if (!a || !b) {
      FinishBeltRide(false);
      return;
    }
    path = {a->transform.position, b->transform.position};
  }
  if (up)
    std::reverse(path.begin(), path.end());
  float total = 0;
  for (std::size_t n = 1; n < path.size(); ++n)
    total += (path[n] - path[n - 1]).Length();
  // Point on the path at distance d, and the belt's level running direction there.
  const auto at = [&](float d, Vector3 &forward) {
    for (std::size_t n = 1; n < path.size(); ++n) {
      const Vector3 segment = path[n] - path[n - 1];
      const float length = segment.Length();
      if (d <= length || n + 1 == path.size()) {
        const Vector3 level{segment.x, 0, segment.z};
        if (level.Length() > .001f)
          forward = level / level.Length();
        return path[n - 1] + segment * std::clamp(length > .001f ? d / length : 1.f, 0.f, 1.f);
      }
      d -= length;
    }
    return path.back();
  };
  if (s.beltS < 0) {
    // Just boarded (walked in or [타기]): start from the nearest point on the
    // path and the player's own sideways offset, so boarding does not snap.
    const Vector3 p = player->GetPosition();
    float best = 1e30f, travelled = 0;
    s.beltS = 0;
    s.beltU = 0;
    for (std::size_t n = 1; n < path.size(); ++n) {
      const Vector3 segment = path[n] - path[n - 1];
      const float length = segment.Length();
      const float t = length > .001f ? std::clamp((p - path[n - 1]).Dot(segment) / (length * length), 0.f, 1.f) : 0.f;
      const Vector3 q = path[n - 1] + segment * t;
      if (const float d = (p - q).Dot(p - q); d < best) {
        best = d;
        s.beltS = travelled + t * length;
        const Vector3 level{segment.x, 0, segment.z};
        const Vector3 f = level.Length() > .001f ? level / level.Length() : Vector3{0, 0, -1};
        s.beltU = (p - q).Dot(Vector3{-f.z, 0, f.x});
      }
      travelled += length;
    }
  }
  Vector3 forward{0, 0, -1};
  at(s.beltS, forward);
  const Vector3 side{-forward.z, 0, forward.x};
  const Vector3 walk = player->GetVelocity();
  const float push = up ? s.Tune("beltUpSpeed", 190) : s.Tune("beltDownSpeed", 260);
  const float along = (std::max)(walk.Dot(forward), -s.Tune("beltUpstreamAllowance", push)) + push;
  s.beltS = (std::max)(0.f, s.beltS + along * dt);
  const Vector3 centre = at(s.beltS, forward);
  float sideways = s.beltU + walk.Dot(side) * dt;
  const float half = (std::max)(0.f, s.Tune("beltWidth", 240) * .5f - config.playerRadius);
  if (std::abs(sideways) > half) {
    const auto *exit = up ? nullptr : s.Find("belt.side.exit");
    if (exit && ScenarioContains(*exit, centre + side * sideways)) {
      // Step off over beltStepOffSeconds to belt.side.exit.land (else
      // b1.landing) instead of appearing there (ride 4, StepScenario).
      const auto *land = s.Find("belt.side.exit.land");
      if (!land)
        land = s.Find("b1.landing");
      s.ride = 4;
      s.rideElapsed = 0;
      s.beltStepUp = false;
      s.beltStepFrom = centre + side * std::clamp(sideways, -half, half);
      s.beltStepTo = land ? land->transform.position : s.beltStepFrom;
      player->Place(s.beltStepFrom, std::hypot(walk.x, walk.z));
      return;
    }
    sideways = std::clamp(sideways, -half, half);
  }
  s.beltU = sideways;
  const float walkSpeed = std::hypot(walk.x, walk.z);
  player->Place(centre + side * sideways, walkSpeed);
  // The player's own step turns the body from how far it moved, which the belt
  // overrides; turn it toward the walking direction here instead.
  if (walkSpeed > 2.f)
    player->SetYaw(PrototypeMath::ApproachAngle(player->GetYaw(),
                                                std::atan2(walk.x, walk.z) * 57.2957795f,
                                                PrototypeMath::Response(14.f, dt)));
  // Up belt: step off beside the conveyor door (its projection on the path),
  // not at the far end of the belt, and walk out through the door to b1.top.
  float upExit = total - 1;
  if (const auto *door = up ? s.Find("conveyor.door") : nullptr) {
    float best = 1e30f, travelled = 0;
    for (std::size_t n = 1; n < path.size(); ++n) {
      const Vector3 segment = path[n] - path[n - 1];
      const float length = segment.Length();
      const Vector3 flat{segment.x, 0, segment.z};
      const Vector3 rel{door->transform.position.x - path[n - 1].x, 0,
                        door->transform.position.z - path[n - 1].z};
      const float t = flat.Dot(flat) > .001f ? std::clamp(rel.Dot(flat) / flat.Dot(flat), 0.f, 1.f) : 0.f;
      const Vector3 off = rel - flat * t;
      if (const float d = off.Dot(off); d < best) {
        best = d;
        upExit = (std::min)(total - 1, travelled + t * length);
      }
      travelled += length;
    }
  }
  if (up && s.beltS >= upExit) {
    // Top of the up belt: walk off to b1.top (ride 4) instead of appearing there.
    const auto *top = s.Find("b1.top");
    s.ride = 4;
    s.rideElapsed = 0;
    s.beltStepUp = true;
    s.beltStepFrom = player->GetPosition();
    s.beltStepTo = top ? top->transform.position : s.beltStepFrom;
    return;
  }
  if (!up && s.beltS >= total - s.Tune("beltShredderMargin", 40)) {
    s.ride = 0;
    BeginHazardDeath();
  }
}
float BabyDollApplication::BeltExitDistance(const Vector3 &a, const Vector3 &b) const {
  // Distance along the straight belt (BeltPath, a = belt.finish -> b =
  // belt.start) beside the conveyor door; the whole length without one.
  const float length = BeltPath::Length(a, b);
  const auto *door = levelScenario ? levelScenario->Find("conveyor.door") : nullptr;
  const float horizontal = std::hypot(b.x - a.x, b.z - a.z);
  if (!door || horizontal < 1)
    return length;
  const Vector3 d = door->transform.position;
  const float xz = std::clamp(((d.x - a.x) * (b.x - a.x) + (d.z - a.z) * (b.z - a.z)) /
                                  (horizontal * horizontal), 0.f, 1.f);
  const float flat = horizontal * BeltPath::Flat,
              middle = std::hypot(horizontal * (1 - 2 * BeltPath::Flat), b.y - a.y);
  if (xz <= BeltPath::Flat)
    return xz * horizontal;
  if (xz < 1 - BeltPath::Flat)
    return flat + (xz - BeltPath::Flat) / (1 - 2 * BeltPath::Flat) * middle;
  return (std::max)(0.f, length - (1 - xz) * horizontal);
}
bool BabyDollApplication::CommitScenarioCheckpoint() {
  auto &s = *levelScenario;
  if (!s.saveRequested || s.ride > 0 ||
      player->GetMode() != PlayerMode::Moving ||
      !space.IsFree(player->GetPosition(), config.playerRadius,
                    config.playerHeight))
    return false;
  s.saveRequested = false;
  SaveCheckpoint(false);
  Log::Write(LogLevel::Info, "LevelScenario", "Checkpoint saved at stage " + std::to_string(s.stage));
  if (s.saveFacing >= 0)
    checkpoint.facingYaw = s.saveFacing;
  s.saveFacing = -1;
  // v5 4.14: the start screen offers Continue from this save. Online runs
  // keep their checkpoint in memory only (SaveCheckpoint does the same).
  std::filesystem::path path;
  if (!online && checkpointWriter && contentScene &&
      Paths::GetAbsolutePath(CheckpointPath(), path))
    checkpointWriter->Save(path, checkpoint);
  // 개발자 도구 세이브 포인트: 이어하기 저장은 이름 없이 쓰고, 같은 상태를 이름을 붙여 따로 남긴다.
  checkpoint.label = std::to_string(s.chapter) + "장 - " + s.objective;
  SaveDevCheckpoint();
  return true;
}
void BabyDollApplication::FinishBeltRide(bool up, const Vector3 *at) {
  auto &s = *levelScenario;
  s.ride = 0;
  // Step off at the arrival marker. A marker that overlaps a prop would
  // leave the player stuck (every step stays blocked), so the nearest free
  // spot around it is used instead.
  const auto *marker = s.Find(up ? "b1.top" : "b1.landing");
  Vector3 arrival = at ? *at : marker ? marker->transform.position : player->GetPosition();
  if (!space.IsFree(arrival, config.playerRadius, config.playerHeight)) {
    bool found = false;
    for (float r = 20; r <= 300 && !found; r += 20)
      for (int n = 0; n < 16 && !found; ++n) {
        const Vector3 c = arrival + PrototypeMath::Direction(n * 22.5f) * r;
        if (space.IsFree(c, config.playerRadius, config.playerHeight)) {
          arrival = c;
          found = true;
        }
      }
  }
  player->Teleport(arrival);
  s.stage = up ? 21 : 5;
  s.scriptMonster = false;
  s.objective = up ? "전원이 들어온 화물 엘리베이터로 달아나자"
                   : "플레이어 전용 통로로 제어실에 피하자";
  s.saveRequested = !up;
  if (!up)
    s.flags["belt.exited"] = true;
}
void BabyDollApplication::CacheScenarioVisuals() {
  // 캐시를 다시 만들므로 아이템이 가리키던 항목을 먼저 끊는다.
  for (auto &entry : scenarioVisualItems)
    entry.visual = nullptr;
  scenarioVisualCache.clear();
  cameraCeiling.Clear();
  crawlLids.clear(); // a new level: new objects
  crawlCutawayLink = -1;
  // 맵 아트 천장(CameraCeilingComponent)은 항상 보이므로 처음부터 카메라를 막는다.
  int ceilings = 0;
  for (const auto &object : world->GetGameObjects())
    if (const auto *mark = object->GetComponent<CameraCeilingComponent>(); mark && mark->blockCamera) {
      cameraCeiling.Build("ceiling:" + object->GetObjectID().ToString(), *object);
      ++ceilings;
    }
  if (ceilings)
    Log::Write(LogLevel::Info, "Camera", std::to_string(ceilings) + " camera ceilings (" +
                                             std::to_string(cameraCeiling.TriangleCount()) + " triangles)");
  for (const auto &item : contentScene->document.items) {
    auto found = contentScene->runtimeRoots.find(item.id);
    if (found == contentScene->runtimeRoots.end())
      continue;
    auto *root = world->FindGameObject(found->second);
    if (!root)
      continue;
    auto &entry = scenarioVisualCache[item.designID];
    std::vector<GameObject *> nodes{root};
    for (std::size_t n = 0; n < nodes.size(); ++n) {
      if (auto *mesh = nodes[n]->GetComponent<StaticMeshComponent>();
          mesh && mesh->GetStaticMesh())
        entry.meshes.push_back(
            {nodes[n]->GetObjectID(), mesh->GetStaticMesh()});
      if (auto *prop = nodes[n]->GetComponent<PropAnimationComponent>();
          prop && !item.designID.empty() && prop->condition == "broken:" + item.designID)
        entry.keepBroken = true;
      for (auto *child : nodes[n]->GetChildren())
        nodes.push_back(child);
    }
  }
  for (auto &entry : scenarioVisualItems) {
    const auto cached = scenarioVisualCache.find(contentScene->document.items[entry.item].designID);
    entry.visual = cached != scenarioVisualCache.end() ? &cached->second : nullptr;
  }
  RefreshScenarioVisuals();
}
void BabyDollApplication::BuildScenarioVisualItems() {
  scenarioVisualItems.clear();
  const auto &items = contentScene->document.items;
  for (std::size_t i = 0; i < items.size(); ++i) {
    const ContentItem &item = items[i];
    const auto found = contentScene->runtimeRoots.find(item.id);
    if (found == contentScene->runtimeRoots.end())
      continue;
    ScenarioVisualItem entry;
    entry.item = i;
    entry.root = found->second;
    if (const ContentGameplayBinding *b = ScenarioBinding(item.designID))
      entry.binding = static_cast<int>(b - contentScene->gameplay.data());
    entry.brokenFlag = "broken:" + item.designID;
    entry.disabledFlag = "disabled:" + item.designID;
    entry.alwaysHidden = item.role == "trigger" || item.role == "marker" ||
                         item.role == "patrol2" || item.role == "room" ||
                         item.role == "oneway";
    // Logic volumes (enter triggers, markers, rooms, patrol points) are placed
    // objects whose Transform is the volume itself: hide only their meshes.
    // Shrinking them would also shrink the enter sensor attached to them.
    entry.logicVolume = entry.alwaysHidden || item.triggerEvent == "enter";
    if (const auto *root = world->FindGameObject(entry.root))
      entry.hasPointLight = root->GetComponent<PointLightComponent>() != nullptr;
    scenarioVisualItems.push_back(std::move(entry));
  }
}
// Animated props that follow the scenario (a door's break or open clip).
// Rewinds go first, then starts: a door's open clip (parent) that stops as
// the door breaks must not rewind the break clip its child starts that frame.
void BabyDollApplication::FollowScenarioProps() {
  for (const bool holds : {false, true})
    for (PropAnimationComponent *prop : world->GetComponentsOfType<PropAnimationComponent>())
      if (prop->trigger == 2 && !prop->condition.empty() && !prop->GetGameObject()->IsPendingDestroy() &&
          ScenarioCondition(prop->condition) == holds)
        prop->Follow(holds);
}
// 조명 단계: 성립한 단계 값으로 조명을 즉시 바꾼다. 진행 상태에서 매번 고르므로 체크포인트 복원에도 맞는다.
void BabyDollApplication::FollowLightStages() {
  for (LightStageComponent *stage : world->GetComponentsOfType<LightStageComponent>()) {
    const GameObject *object = stage->GetGameObject();
    if (object->IsPendingDestroy())
      continue;
    // ApplyFloorFog에서 끈 다른 층 조명은 단계가 바뀌어도 꺼진 상태로 둔다.
    if (std::find(floorLightsOff.begin(), floorLightsOff.end(), object->GetObjectID()) != floorLightsOff.end())
      continue;
    stage->Follow(stage->Pick(!stage->stage2Condition.empty() && ScenarioCondition(stage->stage2Condition),
                              !stage->stage3Condition.empty() && ScenarioCondition(stage->stage3Condition)));
  }
  // 같은 객체에 조명 단계가 있으면 그쪽이 조명을 정하므로 경광등은 따르지 않는다.
  for (EmergencyBeaconComponent *beacon : world->GetComponentsOfType<EmergencyBeaconComponent>())
    if (const GameObject *object = beacon->GetGameObject();
        !object->IsPendingDestroy() && object->GetComponent<LightStageComponent>() == nullptr)
      beacon->Follow(!beacon->condition.empty() && ScenarioCondition(beacon->condition) &&
                     !(!beacon->stopCondition.empty() && ScenarioCondition(beacon->stopCondition)));
}
bool BabyDollApplication::KeepsBrokenArt(const std::string &designID) const {
  const auto found = scenarioVisualCache.find(designID);
  return found != scenarioVisualCache.end() && found->second.keepBroken;
}
void BabyDollApplication::RefreshScenarioVisuals() {
  ScenarioPerformance::Scope profile("Visuals");
  if (!levelScenario || !contentScene)
    return;
  auto &s = *levelScenario;
  // v5 9.1: the chick cap (A assist, worn after 5 deaths) is on hold. The death
  // count still runs (s.assist), but the cap stays hidden until design decides.
  if (scenarioAssistVisual)
    scenarioAssistVisual->GetComponent<TransformComponent>()->SetScale(
        Vector3{.00001f, .00001f, .00001f});
  // 아이템별 루트, 바인딩, 플래그 이름은 맵을 읽은 뒤 BuildScenarioVisualItems가 한 번 구해 둔다.
  for (const ScenarioVisualItem &entry : scenarioVisualItems) {
    const ContentItem &item = contentScene->document.items[entry.item];
    auto *root = world->FindGameObject(entry.root);
    if (!root)
      continue;
    const bool keepsBrokenArt = entry.visual && entry.visual->keepBroken;
    bool hide = entry.alwaysHidden ||
                (s.Flag(entry.brokenFlag) && item.behavior != ContentBehavior::Hiding &&
                 !keepsBrokenArt) ||
                (item.role == "endingArt" && !s.Flag("ending")) ||
                (item.role == "headProp" && !s.Flag("head.severed"));
    if (item.role == "stateVisual" && !ScenarioCondition(item.triggerCondition)) hide = true;
    float visualY = item.transform.position.y;
    const bool endingSet = item.designID.starts_with("ending.");
    bool inactive = (SplitFloorsByHeight() && (s.chapter == 1 ? visualY < -100 : visualY > -100)) ||
                    (endingSet != s.Flag("ending"));
    if(genericContentMode)inactive=false;
    // 아래 루트 크기 결정에서도 쓰므로 블록 밖에 둔다.
    auto *b = entry.binding >= 0 ? &contentScene->gameplay[entry.binding] : nullptr;
    if (b) {
      // 개발자 도구가 끈 루트는 상호작용도 끈다. designID가 비어 다른 물체의 바인딩일 수 있어 같은 루트일 때만 본다.
      bool enabled=!s.Flag(entry.disabledFlag)&&(b->root!=entry.root||root->IsActiveInHierarchy());
      if(b->item.enabled!=enabled){b->item.enabled=enabled;if(b->table>=0)deletedTables[b->table]=!enabled;if(b->obstacle<space.obstacles.size())space.obstacles[b->obstacle].enabled=enabled&&!(b->door&&b->door->IsPassable())&&!b->destroyed;}
      if (b->item.behavior == ContentBehavior::Lure && b->acquired) {
        visualY = inventory->Holds(b->item.keyID) ? player->GetPosition().y
                                                     : b->lurePosition.y;
        inactive = (SplitFloorsByHeight() && (s.chapter == 1 ? visualY < -100 : visualY > -100)) ||
                   s.Flag("ending");
      }
      // A door with break art (PropAnimation broken:<id>) stays visible once
      // broken: its Door_Break clip plays and the fallen leaves remain.
      if (b->destroyed && b->table<0 && !keepsBrokenArt)
        hide = true;
      if ((item.role == "card1" || item.role == "card2") && b->acquired)
        hide = true;
      if (b->item.role == "shutter") {
        auto &sh = s.shutters[item.designID];
        if (sh.closed && !sh.broken) {
          hide = s.Find("presentation.b1.shutter." + item.designID) != nullptr;
          b->door->Restore({true, false, 0});
          if (b->obstacle < space.obstacles.size())
            space.obstacles[b->obstacle].enabled = true;
        } else if (sh.broken) {
          b->door->Restore({false, true, 1});
        }
      }
      if(!enabled&&b->obstacle<space.obstacles.size())space.obstacles[b->obstacle].enabled=false;
    }
    hide = hide || inactive || s.Flag(entry.disabledFlag);
    if (entry.visual && entry.visual->visible == hide) {
      for (auto &[id, original] : entry.visual->meshes)
        if (auto *node = world->FindGameObject(id))
          if (auto *mesh = node->GetComponent<StaticMeshComponent>())
            mesh->SetStaticMesh(hide ? nullptr : original);
      entry.visual->visible = !hide;
    }
    // 켜진 상호작용 물체의 루트 Transform은 같은 프레임 뒤에 StepContentGameplay가 정한다.
    // 여기서 크기를 바꾸면 곧 덮어써지면서 자손까지 두 번 다시 계산하므로 건드리지 않는다.
    // designID가 비어 다른 물체의 바인딩을 찾았을 수 있어 같은 루트인지도 확인한다.
    const bool ownedByGameplay = b && b->item.enabled && b->root == entry.root;
    if (entry.logicVolume || ownedByGameplay)
      ;
    else if (hide)
      root->GetComponent<TransformComponent>()->SetScale(
          {.00001f, .00001f, .00001f});
    else
      root->GetComponent<TransformComponent>()->SetScale(
          item.role == "playCeiling" ? Vector3{1, 1, 1} : item.transform.scale);
    // 천장은 충돌 상자가 없는 아트 메시라서 카메라 팔용 삼각형을 따로 모은다.
    // 숨긴 천장은 0.00001배로 줄어 있으므로 실제 크기로 보일 때 처음 모은다.
    if (item.role == "playCeiling") {
      if (!hide && !cameraCeiling.Has(item.designID))
        cameraCeiling.Build(item.designID, *root);
      cameraCeiling.SetEnabled(item.designID, !hide);
    }
    if(const auto *from=!hide && item.role=="beltPart"?s.Find("belt.start"):nullptr,*to=from?s.Find("belt.finish"):nullptr; to) {
      const auto a=from->transform.position,b=to->transform.position;
      float t=std::fmod(s.time*s.Tune(s.Flag("belt.up")?"beltUpSpeed":"beltDownSpeed",s.Flag("belt.up")?190.f:260.f)/BeltPath::Length(a,b)+item.order*.173f,1.f);
      if(s.Flag("belt.up"))t=1-t;
      root->GetComponent<TransformComponent>()->SetPosition(BeltPath::Position(a,b,t)+Vector3{0,15,0});
    }
    if (auto *light = entry.hasPointLight ? root->GetComponent<PointLightComponent>() : nullptr) {
      if(item.role=="securityIndicator")light->SetEnabled(true);
      else if(item.role=="generatorAlarm"){
        // 가장 가까운 발전기가 가동을 마치면(완료 플래그) 그 뒤로도 켜 둔다.
        const ContentGameplayBinding *generator=nullptr;
        for(const auto &g:contentScene->gameplay)
          if(g.item.role=="generator"&&(!generator||PrototypeMath::Distance(g.item.transform.position,item.transform.position)<PrototypeMath::Distance(generator->item.transform.position,item.transform.position)))generator=&g;
        const bool running=generator&&s.Flag(generator->item.completionFlag.empty()?std::string("elevator.power"):generator->item.completionFlag);
        light->SetEnabled(running || s.mini.mode=="generator" || (s.alarmTime>0&&s.Flag("alarm.generator")));
      }
      else if(item.role=="panelAlarm")light->SetEnabled(s.alarmTime>0&&!s.Flag("alarm.generator"));
      else if (item.role == "beltAlarm")
        light->SetEnabled(s.alarmCount >= item.order);
      else if (item.role == "endingLight")
        light->SetEnabled(
            s.Flag("ending.lights." + std::to_string(item.order)));
      else if (item.role == "powerIndicator" ||
               item.role == "elevatorIndicator") {
        light->SetEnabled(true);
        light->SetColor(
            s.Flag(item.role == "powerIndicator" ? "power" : "elevator.power")
                ? Vector3{.05f, 1, .1f}
                : Vector3{1, .05f, .02f});
      } else if (item.role == "light" && !item.triggerCondition.empty())
        // A placed room light with a condition follows it (B1F LV02: upper
        // east end lit from the start, the rest after each generator).
        light->SetEnabled(ScenarioCondition(item.triggerCondition));
      else if (InBasement(item.transform.position))
        light->SetEnabled(s.Flag("power"));
      else
        light->SetEnabled(true);
      if (inactive)
        light->SetEnabled(false);
    }
  }
}
void BabyDollApplication::PresentScenarioCamera() {
  if (!levelScenario)
    return;
  auto &s = *levelScenario;
  const bool radioLive = s.chapter == 1 && !s.Flag("broken:radio.target") &&
                         !paused && OnlineAudioLive();
  // Loop sounds placed on objects (ObjectSoundEventComponent, event Loop).
  UpdateAuthoredSoundLoops(!paused && OnlineAudioLive());
  PresentScenarioDeviceSounds(!paused && OnlineAudioLive());
  const auto *radio = s.Find("radio.target");
  if (radio && !HasAuthoredLoop("radio_static")) { // legacy maps without placed radio loops
    audio.UpdateLoop("radio_static", radio->transform.position,
                     radioLive && s.Flag("radio.static") &&
                         !s.Flag("radio.broadcast"));
    audio.UpdateLoop("radio_broadcast", radio->transform.position,
                     radioLive && s.Flag("radio.broadcast"));
  }
  if (monsterObject && !s.visible)
    monsterObject->GetComponent<TransformComponent>()->SetScale(
        {.00001f, .00001f, .00001f});
  else if (monsterObject)
    monsterObject->GetComponent<TransformComponent>()->SetScale({1, 1, 1});
  if (s.cut > 0 || (s.moving && s.moveID == "radio.target")) {
    if (s.cameraID == "player.start" && playerUi) { return; }
    if (s.cameraID == "b1.power.tour") { PresentB1Tour(); return; }
    auto *item = s.Find(s.cameraID);
    if (item) {
      auto p = item->transform.position;
      auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
      Vector3 offset = s.cameraID == "ending.3" ? Vector3{0, 800, -1200}
                                                : Vector3{0, 180, -350};
      if (s.cameraID == "player.start")
        offset = Vector3::Lerp({-180, 250, 0},
                               PrototypeMath::Direction(playerStartYaw) *
                                       -config.cameraDistance +
                                   Vector3{0, 160, 0},
                               std::clamp((s.time - 7.f) / 2.f, 0.f, 1.f));
      // Aim at the object's body (its collision centre), not 80 cm above its
      // pivot: a pivot can sit at a corner of the model (upper generator).
      const bool bodyCentre = item->collisionOffset.Length() > 1.f;
      const Vector3 aim = bodyCentre ? item->transform.ToMatrix().TransformPoint(item->collisionOffset)
                                     : p + Vector3{0, 80, 0};
      Vector3 ray = offset - Vector3{0, 80, 0};
      const float length = ray.Length();
      auto *b = ScenarioBinding(s.cameraID);
      const auto ignored =
          b ? std::optional<std::size_t>{b->obstacle} : std::nullopt;
      float distance =
          space.CameraDistance(aim, ray / length, length, 12, ignored);
      // The fixed world offset (from -z) ignores which way the object faces:
      // a door turned 90 degrees was shot edge-on, and a wall behind it pulled
      // the lens into the object or left the camera where it was. Then the
      // camera turns around the object, starting from its face on the
      // player's side, to the clearest view at the same distance and height.
      if (s.cameraID != "ending.3" && s.cameraID != "player.start") {
        Vector3 face{};
        if (b && b->door) {
          const Vector3 thin = item->halfExtents.x < item->halfExtents.z ? Vector3{1, 0, 0} : Vector3{0, 0, 1};
          face = item->transform.ToMatrix().TransformPoint(thin) - item->transform.ToMatrix().TransformPoint({});
          face.y = 0;
        }
        const Vector3 flat{ray.x, 0, ray.z};
        const float flatLength = flat.Length();
        const bool edgeOn = face.Length() > .01f && flatLength > .01f &&
                            std::abs(flat.Dot(face) / (flatLength * face.Length())) < .5f;
        if (edgeOn || distance < length - 1) {
          Vector3 toPlayer = player->GetPosition() - aim;
          toPlayer.y = 0;
          if (face.Length() > .01f)
            toPlayer = face * (toPlayer.Dot(face) >= 0 ? 1.f : -1.f);
          // Off to one side of the player, so the doll does not stand in front.
          const float startYaw = toPlayer.Length() > 1 ? std::atan2(toPlayer.x, toPlayer.z) * 57.2957795f + (face.Length() > .01f ? 0.f : 30.f)
                                                       : 180.f;
          float best = -1;
          Vector3 bestRay = ray;
          for (int n = 0; n < 16; ++n) {
            const float turn = (n % 2 ? -1.f : 1.f) * float((n + 1) / 2) * 22.5f;
            const Vector3 candidate = PrototypeMath::Direction(startYaw + turn) * flatLength + Vector3{0, ray.y, 0};
            const float clear = space.CameraDistance(aim, candidate / length, length, 12, ignored);
            if (clear > best + 1) {
              best = clear;
              bestRay = candidate;
            }
            if (clear >= length - 1)
              break;
          }
          if (best > distance) {
            ray = bestRay;
            distance = best;
          }
        }
      }
      // The authored opening shot may meet a shelf on an art replacement map.
      // Choose a clear nearby azimuth instead of pushing the lens into the doll.
      if (s.cameraID == "player.start" && distance < 120) {
        float best=distance; Vector3 safeRay=ray;
        for(int n=0;n<8;++n){Vector3 candidate=PrototypeMath::Direction(playerStartYaw+n*45.f)*config.cameraDistance+Vector3{0,170,0};float len=candidate.Length();float clear=space.CameraDistance(aim,candidate/len,len,12,ignored);if(clear>best){best=clear;safeRay=candidate*(clear/len);}}
        if(best>distance){Vector3 p=aim+safeRay,d=aim-p;t->SetPosition(p);t->SetRotation({std::atan2(-d.y,std::hypot(d.x,d.z))*57.2957795f,std::atan2(d.x,d.z)*57.2957795f,0});return;}
      }
      if (distance > 20) {
        const Vector3 position = aim + ray * (distance / length),
                      delta = aim - position;
        t->SetPosition(position);
        t->SetRotation(
            {std::atan2(-delta.y, std::hypot(delta.x, delta.z)) * 57.2957795f,
             std::atan2(delta.x, delta.z) * 57.2957795f, 0});
      }
    }
  }
}

// Chapter 2 starts on B1F: from the 1F stairs in the combined map, or when a
// B1F floor map starts (startChapter 2) or restarts its run.
void BabyDollApplication::EnterBasementChapter() {
  if (!levelScenario || genericContentMode)
    return;
  auto &s = *levelScenario;
  const auto point = [&](const std::string &id) {
    auto *i = s.Find(id);
    return i ? i->transform.position : player->GetPosition();
  };
  s.chapter = 2;
  s.inside.clear();
  s.knockID.clear();
  s.flags["chase"] = false;
  s.forceHeart = false;
  s.scriptMonster = false;
  // 상층 발전기 구간이 있는 B1F(L_B1F_Factory)는 컨베이어로 인형창고에 내려와
  // 강화문 앞 spawn|(TRG02_16)이 돌 때 스티치가 처음 나온다. 그 전에는 숨겨 둔다.
  s.visible = s.Find("upper.generator") == nullptr;
  s.flags["monster.active"] = s.visible;
  player->Teleport(point("b1.start"));
  SelectScenarioStitch(2);

  brain->Reset(monsterStart);
  CloseStairShutter();
  ApplyBasementPatrol();
  s.objective = "복도 끝 불빛이 있는 발전기로 가자";
}

void BabyDollApplication::ApplyScenarioPatrolRoute(const std::string &spec) {
  auto &s = *levelScenario;
  s.patrolRoute = spec;
  // <routeID> uses a placed PatrolRouteComponent; otherwise the argument is
  // the legacy comma list of point IDs.
  if (auto placedRoute = PatrolRouteAuthoring::Find(*world, spec)) {
    brain->SetPatrolRoute(placedRoute->points, placedRoute->wait);
    return;
  }
  std::vector<Vector3> route;
  for (auto &id : LevelDesign::Split(spec, ','))
    if (const auto *item = s.Find(id))
      route.push_back(item->transform.position);
  if (!route.empty())
    brain->SetPatrolRoute(route);
}

void BabyDollApplication::ApplyBasementPatrol() {
  if (!levelScenario || genericContentMode)
    return;
  auto &s = *levelScenario;
  const auto point = [&](const std::string &id) {
    auto *i = s.Find(id);
    return i ? i->transform.position : player->GetPosition();
  };
  if (PatrolRouteAuthoring::Find(*world, "b1.patrol"))
    ApplyScenarioPatrolRoute("b1.patrol");
  else {
    s.patrolRoute.clear(); // legacy maps: loose patrol2 points
    std::vector<const ContentItem *> nodes;
    for (auto &i : contentScene->document.items)
      if (i.role == "patrol2")
        nodes.push_back(&i);
    std::sort(nodes.begin(), nodes.end(),
              [](auto *a, auto *b) { return a->order < b->order; });
    std::vector<Vector3> route;
    for (auto *n : nodes)
      route.push_back(n->transform.position);
    brain->SetPatrolRoute(
        route.empty()
            ? std::vector<Vector3>{point("monster.2"), point("b1.hall")}
            : route);
  }
  config.patrolSpeed = s.Tune("patrol2", 160);
  config.chaseSpeed = s.Tune("chase2", 320);
}

float BabyDollApplication::LevelFadeAlpha() const {
  float alpha = arrivalFade / ArrivalFadeSeconds;
  if (endingBlackoutSeconds > 0)
    alpha = (std::max)(alpha, endingBlackout / endingBlackoutSeconds);
  if (levelTransition.Active())
    alpha = (std::max)(alpha, levelTransition.seconds > 0 ? levelTransition.elapsed / levelTransition.seconds : 1.f);
  return std::clamp(alpha, 0.f, 1.f);
}

void BabyDollApplication::BeginLevelTransition(const std::string &level, const std::string &arrival, float seconds) {
  if (level.empty() || levelTransition.Active() || levelOpenRequested)
    return;
  levelTransition = {level, arrival, std::isfinite(seconds) ? std::clamp(seconds, 0.f, 10.f) : 1.f, 0.f};
}

void BabyDollApplication::BeginFloorTransition(const std::string &arrival, int chapter, float seconds) {
  if (levelTransition.Active() || levelOpenRequested || !levelScenario || genericContentMode)
    return;
  // Only the combined map holds the other floor; a floor map changes floors by loading a map.
  if (chapter != 2 || !SplitFloorsByHeight()) {
    Log::Write(LogLevel::Error, "FloorTransition",
               "chapter " + std::to_string(chapter) +
                   " is not a floor of this map (needs Level_Main: startChapter 1 and no nextLevel)");
    return;
  }
  if (levelScenario->chapter == chapter)
    return;
  levelTransition = {};
  levelTransition.arrival = arrival;
  levelTransition.seconds = std::isfinite(seconds) ? std::clamp(seconds, 0.f, 10.f) : 1.f;
  levelTransition.inPlace = true;
  levelTransition.chapter = chapter;
}

// Full black: change floor inside this map, then fade back in as after a map load.
void BabyDollApplication::FinishFloorTransition() {
  const LevelTransitionState done = std::exchange(levelTransition, {});
  auto &s = *levelScenario;
  // TRG01_12's stair shot (shot|stairs.door|2) starts on the same step as this
  // fade: end it here so the fade-in shows the player on B1F, not the rest of
  // the 1F shot followed by a cut.
  s.cut = 0;
  s.cameraID.clear();
  if (done.chapter == 2 && s.chapter != 2) {
    s.stage = 1;
    // 1F sequences still running end here. Running on, EXHIBIT01_SMASH (left
    // mid-way down the stairs) gave up its move after the timeout, then its
    // last line patrol|shop.west,shop.east replaced the B1F patrol: on B1F
    // Stitch walked for 1F points he has no route to and stood still.
    s.runs.clear();
    s.moving = false;
    s.moveToGoal = false;
    s.moveID.clear();
    EnterBasementChapter(); // b1.start, Stitch 2, B1F patrol, closes the stair shutter
  }
  const auto *spot = s.Find(done.arrival.empty() ? std::string("b1.start") : done.arrival);
  if (spot) {
    player->Teleport(spot->transform.position);
    player->SetYaw(spot->transform.rotation.ToEulerAngles().yaw);
  }
  previousPlayerPosition = player->GetPosition();
  previousPlayerYaw = player->GetYaw();
  orbit->Reset(player->GetPosition() + Vector3{0, config.cameraAimHeight, 0}, player->GetYaw(), config);
  arrivalFade = ArrivalFadeSeconds;
  Log::Write(LogLevel::Info, "FloorTransition",
             "arrived on chapter " + std::to_string(s.chapter) + " at " + (spot ? spot->designID : std::string("(chapter start)")));
  SaveCheckpoint(!world->IsPlayInEditor()); // the game saves the arrival, as after a map load
}

void BabyDollApplication::RequestLevel(const std::string &level, const std::string &arrival) {
  if (levelOpenRequested || level.empty() || !world)
    return;
  levelOpenRequested = true;
  world->OpenLevel(level, arrival);
}

// 장치 반복음(엑셀 G1·G3·G4). 맵 배치가 아니라 역할(generator/conveyor 벨트/경보 출처)로 찾으므로
// 어느 층 맵이든 같은 장치에 같은 소리가 난다. 동시 음원 수를 아끼려고 들리는 거리 안의 것만 켠다.
void BabyDollApplication::PresentScenarioDeviceSounds(bool live) {
  if (!contentScene || !player)
    return;
  auto &s = *levelScenario;
  const Vector3 listener = player->GetPosition();
  const auto within = [&](const Vector3 &p, float cm) { return PrototypeMath::Distance(p, listener) < cm; };
  const ContentGameplayBinding *nearestBelt = nullptr;
  for (const auto &b : contentScene->gameplay) {
    const auto &i = b.item;
    if (i.role == "generator") {
      // 재사용 발전기는 completionFlag, 옛 발전기는 elevator.power가 켜지면 계속 돈다.
      const std::string &on = i.completionFlag.empty() ? std::string("elevator.power") : i.completionFlag;
      audio.UpdateLoop("generator_loop", i.transform.position,
                       live && !b.destroyed && s.Flag(on) && within(i.transform.position, 2000.f), 1.0f, {},
                       "device.generator:" + i.designID);
    } else if ((i.role == "beltUp" || i.role == "beltDown") && !b.destroyed &&
               (!nearestBelt || PrototypeMath::Distance(i.transform.position, listener) <
                                    PrototypeMath::Distance(nearestBelt->item.transform.position, listener)))
      nearestBelt = &b;
  }
  // 벨트는 항상 움직인다(LevelScenarioRuntime 벨트 부품). 가까운 끝 하나에서만 낸다.
  audio.UpdateLoop("conveyor_loop", nearestBelt ? nearestBelt->item.transform.position : Vector3{},
                   live && nearestBelt && within(nearestBelt->item.transform.position, 2400.f), 1.0f, {},
                   "device.conveyor");
  // 경보: 발전기 사용 중(발전기 소음)과 제어판 실패(벨트 경보)를 다른 경보음으로 낸다.
  const auto *alarm = s.alarmTime > 0 && !s.alarmSource.empty() ? s.Find(s.alarmSource) : nullptr;
  const auto *entry = s.Find("TRG02_16");
  if (entry)
    audio.UpdateLoop("alarm_panel", entry->transform.position,
                     live && s.Flag("b1.warehouse.alarm"), 1.f, {}, "b1.warehouse");
  const bool generatorAlarm = s.Flag("alarm.generator");
  audio.UpdateLoop(generatorAlarm ? "alarm_generator" : "alarm_panel", alarm ? alarm->transform.position : Vector3{},
                   live && alarm, 1.0f, {}, "device.alarm");
  // 비상 경광등: 도는 동안 경보음(기본: 동력 발전기 경보)을 경광등 위치에서 반복한다.
  for (const EmergencyBeaconComponent *beacon : world->GetComponentsOfType<EmergencyBeaconComponent>())
    if (const GameObject *object = beacon->GetGameObject(); !beacon->soundCue.empty())
      audio.UpdateLoop(beacon->soundCue, object->GetComponent<TransformComponent>()->GetWorldPosition(),
                       live && beacon->IsActive() && !object->IsPendingDestroy(), beacon->soundVolume, {},
                       "beacon:" + object->GetObjectID().ToString());
}

bool BabyDollApplication::DeviceAwaitsCard(const ContentItem &item) const {
  if (!levelScenario || !item.reusableDevice || item.role != "convpanel" ||
      levelScenario->Flag(item.designID + ".card"))
    return false;
  for (const auto &token : LevelDesign::Split(item.activationCondition, ','))
    if (token == "card1" || token == "card2")
      return true;
  return false;
}

bool BabyDollApplication::ScenarioConditionWithoutCards(const std::string &expression) const {
  std::string rest;
  for (const auto &token : LevelDesign::Split(expression, ','))
    if (token != "card1" && token != "card2")
      rest += (rest.empty() ? "" : ",") + token;
  return ScenarioCondition(rest);
}
