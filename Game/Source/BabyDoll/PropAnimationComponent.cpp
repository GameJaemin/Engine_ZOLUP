#include "PropAnimationComponent.h"

#include "AssetManager.h"
#include "GameObject.h"
#include "GameRig.h"
#include "World.h"
#include "Animation/AnimationClip.h"
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

namespace {
int PlayUnder(GameObject &node, const std::string &name, bool loop) {
  int started = 0;
  if (auto *animation = node.GetComponent<AnimationComponent>()) {
    if (const auto &model = animation->GetModel()) {
      std::shared_ptr<const AnimationClip> chosen;
      for (const auto &candidate : model->animations)
        if (candidate && (name.empty() || candidate->GetName() == name)) {
          chosen = candidate;
          break;
        }
      if (chosen && animation->Play(chosen, loop))
        ++started;
    }
  }
  for (auto *child : node.GetChildren())
    if (!child->IsPendingDestroy())
      started += PlayUnder(*child, name, loop);
  return started;
}

std::shared_ptr<const AnimationClip> FindClip(const AnimationComponent &animation, const std::string &name) {
  if (const auto &model = animation.GetModel())
    for (const auto &candidate : model->animations)
      if (candidate && (name.empty() || candidate->GetName() == name))
        return candidate;
  return nullptr;
}

// Longest duration of clip name among the models below node (0: none).
float ClipLengthUnder(GameObject &node, const std::string &name) {
  float length = 0.0f;
  if (const auto *animation = node.GetComponent<AnimationComponent>())
    if (const auto chosen = FindClip(*animation, name))
      length = chosen->duration;
  for (auto *child : node.GetChildren())
    if (!child->IsPendingDestroy())
      length = (std::max)(length, ClipLengthUnder(*child, name));
  return length;
}

// Holds every model below node at clipTime of clip name (the closing door plays its open clip backwards).
void SampleUnder(GameObject &node, const std::string &name, float clipTime) {
  if (auto *animation = node.GetComponent<AnimationComponent>())
    if (const auto chosen = FindClip(*animation, name))
      animation->SampleClip(chosen, clipTime);
  for (auto *child : node.GetChildren())
    if (!child->IsPendingDestroy())
      SampleUnder(*child, name, clipTime);
}

// Stops every clip below node and puts its nodes back to the model's rest pose.
void RewindUnder(GameObject &node) {
  if (auto *animation = node.GetComponent<AnimationComponent>()) {
    animation->Play(nullptr, false);
    animation->SetPose(animation->GetRestPose());
  }
  for (auto *child : node.GetChildren())
    if (!child->IsPendingDestroy())
      RewindUnder(*child);
}

// Shows or hides the children (the model) while this object keeps running.
void ShowChildren(GameObject &owner, bool on) {
  for (auto *child : owner.GetChildren())
    if (!child->IsPendingDestroy())
      child->SetActive(on);
}

// Where the player is: the placed/created player rig, else the camera the world renders from.
std::optional<Vector3> PlayerPosition(World &world) {
  if (auto *player = GameRig::Find(world, "player"))
    return player->GetComponent<TransformComponent>()->GetWorldPosition();
  if (auto *camera = world.GetActiveCamera())
    if (auto *owner = camera->GetGameObject())
      return owner->GetComponent<TransformComponent>()->GetWorldPosition();
  return std::nullopt;
}
} // namespace

int PropAnimationComponent::Fire() {
  GameObject *owner = GetGameObject();
  if (!owner)
    return 0;
  fired = true;
  playedTime = 0.0f;
  reverseTime = 0.0f;
  const int started = PlayUnder(*owner, clip, loop);
  if (started == 0)
    Log::Write(LogLevel::Warning, "PropAnimation",
               std::format("'{}': no AnimationComponent with clip '{}' below this object", owner->GetName(),
                           clip.empty() ? std::string("(first)") : clip));
  return started;
}

void PropAnimationComponent::Follow(bool holds) {
  GameObject *owner = GetGameObject();
  if (!HasBegunPlay() || trigger != 2 || !owner)
    return;
  if (holds && !fired) {
    if (hiddenUntil)
      ShowChildren(*owner, true);
    Fire();
  } else if (!holds && fired) {
    fired = false;
    // QA EVT-03: a door closes by playing its open clip backwards from where
    // it got to. Looping props and hidden-until parts snap back as before.
    const float length = (loop || hiddenUntil) ? 0.0f : ClipLengthUnder(*owner, clip);
    if (length > 0.0f && playedTime > 0.0f) {
      reverseTime = (std::min)(playedTime, length);
      SampleUnder(*owner, clip, reverseTime);
      return;
    }
    RewindUnder(*owner);
    if (hiddenUntil)
      ShowChildren(*owner, false);
  }
}

void PropAnimationComponent::BeginPlay() {
  Component::BeginPlay();
  inside = false;
  fired = false;
  playedTime = 0.0f;
  reverseTime = 0.0f;
  if (trigger == 2 && hiddenUntil)
    if (GameObject *owner = GetGameObject())
      ShowChildren(*owner, false);
  if (trigger == 0)
    Fire();
}

void PropAnimationComponent::Tick(float deltaTime) {
  Component::Tick(deltaTime);
  GameObject *owner = GetGameObject();
  if (HasBegunPlay() && trigger == 2 && owner) {
    if (fired) {
      playedTime += deltaTime;
    } else if (reverseTime > 0.0f) {
      reverseTime -= deltaTime;
      if (reverseTime > 0.0f)
        SampleUnder(*owner, clip, reverseTime);
      else {
        reverseTime = 0.0f;
        RewindUnder(*owner);
      }
    }
    return;
  }
  if (!HasBegunPlay() || trigger != 1 || !owner || (fired && !replay))
    return;
  const auto player = PlayerPosition(owner->GetWorld());
  if (!player)
    return;
  const Vector3 self = owner->GetComponent<TransformComponent>()->GetWorldPosition();
  const float dx = player->x - self.x, dz = player->z - self.z;
  const bool near = std::sqrt(dx * dx + dz * dz) <= radiusCm && std::abs(player->y - self.y) <= verticalCm;
  if (near && !inside)
    Fire();
  inside = near;
}

bool PropAnimationComponent::Register(TypeRegistry<Component> &r) {
  using C = PropAnimationComponent;
  bool ok = r.Register<C, Component>(
      "PropAnimationComponent",
      {.description = "애니메이션 소품 재생 · 이 오브젝트와 자손 glTF 모델의 클립을 Play 시작 때, 플레이어가 다가오면, 또는 시나리오 조건이 참이 되면 재생한다"});
  ok = r.AddField<C>(
           "clip", [](const C &c) { return c.clip; },
           [](C &c, std::string v) { c.clip = std::move(v); return true; },
           {.displayName = "클립 이름 (비우면 첫 클립)"}) && ok;
  ok = r.AddField<C>(
           "trigger", [](const C &c) { return c.trigger; },
           [](C &c, int v) {
             if (v < 0 || v > 2)
               return false;
             c.trigger = v;
             return true;
           },
           {.displayName = "재생 조건", .enumNames = {"Play 시작 시", "플레이어가 다가오면", "시나리오 조건이 참이 되면"}}) && ok;
  ok = r.AddField<C>(
           "condition", [](const C &c) { return c.condition; },
           [](C &c, std::string v) { c.condition = std::move(v); return true; },
           {.displayName = "시나리오 조건 (예: broken:doll.shutter, cargo.started)"}) && ok;
  ok = r.AddField<C>(
           "hiddenUntil", [](const C &c) { return c.hiddenUntil; },
           [](C &c, bool v) { c.hiddenUntil = v; return true; },
           {.displayName = "조건이 참이 되기 전에는 숨김"}) && ok;
  ok = r.AddField<C>(
           "loop", [](const C &c) { return c.loop; }, [](C &c, bool v) { c.loop = v; return true; },
           {.displayName = "반복 재생"}) && ok;
  ok = r.AddField<C>(
           "replay", [](const C &c) { return c.replay; }, [](C &c, bool v) { c.replay = v; return true; },
           {.displayName = "다시 다가오면 처음부터 재생"}) && ok;
  const auto distance = [&](const char *name, float C::*field, const char *label) {
    return r.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field](C &c, float v) {
          if (!std::isfinite(v) || v < 10 || v > 10000)
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label, .dragSpeed = 10.0f, .minValue = 10.0f, .maxValue = 10000.0f});
  };
  ok = distance("radiusCm", &C::radiusCm, "접근 반경 (cm)") && ok;
  ok = distance("verticalCm", &C::verticalCm, "위아래 허용 거리 (cm, 다른 층 무시)") && ok;
  return ok;
}
