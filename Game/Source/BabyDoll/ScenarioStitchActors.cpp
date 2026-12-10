#include "ScenarioStitchActors.h"
#include "BabyDollApplication.h"
#include "Component/AnimationComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "Core/Log.h"
#include "GameRig.h"
#include "GameplaySpace.h"
#include "LayerNavigation.h"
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
} // namespace

std::vector<Vector3> ReachableScenarioPatrol(const GameplaySpace &space,
                                             const Vector3 &start,
                                             const std::vector<Vector3> &points,
                                             float radius) {
  auto floor = LayerNavigation::AgentFloor(space, start.y, radius);
  std::vector<Vector3> result;
  for (const auto &point : points) {
    if (std::abs(point.y - start.y) > 1 || !floor.IsFree(point, radius, 296))
      continue;
    const auto path = floor.FindPath(start, point, radius, 296);
    if (!path.empty() && (path.back() - point).Length() < .01f)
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
    auto *model = GameRig::FindPart(second, "ScissormanVisual");
    auto *effect = GameRig::FindPart(second, "Voxel Stitches visual");
    if (!second || !model || !model->GetComponent<AnimationComponent>() ||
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
    // Same model, same local fitting: a basement world Y must not enter the
    // skin offset.
    monsterVisual->GetComponent<TransformComponent>()->SetTransform(fitted);
    bool attached = false;
    auto *visual = GameRig::Ensure<StitchVisualComponent>(*effect, attached);
    if (!visual->Initialize(boxModel) ||
        world->GetGameObjects().size() != count)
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
                  (std::uint64_t(b.item.enabled) << 2);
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
  if (!changed && topology == actor.topology)
    return;
  GameplaySpace patrol = space;
  for (const auto &b : contentScene->gameplay)
    if (b.door && b.obstacle < patrol.obstacles.size()) {
      // Closed ordinary doors can be opened on patrol. Never-opened card doors,
      // authored no-entry doors and closed story shutters remain barriers.
      const bool shutter = b.item.role == "shutter" &&
                           levelScenario->shutters[b.item.designID].closed;
      const bool card = b.door->kind == DoorKind::Keycard &&
                        !b.door->state.unlockedOnce && !b.door->state.broken;
      patrol.obstacles[b.obstacle].enabled =
          b.item.enabled && (card || shutter || b.item.monsterCannotOpen);
    }
  actor.appliedRoute = ReachableScenarioPatrol(
      patrol, brain->GetPosition(), actor.authoredRoute, config.monsterRadius);
  if (actor.appliedRoute.empty())
    actor.appliedRoute.push_back(brain->GetPosition());
  // Rechecking connectivity must not restart an unchanged patrol at point 0.
  if (!SameRoute(current, actor.appliedRoute))
    brain->SetPatrolRoute(actor.appliedRoute, brain->GetPatrolWait());
  actor.topology = topology;
  actor.filtered = true;
}
