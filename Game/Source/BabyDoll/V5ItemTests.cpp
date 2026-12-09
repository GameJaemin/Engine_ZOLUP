#include "V5ItemTests.h"
#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "GameObject.h"
#include "GameRig.h"
#include "HandInventoryComponent.h"
#include "InteractionOverlaps.h"
#include "PlayerMoveComponent.h"
#include "PoseAnimatorComponent.h"
#include "World.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <stdexcept>
namespace {
void Require(bool ok, const char *text) {
  if (!ok)
    throw std::runtime_error(text);
  std::printf("[PASS] %s\n", text);
}
struct Restore {
  std::function<void()> run;
  ~Restore() { run(); }
};
} // namespace
void V5ItemTests::Rules() {
  TraversalComponent traversal;
  TraversalLink link;
  link.kind = TraversalKind::Crawl;
  link.start = {0, 0, 0};
  link.end = {0, 0, 500};
  link.authoredFixedCamera = true;
  link.cameraPosition = {300, 200, -100};
  link.cameraTarget = {0, 50, 200};
  link.cameraFov = 73;
  traversal.links = {link};
  TraversalNetState state;
  state.active = 0;
  traversal.ApplyNetwork(state);
  auto a = traversal.GetCameraShot({0, 0, 0}),
       b = traversal.GetCameraShot({0, 0, 400});
  Require(a && b && (a->position - b->position).Length() < .001f &&
              (a->target - b->target).Length() < .001f && a->fov == 73,
          "authored passage camera stays fixed while player traverses");
  state.reverse = true;
  traversal.ApplyNetwork(state);
  auto reverse = traversal.GetCameraShot({0, 0, 500});
  Require(reverse && (reverse->position - link.cameraPosition).Length() < .001f,
          "authored passage camera keeps its placement in either direction");
  ContentDocument document;
  ContentItem item;
  item.id = "camera.test";
  item.name = "카메라 검사";
  item.behavior = ContentBehavior::Passage;
  item.passageFixedCamera = true;
  item.passageFixedPosition = item.passageFixedTarget;
  document.items = {item};
  std::string error;
  Require(!ValidateContentDocument(document, error),
          "zero-length fixed camera direction is rejected");
}
void V5ItemTests::Check(BabyDollApplication &a) {
  const auto originalBindings = a.contentScene->gameplay;
  const auto gameplay = a.CaptureContentGameplay();
  const auto scenario = *a.levelScenario;
  const auto space = a.space;
  const auto tables = a.tables;
  const auto links = a.traversal->links;
  const auto net = a.traversal->CaptureNetwork();
  const auto inventory = a.inventory->Capture();
  const auto position = a.player->GetPosition();
  const auto mode = a.player->GetMode();
  const bool paused = a.paused, inspect = a.inspect, gate = a.doorEnabled;
  const auto latch = a.interactionLatch;
  const float action = a.playerActionRemaining,
              lock = a.playerActionLockRemaining;
  const auto kind = a.playerActionKind;
  const auto role = a.playerAnimationRole;
  const float time = a.gameTime;
  auto sensors = std::move(a.interactionOverlaps);
  struct Pose {
    ObjectID object, parent;
    Transform transform;
  };
  std::vector<Pose> poses;
  for (const auto &o : a.world->GetGameObjects())
    poses.push_back(
        {o->GetObjectID(),
         o->GetParent() ? o->GetParent()->GetObjectID() : ObjectID{},
         o->GetComponent<TransformComponent>()->GetTransform()});
  const size_t actors = poses.size();
  Restore restore{[&] {
    a.contentScene->gameplay = originalBindings;
    *a.levelScenario = scenario;
    a.space = space;
    a.tables = tables;
    a.traversal->links = links;
    a.traversal->ApplyNetwork(net);
    a.inventory->Restore(inventory);
    a.player->Teleport(position);
    a.player->SetMode(mode);
    a.paused = paused;
    a.inspect = inspect;
    a.doorEnabled = gate;
    a.interactionLatch = latch;
    a.playerActionRemaining = action;
    a.playerActionLockRemaining = lock;
    a.playerActionKind = kind;
    a.playerAnimationRole = role;
    a.gameTime = time;
    a.interactionOverlaps = std::move(sensors);
    a.RestoreContentGameplay(gameplay);
    a.RefreshScenarioVisuals();
    for (const auto &p : poses)
      if (auto *o = a.world->FindGameObject(p.object)) {
        o->SetParent(a.world->FindGameObject(p.parent));
        o->GetComponent<TransformComponent>()->SetTransform(p.transform);
      }
  }};
  const auto radio =
      std::find_if(originalBindings.begin(), originalBindings.end(),
                   [](const auto &b) { return b.item.role == "radio"; });
  Require(radio != originalBindings.end(),
          "placed radio exists for v5 item test");
  a.contentScene->gameplay = {*radio};
  auto &b = a.contentScene->gameplay.front();
  b.acquired = false;
  b.destroyed = false;
  b.lureRemaining = 0;
  a.tables.clear();
  a.traversal->Reset();
  a.traversal->links.clear();
  a.space = {};
  a.doorEnabled = false;
  a.paused = a.inspect = false;
  a.inventory->Restore({});
  a.playerActionLockRemaining = 0;
  a.interactionLatch = {};
  a.player->SetMode(PlayerMode::Moving);
  a.player->Teleport(b.item.transform.position);
  a.levelScenario->cut = 0;
  a.levelScenario->runs.clear();
  auto *camera = a.camera->GetGameObject()->GetComponent<TransformComponent>();
  camera->SetPosition(a.player->GetPosition() + Vector3{0, 100, -200});
  camera->SetRotation({0, 0, 0});
  a.UseHand(1);
  Require(a.inventory->Holds(b.item.keyID) && a.playerActionKind == "pickup" &&
              a.playerActionLockRemaining > 1.19f,
          "pickup uses its 1.2-second action and input lock");
  a.UseHand(1);
  Require(a.inventory->Holds(b.item.keyID),
          "repeated use cannot drop the item during pickup");
  a.PresentPlayerCharacter(.1f, 0);
  Require(a.playerAnimationRole == "pickup",
          "existing Pickup clip is actually selected");
  TraversalLink crawl;
  crawl.kind = TraversalKind::Crawl;
  crawl.start = a.player->GetPosition();
  crawl.end = crawl.start + Vector3{0, 0, 300};
  a.traversal->links = {crawl};
  TraversalNetState moving;
  moving.active = 0;
  a.traversal->ApplyNetwork(moving);
  a.PresentPlayerCharacter(.1f, 0);
  a.StepContentGameplay(0);
  Vector3 head;
  Require(a.playerAnimator->TryGetNodeWorldPosition(
              a.playerCharacter.headAnchorNode, head) &&
              (a.GetPlayerHandAnchor(1)
                   ->GetComponent<TransformComponent>()
                   ->GetWorldPosition() -
               head)
                      .Length() < .1f,
          "carried item follows the existing head socket while crawling");
  a.traversal->Reset();
  a.PresentPlayerCharacter(.1f, 0);
  a.StepContentGameplay(0);
  auto *root = a.world->FindGameObject(b.root);
  Require(root != nullptr, "held radio root survives");
  const auto pose =
      root->GetComponent<TransformComponent>()->GetWorldTransform();
  const auto rotation = Matrix4x4::CreateFromQuaternion(pose.rotation);
  Vector3 forward{rotation.m[2][0], 0, rotation.m[2][2]},
      toward = camera->GetWorldPosition() - pose.position;
  toward.y = 0;
  Require(forward.Dot(toward) > forward.Length() * toward.Length() * .95f,
          "held radio front faces the camera");
  auto *lamp = GameRig::FindPart(root, "LureLight");
  Require(lamp && lamp->GetComponent<SpotLightComponent>()->IsEnabled(),
          "preplaced radio light turns on while carried");
  a.playerActionLockRemaining = 0;
  a.levelScenario->tuning["radioDuration"] = 4;
  Require(a.DropScenarioItem() && std::abs(b.lureRemaining - 7.2f) < .01f &&
              a.config.lureDuration == 10,
          "radio duration remains independent of doll duration");
  Require((b.lurePosition - a.player->GetPosition()).Length() <
              a.config.playerRadius + 1,
          "item is placed at the player's feet");
  const auto table = std::find_if(
      originalBindings.begin(), originalBindings.end(), [](const auto &x) {
        return x.table >= 0 && x.item.transform.position.y > -100;
      });
  Require(table != originalBindings.end(),
          "placed table exists for debris test");
  a.contentScene->gameplay = {*table};
  a.tables = tables;
  a.space = space;
  a.ScenarioBreak(table->item.designID);
  a.StepContentGameplay(0);
  a.RefreshScenarioVisuals();
  auto *debris = a.world->FindGameObject(table->root);
  Require(debris &&
              debris->GetComponent<TransformComponent>()->GetWorldPosition().y >
                  table->item.transform.position.y - 1000,
          "broken table debris stays in the level");
  Require(table->obstacle < a.space.obstacles.size() &&
              !a.space.obstacles[table->obstacle].enabled,
          "table debris no longer blocks movement");
  bool meshVisible = false;
  std::vector<GameObject *> nodes{debris};
  for (size_t i = 0; i < nodes.size(); ++i) {
    for (auto *c : nodes[i]->GetChildren())
      nodes.push_back(c);
    if (auto *mesh = nodes[i]->GetComponent<StaticMeshComponent>();
        mesh && mesh->GetStaticMesh())
      meshVisible = true;
  }
  Require(meshVisible, "broken table retains visible placeholder debris");
  Require(a.world->GetGameObjects().size() == actors,
          "v5 item presentation never spawns gameplay actors");
}
