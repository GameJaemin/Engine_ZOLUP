#include "LightStageComponent.h"

#include "ProximityLightComponent.h"

#include "Component/ExponentialHeightFogComponent.h"
#include "Component/LightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/EulerAngles.h"
#include "GameObject.h"

#include <cmath>

void LightStageComponent::BeginPlay() {
  Component::BeginPlay();
  captured = false;
  moved = false;
  applied = 0;
  Capture();
}

void LightStageComponent::EndPlay() {
  captured = false;
  applied = 0;
  Component::EndPlay();
}

void LightStageComponent::Capture() {
  GameObject *object = GetGameObject();
  if (!object || captured)
    return;
  if (const auto *light = object->GetComponent<LightComponent>()) {
    authored.on = light->IsEnabled();
    authored.color = light->GetColor();
    authored.intensity = light->GetIntensity();
    if (const auto *proximity = object->GetComponent<ProximityLightComponent>())
      authored.intensity = proximity->GetBaseIntensity();
  }
  if (const auto *spot = object->GetComponent<SpotLightComponent>()) {
    authored.rangeCm = spot->GetRange();
    authored.outerConeDegrees = spot->GetOuterConeAngleDegrees();
  } else if (const auto *point = object->GetComponent<PointLightComponent>())
    authored.rangeCm = point->GetRange();
  if (const auto *fog = object->GetComponent<ExponentialHeightFogComponent>())
    authored.on = fog->IsEnabled();
  if (const auto *transform = object->GetComponent<TransformComponent>()) {
    authored.position = transform->GetPosition();
    authoredRotation = transform->GetRotationQuaternion();
  }
  captured = true;
}

int LightStageComponent::Pick(bool stage2Holds, bool stage3Holds) const {
  if (!stage3Condition.empty() && stage3Holds)
    return 3;
  if (!stage2Condition.empty() && stage2Holds)
    return 2;
  return 1;
}

void LightStageComponent::Follow(int stage) {
  if (stage < 1 || stage > 3 || stage == applied)
    return;
  Capture();
  if (!captured)
    return;
  Apply(stage);
  applied = stage;
}

void LightStageComponent::Apply(int stage) {
  GameObject *object = GetGameObject();
  const Stage &value = stage == 3 ? stage3 : stage == 2 ? stage2 : authored;
  if (auto *fog = object->GetComponent<ExponentialHeightFogComponent>())
    fog->SetEnabled(value.on);
  if (auto *light = object->GetComponent<LightComponent>()) {
    light->SetEnabled(value.on);
    light->SetColor(value.color);
    // 깜빡이는 조명은 기준 세기를 바꾼다. 깜빡이는 중이면 끝난 뒤 이 세기로 돌아온다.
    if (auto *proximity = object->GetComponent<ProximityLightComponent>())
      proximity->SetBaseIntensity(value.intensity);
    else
      light->SetIntensity(value.intensity);
  }
  if (auto *spot = object->GetComponent<SpotLightComponent>()) {
    spot->SetRange(value.rangeCm);
    spot->SetOuterConeAngleDegrees(value.outerConeDegrees);
  } else if (auto *point = object->GetComponent<PointLightComponent>())
    point->SetRange(value.rangeCm);
  if (auto *transform = object->GetComponent<TransformComponent>()) {
    if (stage != 1 && value.moves) {
      transform->SetPosition(value.position);
      transform->SetRotation(EulerAngles{value.rotation.x, value.rotation.y, value.rotation.z});
      moved = true;
    } else if (moved) {
      transform->SetPosition(authored.position);
      transform->SetRotationQuaternion(authoredRotation);
      moved = false;
    }
  }
}

namespace {
bool AddStage(TypeRegistry<Component> &registry, const char *prefix, const char *label,
              LightStageComponent::Stage LightStageComponent::*stage) {
  using C = LightStageComponent;
  using S = C::Stage;
  const std::string p = prefix;
  const std::string l = label;
  const auto flag = [&](const char *name, bool S::*field, const char *text) {
    return registry.AddField<C>(
        p + name, [stage, field](const C &c) { return c.*stage.*field; },
        [stage, field](C &c, bool v) {
          c.*stage.*field = v;
          return true;
        },
        {.displayName = l + text});
  };
  const auto number = [&](const char *name, float S::*field, const char *text, float lo, float hi, float speed) {
    return registry.AddField<C>(
        p + name, [stage, field](const C &c) { return c.*stage.*field; },
        [stage, field, lo, hi](C &c, float v) {
          if (!(v >= lo && v <= hi))
            return false;
          c.*stage.*field = v;
          return true;
        },
        {.displayName = l + text, .dragSpeed = speed, .minValue = lo, .maxValue = hi});
  };
  const auto vector = [&](const char *name, Vector3 S::*field, const char *text, bool color) {
    return registry.AddField<C>(
        p + name, [stage, field](const C &c) { return c.*stage.*field; },
        [stage, field, color](C &c, Vector3 v) {
          if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
            return false;
          if (color && !(v.x >= 0 && v.x <= 1 && v.y >= 0 && v.y <= 1 && v.z >= 0 && v.z <= 1))
            return false;
          c.*stage.*field = v;
          return true;
        },
        {.displayName = l + text, .isColor = color});
  };
  return flag("On", &S::on, " 켜짐") &&
         number("Intensity", &S::intensity, " 세기", 0.0f, 20.0f, 0.01f) &&
         number("RangeCm", &S::rangeCm, " 반경 (cm)", 1.0f, 100000.0f, 1.0f) &&
         vector("Color", &S::color, " 색 (0~1)", true) &&
         number("OuterConeDegrees", &S::outerConeDegrees, " 바깥 각도 (스포트, 도)", 1.0f, 179.0f, 0.5f) &&
         flag("Moves", &S::moves, " 위치도 바꿈") &&
         vector("Position", &S::position, " 위치", false) &&
         vector("Rotation", &S::rotation, " 회전 (X, Y, Z 도)", false);
}
} // namespace

bool LightStageComponent::Register(TypeRegistry<Component> &registry) {
  using C = LightStageComponent;
  if (!registry.Register<C, Component>(
          "LightStageComponent",
          {.description = "조명 단계. 시나리오 진행(조건)에 따라 조명·높이 안개의 켜짐, 세기, 반경, 색, 각도, 위치를 단계별 값으로 즉시 바꾼다. 조명에 적힌 값이 1단계다"}))
    return false;
  const auto text = [&](const char *name, std::string C::*field, const char *label) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field](C &c, std::string v) {
          c.*field = std::move(v);
          return true;
        },
        {.displayName = label});
  };
  return text("stage2Condition", &C::stage2Condition, "2단계 조건 (예: upper.generator.on · 비우면 안 씀)") &&
         AddStage(registry, "stage2", "2단계", &C::stage2) &&
         text("stage3Condition", &C::stage3Condition, "3단계 조건 (예: doll.alarm · 비우면 안 씀, 2단계보다 우선)") &&
         AddStage(registry, "stage3", "3단계", &C::stage3);
}
