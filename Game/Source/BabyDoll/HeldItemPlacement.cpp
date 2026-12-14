#include "BabyDollApplication.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "GameObject.h"
#include "HandInventoryComponent.h"
#include "HideTableComponent.h"
#include "LureMotion.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "World.h"
#include <algorithm>
#include <cmath>

namespace {
struct ItemSize { float radius, halfHeight; };
ItemSize Size(const ContentItem &item) {
  return {(std::max)({8.f, std::abs(item.halfExtents.x*item.transform.scale.x),
                     std::abs(item.halfExtents.z*item.transform.scale.z)}),
          (std::max)(5.f, std::abs(item.halfExtents.y*item.transform.scale.y))};
}
}

std::optional<Vector3> BabyDollApplication::FindItemPlacement(
    const ContentGameplayBinding &held, Vector3 preferred,
    const ContentGameplayBinding *replacing, const HideTableComponent *table) const {
  const auto size = Size(held.item);
  const auto feet = player->GetPosition();
  const float height = (std::max)(40.f, size.halfHeight*2);
  Vector3 side;
  if (table) {
    const auto entries = table->EntryCandidates(space, config.playerRadius, config.playerHeight);
    side = entries[table->EntryDirection(feet)].position - table->center;
    side.y = 0;
    if (side.Length() < .01f) side = feet - table->center;
    side.y = 0;
    side = side.Normalized();
  }
  const auto occupied = [&](Vector3 position) {
    for (const auto &other : contentScene->gameplay) {
      if (&other == &held || &other == replacing || !other.item.enabled || other.destroyed ||
          (other.item.behavior != ContentBehavior::Lure && other.item.behavior != ContentBehavior::Key) ||
          (other.acquired && (inventory->Holds(other.item.keyID) || other.lureRemaining <= 0))) continue;
      const auto at = other.lureRemaining > 0 ? other.lurePosition + Vector3{0,20,0}
                                              : other.item.transform.position;
      const auto otherSize = Size(other.item);
      const float dx = at.x-position.x, dz = at.z-position.z;
      const float gap = size.radius+otherSize.radius+5;
      if (std::abs(at.y-position.y) < (std::max)(40.f,size.halfHeight+otherSize.halfHeight) &&
          dx*dx+dz*dz < gap*gap) return true;
    }
    return false;
  };
  // Exchange uses B's original support (including a shelf/table) when A fits.
  // B is excluded only for this atomic exchange; every other item still blocks.
  if (replacing) {
    const auto targetSize = Size(replacing->item);
    auto support = replacing->item.transform.position - Vector3{0,targetSize.halfHeight,0};
    bool supported = false;
    if (auto ground = space.GroundHeight(support, support.y))
      supported = std::abs(*ground-support.y) < 2;
    for (const auto &o : space.obstacles)
      if (o.enabled && o.passHeight <= 0 && std::abs(o.maximum.y-support.y)<2 &&
          support.x-size.radius >= o.minimum.x && support.x+size.radius <= o.maximum.x &&
          support.z-size.radius >= o.minimum.z && support.z+size.radius <= o.maximum.z)
        supported = true;
    const Vector3 center = support + Vector3{0,size.halfHeight,0};
    if (supported && space.IsFree(support+Vector3{0,.1f,0},size.radius,size.halfHeight*2) &&
        !occupied(center)) return center;
  }
  const auto valid = [&](Vector3 candidate) -> std::optional<Vector3> {
    auto ground = space.GroundHeight(candidate, feet.y);
    if (!ground) return {};
    candidate.y = *ground;
    // Require support beneath the footprint, not just the centre of a ledge.
    for (const auto offset : {Vector3{size.radius,0,0},Vector3{-size.radius,0,0},
                             Vector3{0,0,size.radius},Vector3{0,0,-size.radius}}) {
      auto edge = space.GroundHeight(candidate+offset,candidate.y);
      if (!edge || std::abs(*edge-candidate.y)>3) return {};
    }
    if (table) {
      if ((candidate-table->center).Dot(side) <= size.radius) return {};
      if (table->obstacleIndex < space.obstacles.size()) {
        const auto &o = space.obstacles[table->obstacleIndex];
        if (candidate.x > o.minimum.x-size.radius && candidate.x < o.maximum.x+size.radius &&
            candidate.z > o.minimum.z-size.radius && candidate.z < o.maximum.z+size.radius) return {};
      }
    }
    // Reachability only needs a body-sized sweep: the item is set down, not
    // pushed there. A wider item (battery, r 51) swept from the player's feet
    // beside a desk would hit the desk at once and never find a spot.
    if (!space.IsFree(candidate,size.radius,height) ||
        !space.CanTraverse(feet,candidate,(std::min)(size.radius,config.playerRadius),height)) return {};
    auto center = candidate+Vector3{0,20,0};
    if (occupied(center)) return {};
    return center;
  };
  if (auto p = valid(preferred)) return p;
  const auto direction = (table ? side : preferred-feet).Normalized();
  const float angle = std::atan2(direction.x,direction.z);
  const float spacing = size.radius*2+8;
  for (int ring=1; ring<=4; ++ring)
    for (int step=0; step<16; ++step) {
      float a = angle + step*6.283185307f/16;
      if (auto p = valid(preferred+Vector3{std::sin(a),0,std::cos(a)}*(spacing*ring))) return p;
    }
  if (auto p = valid(feet)) return p;
  return {};
}

bool BabyDollApplication::PlaceHeldItem(Vector3 position, bool activate) {
  if (!contentScene) return false;
  for (auto &b : contentScene->gameplay) {
    if (!b.acquired || !inventory->Holds(b.item.keyID) || b.destroyed) continue;
    auto *root = world->FindGameObject(b.root);
    if (!root || !root->SetParent(nullptr)) return false;
    const bool lure = b.item.behavior == ContentBehavior::Lure;
    const auto tuning = ResolveLure(b.item);
    b.item.transform.position = position;
    b.lurePosition = position-Vector3{0,20,0};
    b.lureDirection = PrototypeMath::Direction(orbit->GetYaw());
    b.lureRemaining = lure && activate ? tuning.ActiveSeconds() : 0;
    b.lurePlaced = lure;
    b.acquired = b.lureRemaining > 0;
    if (lure) {
      b.item.mechanismSeconds = tuning.soundEnd;
      b.item.mechanismRadius = tuning.radius;
      if (b.item.role != "radio")
        b.item.transform.rotation = Quaternion::CreateFromEulerAngles({0,orbit->GetYaw(),0});
    }
    inventory->Consume();
    root->GetComponent<TransformComponent>()->SetTransform(b.item.transform);
    if (levelScenario) {
      std::erase_if(levelScenario->lures,[&](const auto &l) { return l.id == b.item.designID; });
      if (lure && activate && b.lureRemaining > 0) {
        levelScenario->lures.push_back({b.item.designID,0,0,0,b.item.role=="radio"});
        ScenarioEvent("signal",b.item.role=="radio"?"radio":"doll");
        if (levelScenario->chapter==1) ScenarioEvent("signal","lure1");
      }
    }
    StepContentGameplay(0);
    return true;
  }
  return false;
}

bool BabyDollApplication::DropScenarioItem(bool activate, const HideTableComponent *table) {
  if (!contentScene) return false;
  for (const auto &b : contentScene->gameplay) {
    if (!b.acquired || !inventory->Holds(b.item.keyID)) continue;
    Vector3 preferred = player->GetPosition()+PrototypeMath::Direction(orbit->GetYaw())*config.playerRadius;
    if (table) {
      const auto candidates = table->EntryCandidates(space,config.playerRadius,config.playerHeight);
      preferred = candidates[table->EntryDirection(player->GetPosition())].position;
    }
    if (auto spot = FindItemPlacement(b,preferred,nullptr,table)) return PlaceHeldItem(*spot,activate);
    // Hiding never fails for lack of floor space: the item is left where the
    // player stood, as the duck and radio are, even if it brushes the desk.
    if (table)
      if (const auto ground = space.GroundHeight(player->GetPosition(), player->GetPosition().y))
        return PlaceHeldItem({player->GetPosition().x, *ground + 20, player->GetPosition().z}, activate);
    toast = "아이템을 내려놓을 공간이 없다"; toastTime = 2;
    return false;
  }
  return false;
}

bool BabyDollApplication::HeldItemOnHead() const {
  if (!contentScene || !inventory || inventory->Get(1) <= 0)
    return false;
  for (const auto &binding : contentScene->gameplay)
    if (binding.acquired && CarriedOnHead(binding.item) &&
        inventory->Holds(binding.item.keyID))
      return true;
  return false;
}

bool BabyDollApplication::SwapHeldItem(ContentGameplayBinding &target) {
  if (target.acquired || target.destroyed || target.lureRemaining>0 || target.item.keyID<=0) return false;
  for (const auto &held : contentScene->gameplay) {
    if (&held==&target || !held.acquired || !inventory->Holds(held.item.keyID)) continue;
    if (held.item.keyID==target.item.keyID) return false;
    auto spot = FindItemPlacement(held,target.item.transform.position-Vector3{0,20,0},&target);
    if (!spot) return false;
    if (!PlaceHeldItem(*spot,false)) return false;
    return inventory->Take(target.item.keyID,1);
  }
  return false;
}
