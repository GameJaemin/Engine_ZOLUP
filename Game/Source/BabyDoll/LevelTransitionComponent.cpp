#include "LevelTransitionComponent.h"
#include "BabyDollApplication.h"
#include "Component/BoxColliderComponent.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "GameRig.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "World.h"
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace {
// The game's player probe: the placed root with GameRig role "triggerProbe",
// or the one ScenarioOverlapTriggers creates when the map has none.
bool IsPlayerProbe(const GameObject &object) {
  if (const auto *rig = object.GetComponent<GameRigComponent>(); rig && rig->role == "triggerProbe")
    return true;
  return object.GetName() == "Scenario player overlap probe";
}
} // namespace

bool LevelTransitionComponent::TargetExists() const {
  std::filesystem::path path;
  return targetLevel.ends_with(".level.json") && Paths::GetAbsolutePath(targetLevel, path) &&
         std::filesystem::exists(path);
}

void LevelTransitionComponent::BeginPlay() {
  Component::BeginPlay();
  GameObject *owner = GetGameObject();
  auto *box = owner ? owner->GetComponent<BoxColliderComponent>() : nullptr;
  if (!box) {
    Log::Write(LogLevel::Error, "LevelTransition", (owner ? owner->GetName() : std::string("?")) + ": needs a BoxColliderComponent trigger on the same object");
    return;
  }
  if (!TargetExists()) {
    Log::Write(LogLevel::Error, "LevelTransition", owner->GetName() + ": target map does not exist: " + targetLevel);
    return;
  }
  // The callback keeps no component pointer: it copies the values it needs.
  box->BindBeginOverlap([level = targetLevel, arrival = arrivalID, seconds = fadeSeconds](const OverlapInfo &info) {
    if (!IsPlayerProbe(info.otherGameObject))
      return;
    // The runner of the World the player is in (not a global): its session fades out.
    auto *runner = PrototypeMap::Find(info.otherGameObject.GetWorld());
    if (auto *session = runner ? runner->GetSession() : nullptr)
      session->BeginLevelTransition(level, arrival, seconds);
  });
}

bool LevelTransitionComponent::Register(TypeRegistry<Component> &r) {
  using C = LevelTransitionComponent;
  bool ok = r.Register<C, Component>(
      "LevelTransitionComponent",
      {.description = "레벨 전환 · 같은 오브젝트의 BoxCollider(Pawn과 Overlap)에 플레이어가 겹치면 "
                      "페이드 아웃 후 다른 맵으로 이동한다"});
  ok = r.AddField<C>(
           "targetLevel", [](const C &c) { return c.targetLevel; },
           [](C &c, std::string v) { c.targetLevel = std::move(v); return true; },
           {.displayName = "이동할 맵 경로 (Game/Content/Maps/...level.json)"}) && ok;
  ok = r.AddField<C>(
           "arrivalID", [](const C &c) { return c.arrivalID; },
           [](C &c, std::string v) { c.arrivalID = std::move(v); return true; },
           {.displayName = "도착 지점 designID (비우면 그 맵의 시작 위치)"}) && ok;
  ok = r.AddField<C>(
           "fadeSeconds", [](const C &c) { return c.fadeSeconds; },
           [](C &c, float v) {
             if (!std::isfinite(v) || v < 0 || v > 10)
               return false;
             c.fadeSeconds = v;
             return true;
           },
           {.displayName = "페이드 아웃 시간 (초)", .dragSpeed = .05f, .minValue = 0, .maxValue = 10}) && ok;
  return ok;
}
