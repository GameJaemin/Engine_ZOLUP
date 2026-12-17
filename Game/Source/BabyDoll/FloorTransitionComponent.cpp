#include "FloorTransitionComponent.h"
#include "BabyDollApplication.h"
#include "Component/BoxColliderComponent.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "GameRig.h"
#include "PrototypeMapComponent.h"
#include "World.h"
#include <cmath>

namespace {
// The game's player probe: the placed root with GameRig role "triggerProbe",
// or the one ScenarioOverlapTriggers creates when the map has none.
bool IsPlayerProbe(const GameObject &object) {
  if (const auto *rig = object.GetComponent<GameRigComponent>(); rig && rig->role == "triggerProbe")
    return true;
  return object.GetName() == "Scenario player overlap probe";
}
} // namespace

void FloorTransitionComponent::BeginPlay() {
  Component::BeginPlay();
  GameObject *owner = GetGameObject();
  auto *box = owner ? owner->GetComponent<BoxColliderComponent>() : nullptr;
  if (!box) {
    Log::Write(LogLevel::Error, "FloorTransition", (owner ? owner->GetName() : std::string("?")) + ": needs a BoxColliderComponent trigger on the same object");
    return;
  }
  // The callback keeps no component pointer: it copies the values it needs.
  box->BindBeginOverlap([arrival = arrivalID, floor = chapter, seconds = fadeSeconds](const OverlapInfo &info) {
    if (!IsPlayerProbe(info.otherGameObject))
      return;
    auto *runner = PrototypeMap::Find(info.otherGameObject.GetWorld());
    if (auto *session = runner ? runner->GetSession() : nullptr)
      session->BeginFloorTransition(arrival, floor, seconds);
  });
}

bool FloorTransitionComponent::Register(TypeRegistry<Component> &r) {
  using C = FloorTransitionComponent;
  bool ok = r.Register<C, Component>(
      "FloorTransitionComponent",
      {.description = "층 이동 · 같은 오브젝트의 BoxCollider(Pawn과 Overlap)에 플레이어가 겹치면 "
                      "페이드 아웃 후 같은 맵 안의 다른 층(챕터)으로 옮긴다 (Level_Main)"});
  ok = r.AddField<C>(
           "arrivalID", [](const C &c) { return c.arrivalID; },
           [](C &c, std::string v) { c.arrivalID = std::move(v); return true; },
           {.displayName = "도착 지점 designID (비우면 그 층의 시작 위치)"}) && ok;
  ok = r.AddField<C>(
           "chapter", [](const C &c) { return c.chapter; },
           [](C &c, int v) {
             if (v != 2)
               return false;
             c.chapter = v;
             return true;
           },
           {.displayName = "도착 챕터 (2: 지하 1층)"}) && ok;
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
