#pragma once

#include "ContentScene.h"
#include "GameRig.h"
#include "Component/BoxColliderComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include <memory>
#include <set>
#include <unordered_map>

// Enter-trigger detection. The sensor is attached to the placed trigger object
// itself (its Transform and halfExtents are the volume) and the player probe is
// the placed root actor with GameRig role "triggerProbe", moved to the player
// origin every frame, so Play creates no objects. It stays a root object: a
// sensor body follows its own Transform reliably, not a moving parent's.
// Without placed objects (unit tests) it falls back to its own bodies.
// Callbacks retain no application, document or component pointers; resetting a
// session expires their state before removing the sensors.
class ScenarioOverlapTriggers {
  struct State {
    ObjectID player;
    std::set<std::string> touching;
  };
  struct Sensor {
    ObjectID object;
    BoxColliderComponent *box = nullptr;
    bool ownsObject = false;
  };
  World &world;
  std::shared_ptr<State> state = std::make_shared<State>();
  std::vector<Sensor> sensors;

  static std::unique_ptr<BoxColliderComponent> MakeSensor(CollisionChannel channel,
                                                         CollisionChannel other) {
    auto box = std::make_unique<BoxColliderComponent>();
    box->SetCollisionPreset("NoCollision");
    box->SetCollisionChannel(channel);
    // Ignore custom game channels too: these bodies only detect each other.
    for (std::size_t i = 0; i < MaxCollisionChannelCount; ++i) {
      const auto c = static_cast<CollisionChannel>(i);
      if (CollisionProfile::Get().IsChannelDefined(c))
        box->SetResponseToChannel(c, c == other ? CollisionResponse::Overlap
                                             : CollisionResponse::Ignore);
    }
    return box;
  }
  bool Attach(GameObject &host, std::unique_ptr<BoxColliderComponent> box, bool owns) {
    if (host.GetComponent<BoxColliderComponent>())
      return false; // one collider per object: a placed trigger must not carry its own
    auto *added = static_cast<BoxColliderComponent *>(host.AddComponent(std::move(box)));
    sensors.push_back({host.GetObjectID(), added, owns});
    return added != nullptr;
  }

public:
  explicit ScenarioOverlapTriggers(World &value) : world(value) {}
  ~ScenarioOverlapTriggers() {
    state.reset();
    for (const auto &s : sensors)
      if (auto *object = world.FindGameObject(s.object)) {
        if (s.box) {
          s.box->UnregisterStaticBody();
          if (!s.ownsObject)
            object->RemoveComponent(s.box);
        }
        if (s.ownsObject)
          world.DestroyGameObject(object);
      }
  }
  bool Initialize(const ContentDocument &document, const Vector3 &position,
                  const std::unordered_map<std::string, ObjectID> *placed = nullptr) {
    bool ownsProbe = false;
    GameObject *probe = placed ? GameRig::Find(world, "triggerProbe") : nullptr;
    if (!probe) {
      probe = world.CreateGameObject("Scenario player overlap probe", {});
      ownsProbe = true;
    }
    if (!probe)
      return false;
    state->player = probe->GetObjectID();
    auto box = MakeSensor(CollisionChannel::Pawn, CollisionChannel::WorldDynamic);
    // Preserve the existing player-origin boundary rather than expanding every
    // authored region by the movement capsule. Jolt needs a nonzero shape.
    if (!box->SetLocalHalfExtents({.05f, .05f, .05f}) || !Attach(*probe, std::move(box), ownsProbe))
      return false;
    MovePlayer(position);
    for (const auto &item : document.items) {
      if (item.triggerEvent != "enter")
        continue;
      GameObject *host = nullptr;
      bool owns = false;
      if (placed)
        if (const auto found = placed->find(item.id); found != placed->end())
          host = world.FindGameObject(found->second);
      if (!host) {
        host = world.CreateGameObject("Scenario overlap: " + item.designID, {});
        if (!host)
          return false;
        host->GetComponent<TransformComponent>()->SetTransform(item.transform);
        owns = true;
      }
      auto sensor = MakeSensor(CollisionChannel::WorldDynamic, CollisionChannel::Pawn);
      if (!sensor->SetLocalHalfExtents(item.halfExtents))
        return false;
      const std::weak_ptr<State> weak = state;
      sensor->BindBeginOverlap([weak, id = item.designID](const OverlapInfo &info) {
        if (auto s = weak.lock(); s && info.otherGameObject.GetObjectID() == s->player)
          s->touching.insert(id);
      });
      sensor->BindEndOverlap([weak, id = item.designID](const OverlapInfo &info) {
        if (auto s = weak.lock(); s && info.otherGameObject.GetObjectID() == s->player)
          s->touching.erase(id);
      });
      if (!Attach(*host, std::move(sensor), owns))
        return false;
    }
    return true;
  }
  // Places the probe at a world position (the player origin), every frame.
  void MovePlayer(const Vector3 &position) {
    if (auto *probe = world.FindGameObject(state->player))
      probe->GetComponent<TransformComponent>()->SetPosition(position);
  }
  bool Contains(const std::string &id) const { return state->touching.contains(id); }
  ObjectID PlayerProbe() const { return state->player; }
};
