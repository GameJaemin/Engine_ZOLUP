#include "LevelScenarioGuide.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "Paths.h"
#include <filesystem>
#include "GameRig.h"
#include "ObjectSoundAuthoring.h"
#include "ScenarioPerformance.h"
#include "BabyDollOnline.h"
#include "ContentSceneState.h"
#include "ScenarioOverlapTriggers.h"
#include "CheckpointWriter.h"

#include "HeartComponent.h"
#include "HearingComponent.h"
#include "OrbitCameraComponent.h"
#include "ThirdPersonCameraAuthoring.h"
#include "PlayerMoveComponent.h"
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
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/PointLightComponent.h"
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
#include "Prefab/Prefab.h"
#include "Renderer/Material.h"
#include "Renderer/RenderScene.h"
#include "Texture/Texture2D.h"
#include "World.h"

#include <imgui.h>
#include <rapidjson/document.h>

#include <cstdio>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>


auto ScenarioGuide::Objective(const LevelScenario &s) -> int {
  using namespace ScenarioGuideKey;
  // LV02 V04 order: power, hall generator, LV3 card, belt reverse, exit.
  return !s.Flag("power")            ? TaskPower
         : !s.Flag("elevator.power") ? TaskGenerator
         : !s.Flag("card2")          ? TaskCard
         : !s.Flag("belt.up")        ? TaskReverse
                                     : TaskExit;
}

auto ScenarioGuide::NextAction(const LevelScenario &s,
                      const ScenarioPresentation::Goal &g, Vector3 player) -> int {
  using namespace ScenarioGuideKey;
  if (g.id == "doll.bait")
    return PlaceBait;
  if (auto *item = s.Find(g.id); item && item->role == "passage") {
    const auto m = item->transform.ToMatrix();
    auto a = m.TransformPoint(item->entryPoint),
         b = m.TransformPoint(item->exitPoint);
    const bool back = (player - (a + b) * .5f).Dot(b - a) > 0;
    if (g.id == "L2:j0gc3o2vmr954")
      return back ? GoControl : GoDisplay;
    if (g.id == "L2:datzrwb2mqkru")
      return back ? GoDolls : GoControl;
    if (g.id == "L2:cfjzi4gnmr9t4")
      return back ? GoDisplay : GoPower;
    if (g.id == "L2:4ekb8zeopjwyt")
      return back ? GoSecurity : GoHall;
  }
  return -1;
}

auto ScenarioGuide::Requirement(ScenarioInteraction::Status status) -> int {
  using namespace ScenarioGuideKey;
  using S = ScenarioInteraction::Status;
  return status == S::NeedPower       ? NeedPower
         : status == S::NeedCard      ? NeedCard
         : status == S::NeedTrap      ? NeedTrap
         : status == S::NeedGenerator ? NeedGenerator
         : status == S::NeedReverse   ? NeedReverse
         : status == S::Done          ? DeviceDone
         : status == S::NeedCondition ? NeedCondition
                                      : -1;
}

auto ScenarioGuide::RouteTarget(const ContentItem &item, Vector3 player) -> Vector3 {
  const auto m = item.transform.ToMatrix();
  auto target = m.TransformPoint(item.entryPoint);
  if (item.role == "passage") {
    auto end = m.TransformPoint(item.exitPoint);
    if ((player - (target + end) * .5f).Dot(end - target) > 0)
      target = end;
  }
  target.y = player.y;
  return target;
}

auto ScenarioGuide::Route(const void *owner, const LevelScenario &s, const GameplaySpace &space,
      Vector3 player, const ContentItem &item, const PrototypeConfig &config) -> const std::vector<Vector3> & {
  struct Cache {
    const void *owner = nullptr;
    std::string id;
    float time = -100;
    Vector3 start;
    std::uint64_t doors = 0;
    std::vector<Vector3> points;
  };
  static thread_local Cache cache;
  std::uint64_t doors = 0;
  for (const auto &o : space.obstacles)
    if (o.navigationDynamic)
      doors = doors * 131 + int(o.enabled) + 1;
  if (cache.owner != owner || cache.id != item.designID ||
      s.time < cache.time || s.time - cache.time > 1 ||
      PrototypeMath::Distance(player, cache.start) > 120 ||
      doors != cache.doors) {
    cache.owner = owner;
    cache.id = item.designID;
    cache.time = s.time;
    cache.start = player;
    cache.doors = doors;
    cache.points = space.FindPath(player, RouteTarget(item, player),
                                  config.playerRadius, config.playerHeight);
  }
  return cache.points;
}

auto ScenarioGuide::RoomLabel(const std::string &name) -> int {
  using namespace ScenarioGuideKey;
  return name.find("인형창고") != std::string::npos   ? RoomDolls
         : name.find("동력") != std::string::npos     ? RoomPower
         : name.find("제어실") != std::string::npos   ? RoomControl
         : name.find("진열대") != std::string::npos   ? RoomDisplay
         : name.find("경비실") != std::string::npos   ? RoomSecurity
         : name.find("메인") != std::string::npos     ? RoomHall
         : name.find("안전") != std::string::npos     ? RoomSafe
         : name.find("화물") != std::string::npos     ? RoomCargo
         : name.find("복도") != std::string::npos     ? RoomUpper
         : name.find("컨베이어") != std::string::npos ? RoomBelt
                                                      : -1;
}

auto ScenarioGuide::UseGuide(const std::string &role) -> int {
  using namespace ScenarioGuideKey;
  return role == "radio"                          ? UseRadio
         : role == "doll"                         ? UseToy
         : role == "connector" || role == "battery" ? UseConnector
         : role == "slot"                         ? UseSocket
         : role == "secpanel"                     ? UseSecurity
         : role == "generator"                    ? UseGenerator
         : role == "convpanel"                    ? UseBeltPanel
         : role == "map"                          ? UseMap
         : role == "cargo"                        ? UseCargo
         : role == "card2"                        ? UseCard
         : role == "beltDown" || role == "beltUp" ? UseBelt
                                                  : -1;
}

auto ScenarioGuide::VisualBounds(const ContentItem &i) -> std::pair<Vector3, Vector3> {
  if (!i.visualAsset.empty())
    return {{}, i.halfExtents};
  const auto &r = i.role;
  if (r == "generator")
    return {{0, 90, 0}, {75, 100, 145}};
  if (r == "secpanel" || r == "convpanel")
    return {{0, 37, 0}, {i.halfExtents.x, 45, i.halfExtents.z + 8}};
  if (r == "connector")
    return {{0, 50, 0}, {35, 15, 20}};
  if (r == "slot")
    return {{0, 65, 0}, {55, 45, 25}};
  if (r == "radio")
    return {{0, 38, 0}, {35, 42, 25}};
  if (r == "doll")
    return {{0, 20, 0}, {30, 35, 25}};
  if (r == "map" || r == "sign")
    return {{0, 75, 0}, {(std::min)(i.halfExtents.x, 80.f), 35, 8}};
  if (r == "card2")
    return {{0, 52.5f, 0}, {22, 5, 14}};
  return {{}, i.halfExtents};
}

auto ScenarioGuide::WirePoint(Vector2 a, Vector2 b, Vector2 c, Vector2 d, float t) -> Vector2 {
  const float q = 1 - t;
  return {q * q * q * a.x + 3 * q * q * t * b.x + 3 * q * t * t * c.x +
              t * t * t * d.x,
          q * q * q * a.y + 3 * q * q * t * b.y + 3 * q * t * t * c.y +
              t * t * t * d.y};
}

auto ScenarioGuide::HitWire(Vector2 point, Vector2 a, Vector2 b, Vector2 c, Vector2 d,
                    float radius) -> bool {
  auto prev = a;
  for (int n = 1; n <= 32; ++n) {
    const auto next = WirePoint(a, b, c, d, n / 32.f);
    const float dx = next.x - prev.x, dy = next.y - prev.y;
    const float t =
        std::clamp(((point.x - prev.x) * dx + (point.y - prev.y) * dy) /
                       (std::max)(dx * dx + dy * dy, .001f),
                   0.f, 1.f);
    if (std::hypot(point.x - prev.x - t * dx, point.y - prev.y - t * dy) <=
        radius)
      return true;
    prev = next;
  }
  return false;
}

auto ScenarioGuide::Hint(const ScenarioPresentation::Goal &g) -> int {
  using namespace ScenarioGuideKey;
  if (g.caption != 11) {
    constexpr int hints[] = {Curtain, Pamphlet, Toilet, Cabinet, Table, Lounge,
                             Staff,   Chick,    Bait,   Trap,    Stairs};
    return g.caption == 18 ? Glass : hints[std::clamp(g.caption, 0, 10)];
  }
  if (g.id == "belt.top")
    return BeltDown;
  if (g.id == "b1.landing")
    return Boarded;
  if (g.id == "cargo.reader" && g.icon == 0)
    return CargoOffline;
  if (g.id == "L2:datzrwb2mqkru")
    return EscapeWarehouse;
  if (g.id == "L2:j0gc3o2vmr954" || g.id == "L2:cfjzi4gnmr9t4" ||
      g.id == "L2:4ekb8zeopjwyt")
    return B1Passage;
  if (g.id == "L2:connector")
    return Connector;
  if (g.id == "connector.slot")
    return Slot;
  if (g.id == "L2:cardkey")
    return MasterCard;
  if (g.id == "doll.bait")
    return PlaceBait;
  if (g.id == "L2:radio_shelf" || g.id == "doll.room")
    return Radio;
  if (g.id == "shutter.panel")
    return g.icon == 7 ? SecurityLesson : Shutter;
  if (g.id == "generator")
    return Generator;
  if (g.id == "belt.panel")
    return BeltPanel;
  if (g.id == "belt.bottom")
    return BeltUp;
  return g.icon == 3 || g.icon == 6 ? Radio : Cargo;
}

auto ScenarioGuide::Milestones(const LevelScenario &s) -> std::array<bool, 6> {
  if (s.chapter == 1)
    return {s.fired.contains("TRG01_02"),
            s.fired.contains("TRG01_04"),
            s.Flag("toilet.visited"),
            s.Flag("broken:break.table"),
            s.Flag("staff.opened") &&
                (s.Flag("card1") || s.Flag("stairs.unlocked")),
            s.Flag("staff.trapped")};
  return {s.Flag("upper.generator.on"), s.Flag("power"),   s.Flag("elevator.power"),
          s.Flag("card2"),              s.Flag("belt.up"), s.Flag("ending")};
}

auto BabyDollApplication::CurrentScenarioGoal() -> ScenarioPresentation::Goal {
  auto &s = *levelScenario;
  if(genericContentMode||s.Flag("ui.customObjective"))return {s.objectiveTarget,-1,7};
  auto *nearest = ScenarioBinding("toilet.m");
  if (auto *f = ScenarioBinding("toilet.f");
      f && nearest &&
      PrototypeMath::Distance(player->GetPosition(),
                              f->item.transform.position) <
          PrototypeMath::Distance(player->GetPosition(),
                                  nearest->item.transform.position))
    nearest = f;
  auto goal = ScenarioPresentation::FirstFloorGoal(
      s, traversal->IsActive(), inventory->Get(1) != 0,
      nearest && nearest->door->state.targetOpen,
      ScenarioCondition("monsterInside:staff.room"));
  if (goal.id == "toilet.m" && nearest)
    goal.id = nearest->item.designID;
  if (goal.id == "stairs.door" && !s.Flag("stairs.unlocked") &&
      s.Find("stairs.approach"))
    if (auto *door = ScenarioBinding("stairs.door")) {
      const auto target =
          door->item.transform.ToMatrix().TransformPoint(door->item.entryPoint);
      if (!InteractionAssist::Score(
              space, player->GetPosition(), target - player->GetPosition(),
              target, door->item.interactionRadius, 70, door->obstacle))
        goal.id = "stairs.approach";
    }
  if (s.chapter == 1 && s.stage >= 6 && s.stage <= 7 &&
      !(s.stage == 6 && nearest && nearest->door->state.targetOpen)) {
    const auto p = player->GetPosition();
    if (p.x > s.Find("L1:hnqevqhjodvz4")->transform.position.x &&
        !traversal->IsActive())
      goal = {"L1:lv4qmw2wxfogo", 4, 2};
    else if (p.x < s.Find("L1:io8wadezodu9y")->transform.position.x)
      goal = {"L1:io8wadezodu9y", 3, 1};
    else
      goal = {"L1:hnqevqhjodvz4", 3, 1};
  }
  if (s.chapter == 2) {
    // LV02 (B1F level design V04): upper battery -> upper generator -> LV2
    // card -> conveyor door -> descending belt; lower connector -> hall
    // generator -> LV3 card (security) -> control panel -> ascending belt ->
    // cargo elevator. L_B1F_Factory rooms connect through the hall.
    const bool oldRoute = s.Find("L2:cfjzi4gnmr9t4") != nullptr;
    std::string held;
    for (auto &b : contentScene->gameplay)
      if (b.acquired && inventory->Holds(b.item.keyID)) {
        held = b.item.role;
        break;
      }
    const auto *landing = s.Find("b1.landing");
    const bool lower = landing &&
        std::abs(player->GetPosition().y - landing->transform.position.y) < 150;
    // Maps without the upper sequence (Map_Prototype) start at the belt.
    const bool upperSequence = s.Find("upper.generator") != nullptr;
    const bool control = ScenarioCondition("playerInside:control.room"),
               display = ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"),
               powerRoom = ScenarioCondition("playerInside:L2:t3sukbjam4jvb"),
               dolls = ScenarioCondition("playerInside:doll.room"),
               security = ScenarioCondition("playerInside:L2:4mdwkhn7m0wov");
    if (!lower && !s.Flag("belt.up")) {
      if (upperSequence && !s.Flag("upper.power"))
        goal = {held == "battery" ? "upper.slot" : "upper.battery", 11, 7};
      else if (upperSequence && !s.Flag("upper.generator.on"))
        goal = {"upper.generator", 11, 7};
      else if (upperSequence && !s.Flag("conveyor.open"))
        goal = {s.Flag("card1") ? "conveyor.door" : "card.lv2", 11,
                s.Flag("card1") ? 1 : 4};
      else
        goal = {"belt.top", 11, 5};
    } else if (!s.Flag("power")) {
      goal = {held == "connector" ? "connector.slot" : "L2:connector", 11, 7};
      if (held != "connector" && !s.Flag("control.visited"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (held != "connector") {
        // L_B1F keeps the connector inside the control room: point at it
        // there instead of sending the player out through the passage.
        const auto *connector = s.Find("L2:connector");
        const auto *room = s.Find("control.room");
        const bool connectorInControl =
            connector && room &&
            ScenarioContains(*room, connector->transform.position);
        if (control && !connectorInControl)
          goal = {"L2:j0gc3o2vmr954", 11, 1};
        else if (display && oldRoute)
          goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      }
    } else if (!s.Flag("elevator.power")) {
      goal = {"generator", 11, 7};
      if (control)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (display && oldRoute)
        goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      else if (dolls)
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else if (!s.Flag("card2")) {
      goal = {"L2:cardkey", 11, 4};
      // L_B1F: the 4ekb passage joins the main hall to the security room.
      if (!oldRoute && !security && s.Find("L2:4ekb8zeopjwyt"))
        goal = {"L2:4ekb8zeopjwyt", 11, 1};
      else if (oldRoute && powerRoom)
        goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      else if (display)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (control)
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (dolls)
        goal = {"L2:4ekb8zeopjwyt", 11, 1};
    } else if (!s.Flag("belt.up")) {
      goal = {"belt.panel", 11, 7};
      if (powerRoom && oldRoute)
        goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      else if (display)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (dolls)
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else {
      goal = {lower ? "belt.bottom" : "cargo.reader", 11, 5};
      if (goal.id == "belt.bottom") {
        if (control)
          goal = {"L2:datzrwb2mqkru", 11, 1};
        else if (display)
          goal = {"L2:j0gc3o2vmr954", 11, 1};
        else if (powerRoom && oldRoute)
          goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      }
    }
    if (s.ride > 0)
      goal = {s.ride == 1 ? "b1.landing" : "cargo.reader", 11, 5};
  }
  if (s.chapter == 2 && goal.id == "doll.room" && s.Find("doll.bait"))
    goal.id = "doll.bait";
  return goal;
}

auto BabyDollApplication::Lv02CheckpointLabel() const -> std::string {
  const auto &s = *levelScenario;
  const auto *landing = s.Find("b1.landing");
  const bool lower = landing && std::abs(player->GetPosition().y -
                                         landing->transform.position.y) < 150;
  // Checkpoint names of the LV02 level design (V04).
  return s.Flag("belt.up")            ? (lower ? "제어판 가동" : "탈출 복도")
         : s.Flag("elevator.power")   ? "지하홀 발전기"
         : s.Flag("power")            ? "하층 동력 복구"
         : s.Flag("control.visited")  ? "하층 제어실"
         : s.Flag("conveyor.open")    ? "컨베이어 출입문"
                                      : "시작";
}

auto BabyDollApplication::Lv02Stage() -> std::array<std::string, 3> {
  // Developer label: level ID, place and content of B1F LV02 (design V04).
  const auto &s = *levelScenario;
  const auto P = player->GetPosition();
  const auto *landing = s.Find("b1.landing");
  const bool lower =
      landing && std::abs(P.y - landing->transform.position.y) < 150;
  const auto nearTo = [&](const char *id, float range) {
    const auto *i = s.Find(id);
    return i && PrototypeMath::Distance(P, i->transform.position) < range;
  };
  const auto in = [&](const std::string &room) {
    return ScenarioCondition("playerInside:" + room);
  };
  using Row = std::array<std::string, 3>;
  if (s.Flag("cargo.started"))
    return s.Flag("ending") ? Row{"LV02_26", "지하", "CS02_05 · 방에 불이 하나씩 켜진다"}
                            : Row{"LV02_25", "화물엘베", "CS02_02 · 엘베 문"};
  if (s.ride == 2)
    return s.alarmCount >= 5
               ? Row{"LV02_23", "컨베이어 A (상행)", "CS02_03 · 크리처가 벨트를 타고 올라온다!"}
               : Row{"LV02_22", "컨베이어 A (상행)",
                     "알림등 " + std::to_string(s.alarmCount) + "/5"};
  if (s.ride == 1)
    return {"LV02_10", "컨베이어 A (하행)", "하행 벨트로 하층부에 내려간다"};
  if (s.Flag("belt.up") && !lower)
    return {"LV02_24", "상층부 컨베이어 문 → 화물엘베",
            "화물엘베 리더기에 LV3 카드키를 대라"};
  if (!lower) {
    if (!s.Flag("upper.power"))
      return nearTo("upper.generator", 700)
                 ? Row{"LV02_03", "상층부 복도 북쪽 벽 (연결부)",
                       "배터리 커넥터를 연결부에 끼워라"}
                 : Row{"LV02_01", "계단 → 상층부 복도",
                       "왼쪽은 캄캄하다 · 불빛이 있는 발전기 쪽으로"};
    if (!s.Flag("upper.generator.on"))
      return {"LV02_04", "상층 발전기 앞", "동력 발전기 미니게임 (미니게임 1)"};
    if (!s.Flag("card1") && !s.Flag("conveyor.open"))
      return {"LV02_06", "연결부 옆 책상", "책상 위 LV2 카드키를 주워라"};
    if (!s.Flag("conveyor.open"))
      return nearTo("cargo.reader", 300)
                 ? Row{"LV02_07", "직원용 화물엘베 앞",
                       "리더기는 빨강 · 하층 전원과 LV3 카드키가 필요하다"}
                 : Row{"LV02_08", "컨베이어 출입문 앞",
                       "리더기에 LV2 카드키를 대라"};
    return {"LV02_10", "급식엘베 앞", "하행 벨트에 올라탄다"};
  }
  if (!s.Flag("power")) {
    if (in("doll.room") && !s.Flag("control.visited"))
      return {"LV02_11", "인형창고 (벨트 하차장)",
              "크리처가 강화문을 두드린다 · 작은 틈으로 제어실에 피하라"};
    if (in("control.room"))
      return {"LV02_13", "제어실", "벽보를 읽고 책상 위 커넥터를 챙겨라"};
    if (inventory->Contains(102))
      return nearTo("connector.slot", 400)
                 ? Row{"LV02_16", "커넥터 연결부", "커넥터를 끊어진 전선 사이에 끼워라"}
                 : Row{"LV02_14", "지하홀 → 진열대 창고",
                       "크리처를 피해 커넥터 연결부로 · 유리 조심"};
    return {"LV02_12", "인형창고 → 제어실", "플레이어 전용 통로로 제어실에"};
  }
  if (!s.Flag("elevator.power"))
    return {"LV02_17", "지하홀 발전기 앞",
            "발전기 미니게임 · 경고등이 크리처를 부른다"};
  if (!s.Flag("card2"))
    return in("L2:4mdwkhn7m0wov")
               ? Row{"LV02_20", "경비실", "LV3 카드키를 주워라"}
               : Row{"LV02_19", "제어실", "제어판 리더기는 빨강 · 경비실에서 LV3 카드키를"};
  if (!s.Flag("belt.up"))
    return {"LV02_21", "제어실", "LV3 카드키로 제어판을 열고 미니게임 2"};
  return {"LV02_22", "인형창고 상자 계단", "상자 계단에서 상행 벨트에 올라탄다"};
}

auto BabyDollApplication::ResumeScenarioGuide() -> void {
  scenarioDeveloper = false;
  pending = {};
  accumulator = 0;
  inspect = paused = grayboxReview = false;
  SetCaptured(!levelScenario || levelScenario->readID.empty());
}

auto BabyDollApplication::DrawScenarioMenu() -> void {
  InputState empty;HandleWidgetMenu(empty,0);UpdateWidgetMenus(empty,0);
}

bool BabyDollApplication::StartScreenOpen() const {
  return levelScenario && levelScenario->time < .1f && paused &&
         progress.stage != EscapeStage::Cleared;
}

bool BabyDollApplication::HasSavedRun() const {
  std::filesystem::path path;
  return contentScene && Paths::GetAbsolutePath(CheckpointPath(), path) &&
         std::filesystem::exists(path);
}
