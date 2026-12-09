#pragma once
#include "Component/ComponentTypeRegistry.h"
#include "GameObject.h"
#include "PrototypeTypes.h"
#include <cmath>

// Third-person camera of a player character, saved in the Player prefab so a
// dropped character brings its camera feel along. Play reads it from the
// placed player (GameRigComponent role "player") and it wins over the map's
// GameRules camera values. Without it the game keeps the GameRules values and
// the conveniences stay off (older maps).
class ThirdPersonCameraComponent final : public Component {
public:
  // Framing
  float distance = 430, runningDistance = 560, shoulder = 35, aimHeight = 195;
  float verticalOffset = 10, maxLag = 60;
  float fov = 80, runningFov = 96;
  // Feel
  float follow = 16, lookResponse = 35, pitchMin = -45, pitchMax = 65;
  // Walls and props
  float collisionRadius = 18, ignoreThinObstacles = 30, hideCharacterDistance = 45;
  // Turning behind the player when the mouse is left alone (0 s = off)
  float recenterDelay = 2.0f, recenterSpeed = 2.0f;

  void Apply(PrototypeConfig &c) const {
    c.cameraDistance = distance;
    c.runningCameraDistance = runningDistance;
    c.cameraShoulder = shoulder;
    c.cameraAimHeight = aimHeight;
    c.cameraVerticalOffset = verticalOffset;
    c.cameraMaxLag = maxLag;
    c.cameraFov = fov;
    c.runningCameraFov = runningFov;
    c.cameraFollow = follow;
    c.cameraLookResponse = lookResponse;
    c.cameraPitchMin = pitchMin;
    c.cameraPitchMax = pitchMax;
    c.cameraCollisionRadius = collisionRadius;
    c.cameraIgnoreThinObstacles = ignoreThinObstacles;
    c.cameraHideCharacterDistance = hideCharacterDistance;
    c.cameraRecenterDelay = recenterDelay;
    c.cameraRecenterSpeed = recenterSpeed;
  }
};

namespace ThirdPersonCameraAuthoring {
inline bool Register(ComponentTypeRegistry &r) {
  using C = ThirdPersonCameraComponent;
  bool ok = r.Register<C, Component>(
      "ThirdPersonCameraComponent",
      {.description = "플레이어 캐릭터의 3인칭 카메라 · Player 프리팹 루트에 둔다 · "
                      "맵의 GameRules 카메라 값보다 우선한다"});
  const auto number = [&](const char *name, float C::*member, float lo, float hi, const char *label) {
    ok = r.AddField<C>(
             name, [member](const C &c) { return c.*member; },
             [member, lo, hi](C &c, float v) {
               if (!std::isfinite(v) || v < lo || v > hi)
                 return false;
               c.*member = v;
               return true;
             },
             {.displayName = label, .dragSpeed = .5f}) &&
         ok;
  };
  number("distance", &C::distance, 50, 2000, "구도 / 기본 거리 (cm)");
  number("runningDistance", &C::runningDistance, 50, 2000, "구도 / 달릴 때 거리 (cm)");
  number("shoulder", &C::shoulder, 0, 200, "구도 / 오른쪽 어깨 오프셋 (cm)");
  number("aimHeight", &C::aimHeight, 0, 400, "구도 / 바라보는 높이 (발에서 cm)");
  number("verticalOffset", &C::verticalOffset, 0, 200, "구도 / 위쪽 오프셋 (cm)");
  number("maxLag", &C::maxLag, 0, 300, "조작감 / 최대 지연 거리 (cm)");
  number("fov", &C::fov, 20, 120, "구도 / 화각 (도)");
  number("runningFov", &C::runningFov, 20, 120, "구도 / 달릴 때 화각 (도)");
  number("follow", &C::follow, .1f, 100, "조작감 / 따라가는 빠르기");
  number("lookResponse", &C::lookResponse, .1f, 200, "조작감 / 마우스 반응 빠르기");
  number("pitchMin", &C::pitchMin, -89, 0, "조작감 / 올려다보는 한계 (도)");
  number("pitchMax", &C::pitchMax, 0, 89, "조작감 / 내려다보는 한계 (도)");
  number("collisionRadius", &C::collisionRadius, 1, 100, "벽 / 카메라 충돌 반경 (cm)");
  number("ignoreThinObstacles", &C::ignoreThinObstacles, 0, 200,
         "벽 / 이보다 가는 기둥·소품은 카메라를 당기지 않음 (cm, 0 = 끔)");
  number("hideCharacterDistance", &C::hideCharacterDistance, 0, 200,
         "벽 / 카메라가 이만큼 가까우면 캐릭터 숨김 (cm, 0 = 끔)");
  number("recenterDelay", &C::recenterDelay, 0, 30, "자동 정렬 / 마우스를 놓은 뒤 기다리는 시간 (초, 0 = 끔)");
  number("recenterSpeed", &C::recenterSpeed, .1f, 20, "자동 정렬 / 캐릭터 뒤로 도는 빠르기");
  return ok;
}
} // namespace ThirdPersonCameraAuthoring
