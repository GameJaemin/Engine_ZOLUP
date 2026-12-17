#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "GameObject.h"
#include "HandInventoryComponent.h"
#include "InteractionAssist.h"
#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include "LevelScenarioInteraction.h"
#include "PlayerMoveComponent.h"
#include "TraversalComponent.h"

BabyDollApplication::InteractionTarget
BabyDollApplication::SelectInteraction(float previewRange) const {
  InteractionTarget selected;
  if (player->GetMode() != PlayerMode::Moving) {
    return selected;
  }
  if (interactionOverlaps)
    interactionOverlaps->Synchronize(player->GetPosition());
  // A held item yields to the selected pickup/device as well as doors,
  // hiding places and passages. With no target, use places it on the floor.
  const Matrix4x4 matrix = camera->GetGameObject()
                               ->GetComponent<TransformComponent>()
                               ->GetWorldMatrix();
  const Vector3 eye = matrix.TransformPoint({});
  Vector3 direction = matrix.TransformPoint({0, 0, 1}) - eye;
  direction = direction / (std::max)(direction.Length(), .001f);
  float best = -10;
  bool crawlAvailable = false;
  const auto consider = [&](InteractionKind kind, int index, Vector3 point,
                            float range,
                            std::optional<std::size_t> ownObstacle = {}) {
    if (levelScenario) {
      const ContentGameplayBinding *placed = nullptr;
      for (const auto &b : contentScene->gameplay)
        if ((kind == InteractionKind::Authored &&
             &b == &contentScene->gameplay[index]) ||
            (kind == InteractionKind::Table && b.table == index) ||
            (kind == InteractionKind::Traversal && b.traversal == index)) {
          placed = &b;
          break;
        }
      // Reach/aim points can be clamped to a large object's nearest surface.
      // Which side of a crawl opening it occupies is decided by its actual
      // body, never by that clamped point or its generous interaction box.
      const Vector3 objectPoint =
          placed ? placed->item.transform.ToMatrix().TransformPoint(
                       placed->item.collisionOffset)
                 : point;
      if (kind != InteractionKind::Traversal &&
          traversal->SeparatesInteraction(player->GetPosition(), objectPoint,
                                          config.playerHeight))
        return;
      bool inBox =
          placed && (interactionOverlaps
                         ? interactionOverlaps->Contains(placed->item.id)
                         : InteractionVolumes::Contains(placed->item,
                                                        player->GetPosition()));
      // A table is offered only where pressing hides (Interact checks the same
      // CanEnter). Inside its box but with the way to its centre blocked, e.g.
      // round a neighbouring object, it shows as a preview dot instead of a key
      // that does nothing.
      if (inBox && kind == InteractionKind::Table &&
          !tables[index]->CanEnter(player->GetPosition(), space,
                                   config.playerRadius, config.playerHeight))
        inBox = false;
      if (!inBox && previewRange <= 0)
        return;
      if (inBox && previewRange > 0)
        return;
      range = (std::max)(range, previewRange);
      const auto score = InteractionAssist::Score(
          space, player->GetPosition(), direction, point, range,
          levelScenario->Tune("interactionFacingAngle", 45.f), ownObstacle, eye,
          config.playerHeight, inBox);
      const auto ray = point - eye;
      const float cameraAim =
          ray.Length() > .01f ? direction.Dot(ray / ray.Length()) : 1.f;
      const bool floorPickup =
          placed && kind == InteractionKind::Authored &&
          (placed->item.behavior == ContentBehavior::Lure ||
           placed->item.behavior == ContentBehavior::Key) &&
          objectPoint.y <= player->GetPosition().y + 50.f;
      const bool atFeet =
          PrototypeMath::Distance(objectPoint, player->GetPosition()) <=
          config.playerRadius * 2;
      // A retracted third-person camera cannot put the crosshair exactly on
      // the player's feet. Deep downward intent still permits a visible item
      // there.
      const bool aimedDown = direction.y < -.5f &&
                             (cameraAim > .975f || (atFeet && cameraAim > .8f));
      // Looking along a usable passage chooses it even if bait/radio lies
      // beneath the mouth. Deliberately looking down still lets it be picked
      // up.
      if (crawlAvailable && floorPickup && !aimedDown)
        return;
      const bool underfoot =
          kind == InteractionKind::Traversal &&
          PrototypeMath::Distance(point, player->GetPosition() +
                                             Vector3{0, 60, 0}) < 35;
      float priority = 0;
      if (kind == InteractionKind::Authored && levelScenario->chapter == 2 &&
          ScenarioInteraction::Evaluate(
              *levelScenario, contentScene->gameplay[index].item,
              ScenarioCondition(
                  contentScene->gameplay[index].item.activationCondition)) ==
              ScenarioInteraction::Status::Ready)
        priority = .06f;
      if (crawlAvailable && floorPickup && aimedDown)
        priority += .35f;
      // Facing inside the zone decides; crosshair aim only breaks near ties.
      const float sticky = previewRange <= 0 && interactionLatch.kind == kind &&
                                   interactionLatch.index == index
                               ? .04f
                               : 0;
      const float rank = score
                             ? *score + .15f * cameraAim -
                                   (underfoot ? .06f : 0.f) + priority + sticky
                             : -2.f;
      if (score && rank > best) {
        best = rank;
        selected = {kind, index};
      }
      return;
    }
    if (std::abs(point.y - player->GetPosition().y) > 200 ||
        PrototypeMath::Distance(point, player->GetPosition()) > range) {
      return;
    }
    const Vector3 ray = point - eye;
    const float distance = ray.Length();
    if (distance < .01f) {
      return;
    }
    const float score = direction.Dot(ray / distance);
    if (score < .85f || score <= best) {
      return;
    }
    // Target surface is allowed; intervening geometry is not.
    if (space.CameraDistance(eye, ray / distance, distance, 0) <
        distance - 100) {
      return;
    }
    best = score;
    selected = {kind, index};
  };
  for (std::size_t i = 0; i < tables.size(); ++i) {
    if (deletedTables[i] || tables[i]->IsBroken()) {
      continue;
    }
    const auto *table = tables[i];
    if (levelScenario && !table->AllowsEntryFrom(player->GetPosition()))
      continue;
    consider(InteractionKind::Table, static_cast<int>(i),
             levelScenario && table->authored && table->entrySideOnly
                 ? table->interactionPosition + Vector3{0, 60, 0}
                 : table->center + Vector3{0, 80, 0},
             levelScenario && table->authored ? table->interactionRadius : 300,
             table->obstacleIndex);
  }
  for (std::size_t i = 0; i < traversal->links.size(); ++i) {
    const TraversalLink &link = traversal->links[i];
    if (link.kind != TraversalKind::Crawl) {
      continue;
    }
    if (levelScenario &&
        !traversal->CanBegin(static_cast<int>(i), *player, config, &space))
      continue;
    if (levelScenario) {
      const ContentItem *placement = nullptr;
      for (const auto &b : contentScene->gameplay)
        if (b.traversal == static_cast<int>(i)) {
          placement = &b.item;
          break;
        }
      if (previewRange > 0) {
        const auto target =
            PrototypeMath::Distance(player->GetPosition(), link.start) <
                    PrototypeMath::Distance(player->GetPosition(), link.end)
                ? link.start
                : link.end;
        consider(InteractionKind::Traversal, static_cast<int>(i),
                 target + Vector3{0, 60, 0}, previewRange);
        continue;
      }
      // The passage's trigger box (engine box sensor, editable on the placed
      // prefab) is the only reach test. Inside it, the view must point the
      // way the player would crawl: from the mouth on their side toward the
      // other one. No sight ray: the cabinet itself hides its opening.
      if (!placement)
        continue;
      const bool inBox =
          interactionOverlaps
              ? interactionOverlaps->Contains(placement->id)
              : InteractionVolumes::Contains(*placement, player->GetPosition());
      if (!inBox)
        continue;
      const auto facing = traversal->CrawlEntryFacing(
          static_cast<int>(i), player->GetPosition(), direction,
          levelScenario->Tune("crawlZoneAngle", 55.f));
      if (!facing) {
        continue;
      }
      crawlAvailable = true;
      // Same scale as a facing item (score + .15 aim): what the view points at
      // more directly wins, e.g. a hiding cabinet right beside the opening.
      const float mouthDistance =
          (std::min)((player->GetPosition() - link.start).Length(),
                     (player->GetPosition() - link.end).Length());
      const float rank =
          1.17f * *facing - .15f * mouthDistance / (std::max)(link.width, 1.f);
      const float sticky =
          previewRange <= 0 &&
                  interactionLatch.kind == InteractionKind::Traversal &&
                  interactionLatch.index == static_cast<int>(i)
              ? .04f
              : 0;
      if (rank + sticky > best) {
        best = rank + sticky;
        selected = {InteractionKind::Traversal, static_cast<int>(i)};
      }
      continue;
    }
    const Vector3 target =
        PrototypeMath::Distance(player->GetPosition(), link.start) <
                PrototypeMath::Distance(player->GetPosition(), link.end)
            ? link.start
            : link.end;
    consider(InteractionKind::Traversal, static_cast<int>(i),
             target + Vector3{0, 60, 0}, link.width);
  }
  // Low passages remain usable while carrying bait, including when viewed
  // from directly above. Elsewhere a downward view deliberately places it.
  // Other pickups can be exchanged while carrying an item; devices stay usable.
  for (std::size_t i = 0; i < contentScene->gameplay.size(); ++i) {
    if (!contentScene->gameplay[i].item.enabled)
      continue;
    const ContentGameplayBinding &binding = contentScene->gameplay[i];
    if (binding.acquired || binding.destroyed) {
      continue;
    }
    if (binding.item.behavior != ContentBehavior::Key &&
        binding.item.behavior != ContentBehavior::Lure &&
        binding.item.behavior != ContentBehavior::Door &&
        binding.item.behavior != ContentBehavior::EvacuationMap &&
        binding.item.behavior != ContentBehavior::Mechanism) {
      continue;
    }
    if (ContentInteractionDelegated(*contentScene, binding)) {
      continue;
    } // e.g. a card-reader door: only the reader
    // The staff room door works only through its inner card reader from inside.
    if (levelScenario && binding.item.role == "staffDoor")
      if (const ContentItem *room = levelScenario->Find("staff.room");
          room && ScenarioContains(*room, player->GetPosition())) {
        continue;
      }
    consider(InteractionKind::Authored, static_cast<int>(i),
             ContentInteractionPoint(binding, player->GetPosition()),
             binding.item.interactionRadius, binding.obstacle);
  }
  if (doorEnabled) {
    consider(InteractionKind::Gate, 3,
             layout.ClosestDoorPoint(player->GetPosition()) +
                 Vector3{0, 120, 0},
             layout.interactionDistance);
  }
  if (previewRange <= 0)
    interactionLatch = selected;
  return selected;
}
