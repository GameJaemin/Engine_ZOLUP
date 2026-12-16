#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include <algorithm>
#include <cmath>

void BabyDollApplication::UpdateB1Lighting() {
  const auto &s = *levelScenario;
  const int phase = s.Flag("b1.warehouse.after") ? 2 :
                    s.Flag("b1.warehouse.alarm") ? 3 :
                    s.Flag("upper.generator.on") ? 1 : 0;
  if (phase == b1LightPhase) return;
  b1LightPhase = phase;
  // Until an alarm preset is authored, keep the powered hall behind the beacon.
  bool hasAlarm = false;
  for (const auto &obj : world->GetGameObjects())
    if (obj->GetFolderPath() == "B1F_Phases/ALARM") hasAlarm = true;
  const char *folders[] = {"B1F_Phases/UP", "B1F_Phases/ALL", "B1F_Phases/LIGHT", "B1F_Phases/ALARM"};
  const auto selected = folders[phase == 3 && !hasAlarm ? 1 : phase];
  for (const auto &obj : world->GetGameObjects()) {
    const auto &folder = obj->GetFolderPath();
    if (folder == "B1F_Phases/Beacon") obj->SetActive(phase == 3);
    else if (folder.starts_with("B1F_Phases/")) obj->SetActive(folder == selected);
  }
}

void BabyDollApplication::PresentB1Tour() {
  if (b1TourDuration <= 0) return;
  auto *view = camera->GetGameObject()->GetComponent<TransformComponent>();
  const auto forward = view->GetForwardVector();
  const float liveYaw = std::atan2(forward.x, forward.z) * 57.2957795f;
  const float livePitch = std::atan2(-forward.y, std::hypot(forward.x, forward.z)) * 57.2957795f;
  // Yaw is unwrapped so the camera keeps turning left through +/-180.
  struct Key { float time; Vector3 eye; float yaw, pitch; };
  const float base = 360.f * std::floor((b1TourYaw + 180.f) / 360.f);
  const float end = liveYaw + 360.f * std::floor((base - 360.f - liveYaw) / 360.f);
  const Key keys[] = {
    {0, b1TourStart, b1TourYaw, b1TourPitch},
    {.12f, {100, 880, 350}, base-156, 20},
    {.26f, {-759, 245, -3390}, base-180, 18},
    {.31f, {-759, 225, -3460}, base-180, 19},
    {.455f, {977, 262, -3020}, base-211, 8},
    {.50f, {1040, 240, -3085}, base-211, 8},
    {.63f, {1550, 255, -705}, base-292, 10},
    {.68f, {1640, 240, -665}, base-292, 10},
    {.805f, {2260, 919, 351}, base-299.5f, 8},
    {.85f, {2330, 902, 386}, base-300, 7},
    {1, view->GetPosition(), end, livePitch}
  };
  const float t = std::clamp(1.f-levelScenario->cut/b1TourDuration, 0.f, 1.f);
  for (int i=1; i<11; ++i) {
    const auto &a=keys[i-1], &b=keys[i];
    if (t>b.time) continue;
    const float u=(t-a.time)/(b.time-a.time), blend=u*u*(3-2*u);
    view->SetPosition(Vector3::Lerp(a.eye,b.eye,blend));
    view->SetRotation({a.pitch+(b.pitch-a.pitch)*blend,a.yaw+(b.yaw-a.yaw)*blend,0});
    return;
  }
}
