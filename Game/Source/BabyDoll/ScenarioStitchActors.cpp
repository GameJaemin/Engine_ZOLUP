#include "ScenarioStitchActors.h"
#include "BabyDollApplication.h"
#include "Component/AnimationComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "Core/Log.h"
#include "GameRig.h"
#include "GameplaySpace.h"
#include "HideTableComponent.h"
#include "LayerNavigation.h"
#include "PatrolRouteAuthoring.h"
#include "PoseAnimatorComponent.h"
#include "StitchVisualComponent.h"
#include <algorithm>
#include <bit>
#include <string>

namespace {
bool SameRoute(const std::vector<Vector3> &a, const std::vector<Vector3> &b) {
  if (a.size() != b.size())
    return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if ((a[i] - b[i]).Length() > .001f)
      return false;
  return true;
}
bool HasPlacedEffect(GameObject *root) {
  if (!root)
    return false;
  const char *parts[]{"Stitch StitchTorsoLeft", "Stitch StitchTorsoRight",
                      "Stitch StitchHeadLeft",  "Stitch StitchHeadRight",
                      "Stitch LeftArm",         "Stitch RightArm",
                      "Stitch LeftLeg",         "Stitch RightLeg",
                      "Opened inner mouth"};
  for (auto name : parts)
    if (!GameRig::FindPart(root, name))
      return false;
  int segments = 0, fangs = 0;
  for (auto *child : root->GetChildren()) {
    segments += child->GetName() == "Tentacle segment";
    fangs += child->GetName() == "Inner fang";
  }
  return segments == 18 && fangs == 10;
}
// Floor points just either side of a door leaf, along its thin axis. A door's
// origin may sit at mid-height, so the points take the given floor height.
std::pair<Vector3, Vector3> DoorSides(const ContentItem &i, float reach, float floor) {
  const bool thinX = i.halfExtents.x < i.halfExtents.z;
  const float d = (thinX ? i.halfExtents.x : i.halfExtents.z) + reach;
  Vector3 a{}, b{};
  (thinX ? a.x : a.z) = d;
  (thinX ? b.x : b.z) = -d;
  const auto m = i.transform.ToMatrix();
  Vector3 pa = m.TransformPoint(a), pb = m.TransformPoint(b);
  pa.y = pb.y = floor;
  return {pa, pb};
}
// The monsterBlocked room (Area) holding the point, if any.
const ContentItem *NoEntryRoomAt(const ContentSceneState &scene, const Vector3 &point) {
  for (const auto &room : scene.document.items) {
    if (!room.monsterBlocked || !ContentPlacementEnabled(scene, room))
      continue;
    Matrix4x4 inverse;
    if (!ContentWorldTransform(scene, room).ToMatrix().GetAffineInverse(inverse))
      continue;
    const Vector3 q = inverse.TransformPoint(point);
    if (std::abs(q.x) <= room.halfExtents.x && std::abs(q.y) <= room.halfExtents.y &&
        std::abs(q.z) <= room.halfExtents.z)
      return &room;
  }
  return nullptr;
}
} // namespace

bool BabyDollApplication::InStitchNoEntry(const Vector3 &point) const {
  return StitchNoEntryRoom(point) != nullptr;
}

const ContentItem *BabyDollApplication::StitchNoEntryRoom(const Vector3 &point) const {
  return contentScene ? NoEntryRoomAt(*contentScene, point) : nullptr;
}

bool BabyDollApplication::StitchDoorBlocked(const ContentGameplayBinding &b) const {
  if (!b.door)
    return false;
  const auto &i = b.item;
  // v5 5.1.3 / 20:08: a keycard door is a wall until the player first opens it.
  if (i.monsterCannotOpen || !b.door->MonsterCanBreak())
    return true;
  if (levelScenario && i.role == "shutter") {
    const auto shutter = levelScenario->shutters.find(i.designID);
    if (shutter != levelScenario->shutters.end() && shutter->second.closed)
      return true;
  }
  // A door with both sides inside a no-entry room (toilet stall) is out of his
  // reach. The room's entrance has one side outside: he knocks and breaks it
  // (v5 5.1.3) but still cannot enter.
  if (b.door->state.broken)
    return false;
  const auto [front, back] = DoorSides(
      i, config.monsterRadius + 12,
      config.floorHeights[config.FloorAt(i.transform.position.y)]);
  return InStitchNoEntry(front) && InStitchNoEntry(back);
}

float BabyDollApplication::StitchDoorGap(const ContentGameplayBinding &binding) const {
  Matrix4x4 inverse;
  if (!binding.item.transform.ToMatrix().GetAffineInverse(inverse))
    return PrototypeMath::Distance(brain->GetPosition(), binding.item.transform.position);
  const Vector3 q = inverse.TransformPoint(brain->GetPosition()) - binding.item.collisionOffset;
  const Vector3 &h = binding.item.halfExtents;
  const float dx = (std::max)(0.f, std::abs(q.x) - h.x), dz = (std::max)(0.f, std::abs(q.z) - h.z);
  return std::hypot(dx * binding.item.transform.scale.x, dz * binding.item.transform.scale.z);
}

GameplaySpace BabyDollApplication::StitchNavigation(StitchState state) const {
  GameplaySpace result = space;
  if (!contentScene)
    return result;
  // QA 1F-12: his collision radius is tuned small (28 cm) for narrow gaps, but
  // his body mesh is wider. Walking up to the table the player hides in, he
  // stopped 28 cm off its edge and his body showed through the table. Keep
  // him a little further off that one table only.
  if (occupiedTable >= 0 && std::size_t(occupiedTable) < tables.size() && tables[occupiedTable]) {
    const std::size_t index = tables[occupiedTable]->obstacleIndex;
    if (index < result.obstacles.size()) {
      const float pad = levelScenario ? levelScenario->Tune("stitchTablePad", 30.f) : 30.f;
      auto &o = result.obstacles[index];
      o.minimum.x -= pad; o.minimum.z -= pad; o.maximum.x += pad; o.maximum.z += pad;
      if (o.turned) { o.halfX += pad; o.halfZ += pad; }
    }
  }
  // stitch.nodoors (B1F, from the upper generator until the doll-storage
  // alarm): he patrols where he can walk now and leaves every door as it is,
  // so no door is found open or broken before the story uses it.
  if (levelScenario && levelScenario->Flag("stitch.nodoors"))
    return result;
  for (const auto &b : contentScene->gameplay) {
    if (!b.door || b.obstacle >= result.obstacles.size() || StitchDoorBlocked(b))
      continue; // blocked: stays as it is (shut = wall)
    if (state == StitchState::Patrol && b.door->state.locked)
      continue; // on patrol he leaves a locked door shut
    // QA B1-06: a door he gave up knocking on stays a wall while he leaves it
    // alone (no Hold at it then), or he walked through it shut.
    if (levelScenario && levelScenario->knockSkipTime > 0 &&
        levelScenario->knockSkipID == b.item.designID && !b.door->IsPassable())
      continue;
    // A shut door right in front of him that he is not opening or knocking on
    // (his route did not run through it, so the door loop never used it)
    // stays solid for this step, or he walked through it closed (진열대 창고
    // 문). He is not inside it yet: one already overlapping it goes on through
    // rather than sticking. A scripted move is left as authored.
    if (levelScenario && !levelScenario->scriptMonster && !b.door->IsPassable() &&
        levelScenario->knockID != b.item.designID) {
      Matrix4x4 inverse;
      if (b.item.transform.ToMatrix().GetAffineInverse(inverse)) {
        const Vector3 local = inverse.TransformPoint(brain->GetPosition());
        const Vector3 h = b.item.halfExtents;
        const float r = config.monsterRadius;
        const float x = std::abs(local.x), z = std::abs(local.z);
        const bool overlapping = x < h.x + r - 1 && z < h.z + r - 1;
        const bool near = x < h.x + r + 30 && z < h.z + r + 30;
        if (near && !overlapping)
          continue;
      }
    }
    // Every other door is opened (patrol) or knocked down (suspicious/chase)
    // when he reaches it, so his route may run through it.
    result.obstacles[b.obstacle].enabled = false;
  }
  return result;
}

std::optional<Vector3> BabyDollApplication::StitchEntranceSpot(const ContentGameplayBinding &b) const {
  if (!b.door || StitchDoorBlocked(b))
    return std::nullopt;
  const int floor = config.FloorAt(b.item.transform.position.y);
  const auto [front, back] = DoorSides(b.item, config.monsterRadius + 12, config.floorHeights[floor]);
  const bool frontIn = InStitchNoEntry(front);
  if (frontIn == InStitchNoEntry(back))
    return std::nullopt; // not an entrance
  const Vector3 outside = frontIn ? back : front, inside = frontIn ? front : back;
  Vector3 out = outside - inside;
  out.y = 0;
  const float length = out.Length();
  if (length < .001f)
    return std::nullopt;
  out = out / length;
  const Vector3 side{-out.z, 0, out.x};
  // Right outside the door first; a prop beside the doorway pushes the spot
  // further out or along the wall.
  for (float away : {0.f, 15.f, 30.f, 45.f, 60.f, 80.f, 100.f})
    for (float along : {0.f, 15.f, -15.f, 30.f, -30.f}) {
      const Vector3 spot = outside + out * away + side * along;
      if (!InStitchNoEntry(spot) && space.IsFree(spot, config.monsterRadius, 296))
        return spot;
    }
  return std::nullopt;
}

Vector3 BabyDollApplication::StitchApproach(const Vector3 &goal) const {
  const ContentItem *room = contentScene ? NoEntryRoomAt(*contentScene, goal) : nullptr;
  if (!room)
    return goal;
  const int floor = config.FloorAt(goal.y);
  std::optional<Vector3> best;
  for (const auto &b : contentScene->gameplay) {
    if (!b.door || StitchDoorBlocked(b) || config.FloorAt(b.item.transform.position.y) != floor)
      continue;
    const auto [front, back] = DoorSides(b.item, config.monsterRadius + 12, config.floorHeights[floor]);
    const bool frontIn = InStitchNoEntry(front);
    if (frontIn == InStitchNoEntry(back))
      continue; // not an entrance
    const Vector3 inside = frontIn ? front : back;
    const auto spot = StitchEntranceSpot(b);
    if (!spot)
      continue;
    const Vector3 outside = *spot;
    // Only an entrance of the room that holds the goal (the two toilets sit
    // side by side: the other one's door can be nearer).
    if (NoEntryRoomAt(*contentScene, inside) != room)
      continue;
    if (!best || PrototypeMath::Distance(outside, goal) < PrototypeMath::Distance(*best, goal))
      best = outside;
  }
  return best.value_or(goal);
}

bool BabyDollApplication::ValidateStitchAccess() const {
  if (!contentScene || !levelScenario)
    return true;
  const auto &s = *levelScenario;
  std::vector<std::string> errors;
  const auto check = [&](const Vector3 &p, const std::string &what) {
    if (const auto *room = StitchNoEntryRoom(p))
      errors.push_back(what + " 지점(" + std::to_string(int(p.x)) + ", " + std::to_string(int(p.y)) + ", " +
                       std::to_string(int(p.z)) + ")이 스티치 진입 금지 방(" + room->designID + ") 안에 있다");
  };
  for (const auto &object : world->GetGameObjects())
    if (const auto *route = object->GetComponent<PatrolRouteComponent>();
        route && !object->IsPendingDestroy()) {
      const auto points = PatrolRouteAuthoring::Collect(*route).points;
      for (std::size_t n = 0; n < points.size(); ++n)
        check(points[n], "순찰 경로 " + route->routeID + "[" + std::to_string(n) + "]");
    }
  for (const char *id : {"monster.1", "monster.2"})
    if (const auto *i = s.Find(id))
      check(i->transform.position, std::string("스티치 시작 ") + id);
  // Scripted steps that place or walk Stitch (spawn|point, move|point, the
  // legacy patrol|p1,p2 list). Alarms call him to their device.
  for (const auto &[id, item] : s.authored) {
    if (!item)
      continue;
    if ((item->role == "generator" || item->role == "convpanel" || id == "belt.panel") &&
        item->enabled)
      check(item->transform.position, "경보 장치 " + id);
    for (const auto &line : LevelDesign::Split(item->triggerActions, '\n')) {
      const auto a = LevelDesign::Split(line, '|');
      if (a.size() < 2)
        continue;
      if (a[0] == "spawn" || a[0] == "move") {
        if (const auto *target = s.Find(a[1]))
          check(target->transform.position, id + " 단계 " + a[0] + "|" + a[1]);
      } else if (a[0] == "patrol" && !PatrolRouteAuthoring::Find(*world, a[1])) {
        for (const auto &point : LevelDesign::Split(a[1], ','))
          if (const auto *target = s.Find(point))
            check(target->transform.position, id + " 단계 patrol|" + point);
      }
    }
  }
  // Each entrance of a no-entry room needs a spot outside it where Stitch can
  // stand: that is where he listens, waits and knocks.
  for (const auto &b : contentScene->gameplay) {
    if (!b.door || StitchDoorBlocked(b))
      continue;
    const int floor = config.FloorAt(b.item.transform.position.y);
    const auto [front, back] = DoorSides(b.item, config.monsterRadius + 12, config.floorHeights[floor]);
    if (InStitchNoEntry(front) == InStitchNoEntry(back))
      continue;
    if (!StitchEntranceSpot(b))
      errors.push_back("스티치 진입 금지 방 입구 " + b.item.designID +
                       " 바깥에 스티치가 설 자리가 없다");
  }
  for (const auto &error : errors)
    Log::Write(LogLevel::Error, "LevelScenario", error);
  return errors.empty();
}

bool BabyDollApplication::StitchDoorOnPath(const ContentGameplayBinding &b) const {
  Matrix4x4 inverse;
  if (!b.item.transform.ToMatrix().GetAffineInverse(inverse))
    return false;
  const float grow = config.monsterRadius + 12;
  const Vector3 h = b.item.halfExtents;
  // Segment against the door box grown by his radius, in the door's own frame (xz).
  const auto crosses = [&](Vector3 p, Vector3 q) {
    p = inverse.TransformPoint(p);
    q = inverse.TransformPoint(q);
    float enter = 0, leave = 1;
    const float from[2]{p.x, p.z}, to[2]{q.x, q.z}, half[2]{h.x + grow, h.z + grow};
    for (int axis = 0; axis < 2; ++axis) {
      const float d = to[axis] - from[axis];
      if (std::abs(d) < 1e-4f) {
        if (std::abs(from[axis]) > half[axis])
          return false;
        continue;
      }
      float t0 = (-half[axis] - from[axis]) / d, t1 = (half[axis] - from[axis]) / d;
      if (t0 > t1)
        std::swap(t0, t1);
      enter = (std::max)(enter, t0);
      leave = (std::min)(leave, t1);
      if (enter > leave)
        return false;
    }
    return true;
  };
  const auto &path = brain->GetPath();
  Vector3 from = brain->GetPosition();
  std::size_t n = brain->GetPathIndex(), k = 0;
  for (; n < path.size() && k < 3; ++n, ++k) {
    if (crosses(from, path[n]))
      return true;
    from = path[n];
  }
  // A route that stops short of a goal behind the door (the player in a
  // no-entry toilet) still has the door between him and where he heads.
  return n == path.size() && crosses(from, brain->GetDestination());
}

std::vector<Vector3> ReachableScenarioPatrol(const GameplaySpace &space,
                                             const Vector3 &start,
                                             const std::vector<Vector3> &points,
                                             float radius) {
  auto floor = LayerNavigation::AgentFloor(space, start.y, radius);
  // A point placed in the editor beside a table, a glass case or a wall (closer
  // than his body radius) is still a patrol point: his walk ends at the free
  // spot next to it, as it does for any goal. Only a point with no route at
  // all is left out. Demanding an exact free end point dropped most of the
  // special exhibition's points (tables and cases stand all over it) and left
  // him a one-point route, or none, to stand on.
  const float reach = radius + floor.navigationCell;
  std::vector<Vector3> result;
  for (const auto &point : points) {
    // Another floor (stairs are a long detour, the other route covers it). The
    // agent's height follows the ground, so allow a step's difference, not 1 cm.
    if (std::abs(point.y - start.y) > 60)
      continue;
    const auto path = floor.FindPath(start, point, radius, 296);
    if (path.empty())
      continue;
    Vector3 gap = path.back() - point;
    gap.y = 0;
    if (gap.Length() <= reach)
      result.push_back(point);
  }
  return result;
}

bool BabyDollApplication::InitializeScenarioStitches() {
  if (genericContentMode)
    return true;
  // A floor map (one chapter) places one Stitch: the map's own "stitch" rig
  // plays both slots. Only the combined map needs the second basement rig.
  if (!scenarioStitches && !(MapHasChapter(1) && MapHasChapter(2))) {
    scenarioStitches = std::make_unique<ScenarioStitchActors>();
    const auto *spawn = levelScenario->Find(MapHasChapter(1) ? "monster.1" : "monster.2");
    scenarioStitches->actors[0] = {.root = monsterObject,
                                   .model = monsterVisual,
                                   .effectRoot = stitchVisualObject,
                                   .brain = brain,
                                   .animator = animator,
                                   .effect = stitchVisual,
                                   .start = spawn ? spawn->transform.position
                                                  : monsterObject->GetComponent<TransformComponent>()->GetWorldPosition()};
    scenarioStitches->actors[1] = scenarioStitches->actors[0];
  }
  if (!scenarioStitches) {
    auto *second = GameRig::Find(*world, "stitchBasement");
    // The visual part follows BuildMonster: "Stitch art" for an art prefab in
    // Characters.json, otherwise the older model part "ScissormanVisual".
    auto *model = GameRig::FindPart(second, stitchCharacter.artPath.empty()
                                                ? "ScissormanVisual"
                                                : "Stitch art");
    auto *effect = GameRig::FindPart(second, "Voxel Stitches visual");
    if (!second || !model || !GameRig::FindInSubtree<AnimationComponent>(model) ||
        !HasPlacedEffect(effect)) {
      Log::Write(
          LogLevel::Error, "LevelScenario",
          "지하 스티치 프리팹과 모든 외형 부품을 맵에 먼저 배치해야 한다");
      return false;
    }
    scenarioStitches = std::make_unique<ScenarioStitchActors>();
    auto &first = scenarioStitches->actors[0];
    first = {.root = monsterObject,
             .model = monsterVisual,
             .effectRoot = stitchVisualObject,
             .brain = brain,
             .animator = animator,
             .effect = stitchVisual,
             .start = levelScenario->Find("monster.1")->transform.position};
    const auto fitted =
        monsterVisual->GetComponent<TransformComponent>()->GetTransform();
    const auto count = world->GetGameObjects().size();
    if (!BuildMonster("stitchBasement"))
      return false;
    // Same visual transform as the first Stitch. With an art prefab it is the
    // identity either way; the older Scissorman fitting measures the posed
    // floor in world space, so a basement world Y must not enter its offset.
    monsterVisual->GetComponent<TransformComponent>()->SetTransform(fitted);
    bool attached = false;
    auto *visual = GameRig::Ensure<StitchVisualComponent>(*effect, attached);
    // BuildMonster may swap a placed visual of an older model for the
    // Characters.json model or art; only then may the object count change.
    const bool replacedModel = monsterVisual != model;
    model = monsterVisual;
    if (!visual->Initialize(boxModel) ||
        (!replacedModel && world->GetGameObjects().size() != count))
      return false;
    auto &basement = scenarioStitches->actors[1];
    basement = {
        .root = second,
        .model = model,
        .effectRoot = effect,
        .brain = brain,
        .animator = animator,
        .effect = visual,
        .start =
            second->GetComponent<TransformComponent>()->GetWorldPosition()};
  }
  for (auto &actor : scenarioStitches->actors) {
    actor.brain->SetGoalFilter(
        [this](const Vector3 &goal) { return StitchApproach(goal); });
    actor.brain->Reset(actor.start);
    actor.effect->Reset();
    actor.filtered = false;
    if (!actor.effect->ConfigureOpening(
            levelScenario->Tune("tentacleOpenStartDistance", 1500),
            levelScenario->Tune("tentacleOpenFullDistance", 650),
            levelScenario->Tune("tentacleOpenSpeed", .9f),
            levelScenario->Tune("tentacleCloseSpeed", .55f)))
      return false;
  }
  SelectScenarioStitch(1);
  return true;
}

void BabyDollApplication::SelectScenarioStitch(int chapter) {
  if (!scenarioStitches)
    return;
  const int next = chapter == 2 ? 1 : 0;
  auto &actor = scenarioStitches->actors[next];
  if (scenarioStitches->active == next && brain == actor.brain)
    return;
  for (int i = 0; i < 2; ++i) {
    if (scenarioStitches->actors[0].root == scenarioStitches->actors[1].root)
      break; // one Stitch on a floor map: always active
    scenarioStitches->actors[i].root->SetActive(i == next);
    if (i != next)
      scenarioStitches->actors[i]
          .root->GetComponent<TransformComponent>()
          ->SetScale({.00001f, .00001f, .00001f});
  }
  scenarioStitches->active = next;
  monsterObject = actor.root;
  monsterVisual = actor.model;
  stitchVisualObject = actor.effectRoot;
  brain = actor.brain;
  animator = actor.animator;
  stitchVisual = actor.effect;
  monsterStart = actor.start;
  previousMonsterPosition = brain->GetPosition();
  previousMonsterYaw = brain->GetYaw();
  monsterAnimationSpeed = 0;
  monsterLocomoting = false;
  stitchAnimationRole = {};
}

void BabyDollApplication::CloseStairShutter() {
  if (!levelScenario || genericContentMode)
    return;
  auto *shutter = ScenarioBinding("stairs.shutter");
  if (!shutter || !shutter->door)
    return;
  auto &state = levelScenario->shutters["stairs.shutter"];
  state.closed = true;
  state.broken = false;
  state.bash = 0;
  shutter->door->Restore({true, false, 0});
  if (shutter->obstacle < space.obstacles.size())
    space.obstacles[shutter->obstacle].enabled = true;
}

void BabyDollApplication::FilterScenarioPatrol() {
  if (!scenarioStitches || !levelScenario || levelScenario->scriptMonster)
    return;
  auto &actor = scenarioStitches->actors[scenarioStitches->active];
  const auto &current = brain->GetPatrolRoute(brain->GetPosition().y);
  const bool changed =
      !actor.filtered || !SameRoute(current, actor.appliedRoute);
  if (changed)
    actor.authoredRoute = current;
  std::uint64_t topology = 1469598103934665603ull;
  for (auto &b : contentScene->gameplay)
    if (b.door) {
      topology ^= std::uint64_t(b.door->state.unlockedOnce) |
                  (std::uint64_t(b.door->state.broken) << 1) |
                  (std::uint64_t(b.item.enabled) << 2) |
                  (std::uint64_t(b.door->state.locked) << 3);
      topology *= 1099511628211ull;
    }
  // Broken furniture and story barriers also change connectivity without a
  // keycard state change. Reconsider the original route when they change.
  for (const auto &obstacle : space.obstacles) {
    topology ^= std::uint64_t(obstacle.enabled);
    topology *= 1099511628211ull;
  }
  topology ^= std::bit_cast<std::uint32_t>(config.monsterRadius);
  topology ^= std::uint64_t(config.FloorAt(brain->GetPosition().y)) << 32;
  // After a fallback (below), check again once he has moved or a moment passed.
  const bool retry =
      actor.fallback &&
      ((brain->GetPosition() - actor.fallbackFrom).Length() > 100 ||
       levelScenario->time - actor.fallbackTime >= 1.0f);
  if (!changed && topology == actor.topology && !retry)
    return;
  // The same rule his patrol walk uses: a point is kept only if he can
  // really path to it (closed ordinary doors open on arrival; never-opened
  // card doors, closed story shutters, locked doors and no-entry rooms do not).
  const GameplaySpace patrol = StitchNavigation(StitchState::Patrol);
  actor.appliedRoute = ReachableScenarioPatrol(
      patrol, brain->GetPosition(), actor.authoredRoute, config.monsterRadius);
  // No point reachable from the spot he stands on right now (pressed against a
  // table he just smashed, a corner off the navigation grid). Replacing the
  // route with that spot froze him there until some door changed: in the
  // special exhibition he stood still for good. Keep the placed route (his
  // walk gives up on a point it cannot reach after a moment and moves on) and
  // filter again shortly.
  // QA 1F-08: one reachable point left (a keycard door shut behind him) is the
  // same trap: he walks there and waits on it for good. Keep the placed route.
  actor.fallback = (actor.appliedRoute.empty() && !actor.authoredRoute.empty()) ||
                   (actor.appliedRoute.size() == 1 && actor.authoredRoute.size() > 1);
  if (actor.fallback) {
    actor.appliedRoute = actor.authoredRoute;
    actor.fallbackFrom = brain->GetPosition();
    actor.fallbackTime = levelScenario->time;
  }
  if (actor.appliedRoute.empty())
    actor.appliedRoute.push_back(brain->GetPosition());
  // Rechecking connectivity must not restart an unchanged patrol at point 0.
  if (!SameRoute(current, actor.appliedRoute))
    brain->SetPatrolRoute(actor.appliedRoute, brain->GetPatrolWait());
  actor.topology = topology;
  actor.filtered = true;
}
