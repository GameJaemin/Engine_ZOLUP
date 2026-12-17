// 길 안내(개발자 도구 "길 안내 표시"): 맵에 놓은 NavGuidePointComponent 중 지금 갈 곳을 고르고,
// 그 자리에 목표 마커와 남은 거리(m)를 띄운다.
#include "BabyDollApplication.h"

#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "NavGuidePointComponent.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "World.h"

#include <algorithm>
#include <cmath>

namespace {
// 도착은 같은 층에서만 인정한다(위아래 층의 같은 자리를 지나도 끝나지 않게).
constexpr float ArriveHeight = 220.0f;
// 경로를 다시 찾는 간격(초). 사이에는 경로 첫 꺾임점까지만 다시 잰다.
constexpr float RepathSeconds = 0.5f;

float Horizontal(const Vector3 &a, const Vector3 &b) {
  return std::hypot(a.x - b.x, a.z - b.z);
}
} // namespace

// 길 안내 조건: |로 나눈 갈래 중 하나라도 참이면 참 (갈래 안은 트리거 조건 문법).
bool BabyDollApplication::NavGuideCondition(const std::string &text) const {
  std::size_t start = 0;
  while (true) {
    const std::size_t end = text.find('|', start);
    if (ScenarioCondition(text.substr(start, end == std::string::npos ? std::string::npos : end - start)))
      return true;
    if (end == std::string::npos)
      return false;
    start = end + 1;
  }
}

void BabyDollApplication::FollowNavGuide(float dt) {
  auto &g = navGuide;
  if (!levelScenario || !world || !player || OnlineActive()) {
    g.active = false;
    return;
  }
  auto &s = *levelScenario;
  const Vector3 at = player->GetPosition();
  NavGuidePointComponent *best = nullptr;
  Vector3 bestPosition;
  float bestDistance = 0;
  for (NavGuidePointComponent *point : world->GetComponentsOfType<NavGuidePointComponent>()) {
    GameObject *object = point->GetGameObject();
    if (!object || object->IsPendingDestroy() || s.Flag(point->ReachedFlag()))
      continue;
    if (!point->showWhen.empty() && !NavGuideCondition(point->showWhen))
      continue;
    if (!point->doneWhen.empty() && NavGuideCondition(point->doneWhen))
      continue;
    const auto *transform = object->GetComponent<TransformComponent>();
    if (!transform)
      continue;
    Vector3 position = transform->GetWorldPosition();
    // 아이템을 따라가는 지점: 집었거나 쓴 동안은 끝난 것으로 보고, 아니면 그 아이템의 지금 자리를 가리킨다.
    if (!point->itemID.empty())
      if (const auto *item = ScenarioBinding(point->itemID)) {
        if (item->acquired || item->destroyed)
          continue;
        position = item->item.transform.position;
      }
    const float distance = PrototypeMath::Distance(at, position);
    if (!best || point->order < best->order ||
        (point->order == best->order && distance < bestDistance)) {
      best = point;
      bestPosition = position;
      bestDistance = distance;
    }
  }
  // 도착: 지금 안내하는 지점에 들어오면 기록하고 다음 갱신에서 다음 지점을 고른다.
  if (best && best->arriveRadius > 0 && Horizontal(at, bestPosition) <= best->arriveRadius &&
      std::abs(at.y - bestPosition.y) <= ArriveHeight) {
    s.flags[best->ReachedFlag()] = true;
    best = nullptr;
  }
  if (!best) {
    g.active = false;
    g.point = nullptr;
    return;
  }
  const bool changed = g.point != best;
  if (changed)
    Log::Write(LogLevel::Info, "NavGuide", "Target " + best->GetGameObject()->GetName() + " (" + best->ReachedFlag() + ")");
  g.active = true;
  g.point = best;
  g.position = bestPosition;
  g.markerHeight = best->markerHeight;
  if (!navGuideEnabled)
    return; // 꺼져 있으면 도착 기록만 하고 경로는 찾지 않는다
  g.repath -= dt;
  if (changed || g.repath <= 0) {
    g.repath = RepathSeconds;
    g.path = space.FindPath(at, bestPosition, config.playerRadius, config.playerHeight);
    // 경로 끝이 목표에서 멀면(다른 층·막힌 곳) 경로 대신 직선 거리를 쓴다.
    if (!g.path.empty() && Horizontal(g.path.back(), bestPosition) > 200)
      g.path.clear();
  }
  // 남은 거리: 플레이어 → 경로의 다음 꺾임점 → … → 끝. 경로가 없으면 직선 거리.
  float remaining = bestDistance;
  if (g.path.size() >= 2) {
    std::size_t next = 1;
    // 이미 지나친 앞쪽 점은 건너뛴다.
    while (next + 1 < g.path.size() &&
           Horizontal(at, g.path[next]) < 60)
      ++next;
    remaining = Horizontal(at, g.path[next]);
    for (std::size_t i = next; i + 1 < g.path.size(); ++i)
      remaining += PrototypeMath::Distance(g.path[i], g.path[i + 1]);
    remaining += Horizontal(g.path.back(), bestPosition);
  }
  g.distanceCm = remaining;
}

void BabyDollApplication::DrawNavGuide(float elapsed) {
  if (!playerUi || !camera)
    return;
  auto &h = playerUi->game;
  auto &g = navGuide;
  // 숨는 중·미니게임·지도에서는 숨긴다. 지점이 바뀌면 잠깐 꺼졌다 다시 뜬다.
  const bool show = navGuideEnabled && g.active && player->GetMode() != PlayerMode::Hidden &&
                    player->GetMode() != PlayerMode::Caught && !respawnWaiting;
  if (g.shown != g.point) {
    g.alpha = 0;
    g.shown = g.point;
  }
  g.alpha = std::clamp(g.alpha + (show ? elapsed : -elapsed) / .3f, 0.f, 1.f);
  if (g.alpha <= 0 || !g.active) {
    h.navGuide.Hide(h.root);
    return;
  }
  h.navGuide.Draw(h.root, *camera, g.position + Vector3{0, g.markerHeight, 0},
                  g.distanceCm, g.alpha); // HUD 페이드는 UpdateWidgetHud의 Fade가 곱한다
}
