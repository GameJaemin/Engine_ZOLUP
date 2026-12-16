#include "EmergencyBeaconComponent.h"

#include "Component/LightComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"

#include <cmath>
#include <vector>

EmergencyBeaconComponent::EmergencyBeaconComponent() { primaryTick.canEverTick = true; }

void EmergencyBeaconComponent::BeginPlay() {
  Component::BeginPlay();
  if (auto *transform = GetGameObject() ? GetGameObject()->GetComponent<TransformComponent>() : nullptr) {
    authored = transform->GetRotation();
    captured = true;
  }
  angle = 0.0f;
  active = false;
  SetLights(false);
}

void EmergencyBeaconComponent::EndPlay() {
  if (captured)
    if (auto *transform = GetGameObject() ? GetGameObject()->GetComponent<TransformComponent>() : nullptr)
      transform->SetRotation(authored);
  captured = false;
  active = false;
  Component::EndPlay();
}

void EmergencyBeaconComponent::SetLights(bool on) {
  GameObject *self = GetGameObject();
  if (!self)
    return;
  std::vector<GameObject *> objects(self->GetChildren().begin(), self->GetChildren().end());
  for (std::size_t index = 0; index < objects.size(); ++index) {
    if (auto *light = objects[index]->GetComponent<LightComponent>())
      light->SetEnabled(on);
    objects.insert(objects.end(), objects[index]->GetChildren().begin(), objects[index]->GetChildren().end());
  }
}

void EmergencyBeaconComponent::Follow(bool on) {
  if (on == active)
    return;
  active = on;
  SetLights(on);
}

void EmergencyBeaconComponent::Tick(float deltaTime) {
  Component::Tick(deltaTime);
  if (!active || !captured)
    return;
  angle = std::fmod(angle + spinDegreesPerSecond * deltaTime, 360.0f);
  if (auto *transform = GetGameObject()->GetComponent<TransformComponent>())
    transform->SetRotation({authored.pitch, authored.yaw, authored.roll + angle});
}

bool EmergencyBeaconComponent::Register(TypeRegistry<Component> &registry) {
  using C = EmergencyBeaconComponent;
  if (!registry.Register<C, Component>(
          "EmergencyBeaconComponent",
          {.description = "비상 경광등. 조건이 참인 동안 자식 조명(붉은 스포트라이트)을 켜고 로컬 Z축으로 돌며 경보음을 반복한다"}))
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
  const auto number = [&](const char *name, float C::*field, const char *label, float lo, float hi, float speed) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field, lo, hi](C &c, float v) {
          if (!std::isfinite(v) || v < lo || v > hi)
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label, .dragSpeed = speed, .minValue = lo, .maxValue = hi});
  };
  return text("condition", &C::condition, "켜는 조건 (예: doll.alarm)") &&
         text("stopCondition", &C::stopCondition, "끄는 조건 (예: power · 비우면 계속 켜 둠)") &&
         number("spinDegreesPerSecond", &C::spinDegreesPerSecond, "도는 속도 (도/초, 음수면 반대로)", -2000.0f, 2000.0f, 5.0f) &&
         text("soundCue", &C::soundCue, "경보음 큐 (AudioCues.json · 비우면 소리 없음)") &&
         number("soundVolume", &C::soundVolume, "경보음 음량", 0.0f, 2.0f, 0.01f);
}
