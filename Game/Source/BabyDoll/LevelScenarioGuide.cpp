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
  return !s.Flag("power")            ? TaskPower
         : !s.Flag("card2")          ? TaskCard
         : !s.Flag("confined")       ? TaskTrap
         : !s.Flag("elevator.power") ? TaskGenerator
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
         : role == "connector"                    ? UseConnector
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
  return {s.Flag("power"),          s.Flag("card2"),   s.Flag("confined"),
          s.Flag("elevator.power"), s.Flag("belt.up"), s.Flag("ending")};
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
    // Map_Prototype routes through the display-room/power-room passage;
    // L_B1F_Factory has no such passage, so its rooms connect through the hall.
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
    if (!s.Flag("power")) {
      // LV02 play flow: the cargo reader and the security-panel lesson are
      // optional. Upper floor -> descending belt; lower floor -> connector.
      goal = {!lower ? "belt.top"
              : held == "connector" ? "connector.slot"
                                    : "L2:connector",
              11, !lower ? 5 : 7};
      if (lower && held != "connector" && !s.Flag("control.visited"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (lower && held != "connector") {
        // L_B1F keeps the connector inside the control room: point at it
        // there instead of sending the player out through the passage.
        const auto *connector = s.Find("L2:connector");
        const auto *control = s.Find("control.room");
        const bool connectorInControl =
            connector && control &&
            ScenarioContains(*control, connector->transform.position);
        if (ScenarioCondition("playerInside:control.room") && !connectorInControl)
          goal = {"L2:j0gc3o2vmr954", 11, 1};
        else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"))
          { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
      }
    } else if (!s.Flag("card2")) {
      goal = {"L2:cardkey", 11, 4};
      // Reach security through the player-only route, avoiding the main hall.
      if (!oldRoute) {
        // L_B1F: the 4ekb passage joins the main hall to the security room.
        if (!ScenarioCondition("playerInside:L2:4mdwkhn7m0wov") &&
            s.Find("L2:4ekb8zeopjwyt"))
          goal = {"L2:4ekb8zeopjwyt", 11, 1};
      } else if (ScenarioCondition("playerInside:L2:t3sukbjam4jvb"))
        { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
      else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"))
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (ScenarioCondition("playerInside:control.room"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (ScenarioCondition("playerInside:doll.room"))
        goal = {"L2:4ekb8zeopjwyt", 11, 1};
    } else if (!s.Flag("confined")) {
      bool baitInside = false;
      if (const auto *room = s.Find("doll.room"))
        for (const auto &lure : s.lures)
          if (auto *b = ScenarioBinding(lure.id);
              b && b->lureRemaining > 0 &&
              ScenarioContains(*room, b->lurePosition))
            baitInside = true;
      goal = {baitInside || ScenarioCondition("monsterInside:doll.room")
                  ? "shutter.panel"
              : held == "radio" || held == "doll" ? "doll.room"
                                                  : "L2:radio_shelf",
              11, 6};
      if (!baitInside && !ScenarioCondition("monsterInside:doll.room")) {
        const bool carryingBait = held == "radio" || held == "doll";
        if (ScenarioCondition("playerInside:control.room"))
          goal = {carryingBait ? "L2:datzrwb2mqkru" : "L2:j0gc3o2vmr954", 11,
                  1};
        else if (ScenarioCondition("playerInside:doll.room") && !carryingBait)
          goal = {"L2:datzrwb2mqkru", 11, 1};
        else if (ScenarioCondition("playerInside:L2:4mdwkhn7m0wov"))
          goal = {"L2:4ekb8zeopjwyt", 11, 1};
        else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj") &&
                 carryingBait)
          goal = {"L2:j0gc3o2vmr954", 11, 1};
        else if (ScenarioCondition("playerInside:L2:t3sukbjam4jvb"))
          { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
      }
      if (baitInside && ScenarioCondition("playerInside:doll.room"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else if (!s.Flag("elevator.power"))
      goal = {"generator", 11, 7};
    else if (!s.Flag("belt.up"))
      goal = {"belt.panel", 11, 7};
    else
      goal = {lower ? "belt.bottom" : "cargo.reader", 11, 5};
    if (goal.id == "shutter.panel" && s.Flag("power") && oldRoute &&
        !ScenarioCondition("playerInside:control.room"))
      goal = {ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj")
                  ? "L2:j0gc3o2vmr954"
                  : "L2:cfjzi4gnmr9t4",
              11, 1};
    // Keep the next action local while the objective remains the same task.
    const bool control = ScenarioCondition("playerInside:control.room"),
               display = ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"),
               powerRoom = ScenarioCondition("playerInside:L2:t3sukbjam4jvb"),
               dolls = ScenarioCondition("playerInside:doll.room");
    if (goal.id == "generator") {
      if (control)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (display)
        { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
      else if (dolls)
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else if (goal.id == "belt.panel") {
      if (powerRoom)
        { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
      else if (display)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (dolls)
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else if (goal.id == "belt.bottom") {
      if (control)
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (display)
        goal = {"L2:j0gc3o2vmr954", 11, 1};
      else if (powerRoom)
        { if (oldRoute) goal = {"L2:cfjzi4gnmr9t4", 11, 1}; }
    }
    if (s.ride > 0)
      goal = {s.ride == 1 ? "b1.landing" : "cargo.reader", 11, 5};
    if (goal.id == "L2:radio_shelf") {
      auto *preferred = ScenarioBinding(goal.id);
      if (!preferred || preferred->acquired || preferred->destroyed) {
        float closest = 1e9f;
        for (const auto &b : contentScene->gameplay)
          if (!b.acquired && !b.destroyed && b.item.enabled &&
              b.item.designID.starts_with("L2:") &&
              (b.item.role == "radio" || b.item.role == "doll")) {
            const float d = PrototypeMath::Distance(player->GetPosition(),
                                                    b.item.transform.position);
            if (d < closest) {
              closest = d;
              goal = {b.item.designID, 11, b.item.role == "radio" ? 6 : 3};
            }
          }
      }
    }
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
  return s.Flag("belt.up")          ? "벨트 상행 전환"
         : s.Flag("elevator.power") ? "엘리베이터 전원"
         : s.Flag("confined")       ? "크리처 감금"
         : s.Flag("card2")          ? "카드키 습득"
         : s.Flag("power")          ? "동력 복구"
         : lower                    ? "인형창고 도착"
                                    : "시작";
}

auto BabyDollApplication::Lv02Stage() -> std::array<std::string, 3> {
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
  if (s.Flag("cargo.started"))
    return s.cut > 0 ? std::array<std::string, 3>{"LV02_22", "화물엘베",
                                                  "엘리베이터가 내려간다"}
                     : std::array<std::string, 3>{"LV02_23", "지하 대형 창고",
                                                  "큰 창고에 불이 하나씩 켜진다…"};
  if (s.cut > 0 && s.Flag("elevator.power") && !s.Flag("belt.up") &&
      s.stage == 16)
    return {"LV02_16", "동력제어실", "CS02_01 · 엘리베이터에 전력이 들어간다"};
  if (s.ride == 2)
    return s.alarmCount >= 5
               ? std::array<std::string, 3>{"LV02_20", "컨베이어 A",
                                            "크리처가 벨트를 타고 올라온다!"}
           : s.alarmCount >= 1
               ? std::array<std::string, 3>{"LV02_19", "컨베이어 A",
                                            "상행 오류 알림 " +
                                                std::to_string(s.alarmCount) +
                                                "/5"}
               : std::array<std::string, 3>{"LV02_18", "컨베이어 A",
                                            "상행 벨트로 상층부까지"};
  if (s.ride == 1)
    return {"LV02_04", "컨베이어 A", "하행 벨트로 하층부로 내려간다"};
  if (s.Flag("belt.up") && !lower)
    return {"LV02_21", "상층부 복도 → 화물엘베",
            "화물엘베 카드 리더기에 카드키를 대고 잠시 자리를 지켜라"};
  if (!lower && !s.Flag("power")) {
    if (nearTo("belt.top", 400))
      return {"LV02_03", "급식엘베 앞",
              "급식엘베 입구로 걸어 들어가 하행 벨트에 올라탄다"};
    if (nearTo("cargo.reader", 300))
      return {"LV02_02", "직원용 화물엘베 앞",
              "붉은 등 · 전원과 카드키가 필요하다 · 서쪽 급식엘베로"};
    return {"LV02_01", "상층부 복도", "통창 너머 하층부를 내려다본다 · 서쪽으로"};
  }
  if (!s.Flag("power")) {
    if (inventory->Contains(102))
      return {"LV02_10", "동력제어실", "커넥터를 끊어진 전선 사이 연결부에 끼워라"};
    if (in("L2:t3sukbjam4jvb"))
      return {"LV02_09", "동력제어실", "안내문을 읽고 커넥터를 찾아라 (통창 아래 벽)"};
    if (in("L2:v4qyzpk4m9jnj"))
      return {"LV02_08", "진열대 창고", "지도를 따라 동력제어실로 · 라디오·소리 인형"};
    if (in("control.room"))
      return s.Flag("poster.read")
                 ? std::array<std::string, 3>{"LV02_07", "제어실",
                                              "보안문 제어판으로 보안문을 여닫을 수 있다"}
                 : std::array<std::string, 3>{"LV02_06", "제어실",
                                              "컨베이어 제어판은 동력이 없다 · 벽보를 읽어라"};
    return {"LV02_05", "인형창고", "플레이어 전용 통로로 제어실로"};
  }
  if (!s.Flag("card2"))
    return in("L2:4mdwkhn7m0wov")
               ? std::array<std::string, 3>{"LV02_12", "경비실",
                                            "빨간 마스터 카드키를 주워라"}
               : std::array<std::string, 3>{"LV02_11", "메인 홀",
                                            "조명이 켜졌다 · 경비실에서 카드키를 찾아라"};
  if (!s.Flag("confined"))
    return ScenarioCondition("monsterInside:doll.room")
               ? std::array<std::string, 3>{"LV02_14", "제어실",
                                            "보안문 제어판으로 인형창고 방화셔터를 내려 가둬라"}
               : std::array<std::string, 3>{"LV02_13", "인형창고",
                                            "라디오·소리 인형으로 크리처를 인형창고로 유인"};
  if (!s.Flag("elevator.power"))
    return {"LV02_15", "동력제어실",
            "발전기 미니게임 · 경고등이 크리처를 부른다 · 숨을 곳을 확인"};
  if (!s.Flag("belt.up"))
    return {"LV02_17", "제어실", "컨베이어 제어판 미니게임 · 벨트를 상행으로"};
  return {"LV02_18", "인형창고",
          "상자 계단을 밟고 서쪽 벨트 하차장으로 걸어가 상행 벨트에 올라탄다"};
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
