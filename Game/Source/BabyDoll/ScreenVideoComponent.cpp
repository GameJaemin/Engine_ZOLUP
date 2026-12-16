#include "ScreenVideoComponent.h"

#include "Audio/AudioClip.h"
#include "Audio/AudioSystem.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Renderer/Material.h"
#include "World.h"

#include <algorithm>
#include <cmath>

ScreenVideoComponent::ScreenVideoComponent() { primaryTick.canEverTick = true; }

ScreenVideoComponent::~ScreenVideoComponent() = default;

void ScreenVideoComponent::BeginPlay() {
  Component::BeginPlay();
  phase = Phase::Off;
  clock = 0.0f;
  shownFrame = -1;
  screen.reset();
  StopSound();
  // 시작 전에는 화면 메시 재질을 건드리지 않는다(레벨에 둔 재질 그대로 보인다).
  // 플레이 시작 직후 게임이 월드를 직렬화하므로, 파일에서 읽지 않은 재질 사본은 그 뒤 재생을 시작할 때 건다.
  startDelay = condition.empty() ? 0.5f : 0.0f;
}

void ScreenVideoComponent::EndPlay() {
  StopSound();
  Component::EndPlay();
}

void ScreenVideoComponent::Follow(bool active) {
  if (active && phase == Phase::Off)
    Enter(introMaterial && introFrames > 0 && introFps > 0 ? Phase::Intro : Phase::Loop);
}

void ScreenVideoComponent::Tick(float deltaTime) {
  Component::Tick(deltaTime);
  if (phase == Phase::Off) {
    // 조건이 없으면 플레이 시작 직후 준비가 끝난 뒤 바로 시작한다.
    if (condition.empty() && (startDelay -= deltaTime) <= 0.0f)
      Follow(true);
    return;
  }
  clock += deltaTime;
  if (phase == Phase::Intro) {
    const int frame = static_cast<int>(std::floor(clock * introFps));
    if (frame >= introFrames) {
      Enter(Phase::Loop);
      return;
    }
    ShowFrame(frame);
    // 재생 중 에디터에서 음량을 바꾸면 바로 들리게 한다.
    if (sound && appliedVolume != introVolume) {
      if (auto *system = GetGameObject()->GetWorld().GetAudioSystem())
        system->SetSoundVolume(*sound, introVolume);
      appliedVolume = introVolume;
    }
    return;
  }
  if (loopFrames <= 0 || loopFps <= 0)
    return;
  // 소리와 같은 시계로 돌려 영상과 소리가 함께 반복되게 한다.
  const float length = loopFrames / loopFps;
  clock = std::fmod(clock, length);
  ShowFrame(std::clamp(static_cast<int>(std::floor(clock * loopFps)), 0, loopFrames - 1));
  if (sound && appliedVolume != loopVolume) {
    if (auto *system = GetGameObject()->GetWorld().GetAudioSystem())
      system->SetSoundVolume(*sound, loopVolume);
    appliedVolume = loopVolume;
  }
}

void ScreenVideoComponent::Enter(Phase next) {
  phase = next;
  clock = 0.0f;
  shownFrame = -1;
  StopSound();
  if (next == Phase::Off)
    return;
  const auto &source = next == Phase::Loop ? loopMaterial : introMaterial;
  if (!source) {
    screen.reset();
    return;
  }
  // 화면마다 따로 프레임을 돌리도록 재질을 복사해 이 화면 메시에 건다. 텍스처와 셰이더는 원본과 공유된다.
  // 경로는 원본 재질 파일 경로를 그대로 둔다. 플레이 중 월드를 직렬화(LAN 동일성 검사 등)할 때 재질 경로가 있어야 한다.
  screen = std::make_shared<Material>(source->GetName(), source->GetPath(), source->parameters);
  if (auto *mesh = GetGameObject()->GetComponent<StaticMeshComponent>(); mesh && mesh->GetStaticMesh())
    for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount(); ++slot)
      mesh->SetMaterial(slot, screen);
  ShowFrame(0);
  if (next == Phase::Intro)
    sound = Play(introSound, introVolume, false);
  else if (next == Phase::Loop)
    sound = Play(loopSound, loopVolume, true);
  appliedVolume = next == Phase::Intro ? introVolume : next == Phase::Loop ? loopVolume : -1.0f;
}

void ScreenVideoComponent::ShowFrame(int frame) {
  if (!screen || frame == shownFrame)
    return;
  // 셰이더는 obj_Rough를 프레임 번호로 읽는다.
  screen->parameters.roughness = static_cast<float>(frame);
  shownFrame = frame;
}

void ScreenVideoComponent::StopSound() {
  if (!sound)
    return;
  if (auto *object = GetGameObject())
    if (auto *system = object->GetWorld().GetAudioSystem())
      system->StopSound(*sound);
  sound.reset();
}

std::optional<SoundID> ScreenVideoComponent::Play(const std::shared_ptr<const AudioClip> &clip, float volume,
                                                  bool looping) {
  // 음량 0이어도 틀어 둔다. 플레이 중 에디터에서 음량을 올리면 바로 들린다.
  if (!clip)
    return std::nullopt;
  World &world = GetGameObject()->GetWorld();
  auto *system = world.GetAudioSystem();
  auto *transform = GetGameObject()->GetComponent<TransformComponent>();
  if (!system || !transform)
    return std::nullopt;
  return system->PlaySoundAtLocation(
      clip, transform->GetWorldPosition(),
      {.volume = volume, .isLooping = looping, .group = world.GetSoundGroup()},
      {.minDistanceCm = soundMinDistanceCm, .maxDistanceCm = std::max(soundMaxDistanceCm, soundMinDistanceCm + 1.0f)});
}

bool ScreenVideoComponent::Register(TypeRegistry<Component> &registry) {
  using C = ScreenVideoComponent;
  if (!registry.Register<C, Component>(
          "ScreenVideoComponent",
          {.description = "모니터 화면 영상. 시나리오 조건이 처음 참이 되면 시작 영상을 한 번 틀고, 그 뒤로 반복 영상과 소리를 계속 재생"}))
    return false;
  const auto material = [&](const char *name, std::shared_ptr<const Material> C::*field, const char *label) {
    return registry.AddField<C>(
        name, [field](const C &c) -> const std::shared_ptr<const Material> & { return c.*field; },
        [field](C &c, std::shared_ptr<const Material> v) {
          c.*field = std::move(v);
          return true;
        },
        {.displayName = label});
  };
  const auto clip = [&](const char *name, std::shared_ptr<const AudioClip> C::*field, const char *label) {
    return registry.AddField<C>(
        name, [field](const C &c) -> const std::shared_ptr<const AudioClip> & { return c.*field; },
        [field](C &c, std::shared_ptr<const AudioClip> v) {
          c.*field = std::move(v);
          return true;
        },
        {.displayName = label});
  };
  const auto frames = [&](const char *name, int C::*field, const char *label) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field](C &c, int v) {
          if (v < 1 || v > 1024)
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label});
  };
  const auto number = [&](const char *name, float C::*field, const char *label, float lo, float hi, float speed) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field, lo, hi](C &c, float v) {
          if (!(v >= lo && v <= hi))
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label, .dragSpeed = speed, .minValue = lo, .maxValue = hi});
  };
  return registry.AddField<C>(
             "condition", [](const C &c) { return c.condition; },
             [](C &c, std::string v) {
               c.condition = std::move(v);
               return true;
             },
             {.displayName = "시작 조건 (시나리오, 비우면 바로 재생)"}) &&
         material("introMaterial", &C::introMaterial, "시작 영상 재질 (한 번)") &&
         frames("introFrames", &C::introFrames, "시작 영상 프레임 수") &&
         number("introFps", &C::introFps, "시작 영상 FPS", 1.0f, 60.0f, 0.1f) &&
         material("loopMaterial", &C::loopMaterial, "반복 영상 재질") &&
         frames("loopFrames", &C::loopFrames, "반복 영상 프레임 수") &&
         number("loopFps", &C::loopFps, "반복 영상 FPS", 1.0f, 60.0f, 0.1f) &&
         clip("introSound", &C::introSound, "시작 영상 소리 (WAV)") &&
         number("introVolume", &C::introVolume, "시작 소리 음량 (0 = 무음)", 0.0f, 2.0f, 0.01f) &&
         clip("loopSound", &C::loopSound, "반복 영상 소리 (WAV)") &&
         number("loopVolume", &C::loopVolume, "반복 소리 음량 (0 = 무음)", 0.0f, 2.0f, 0.01f) &&
         number("soundMinDistanceCm", &C::soundMinDistanceCm, "소리 최소 거리 (cm)", 1.0f, 99999.0f, 10.0f) &&
         number("soundMaxDistanceCm", &C::soundMaxDistanceCm, "소리 최대 거리 (cm)", 2.0f, 100000.0f, 10.0f);
}
