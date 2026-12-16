#pragma once
#include "Component/Component.h"
#include "Audio/SoundID.h"
#include "Reflection/TypeRegistry.h"

#include <memory>
#include <optional>
#include <string>

class AudioClip;
class Material;

/**
 * 모니터 화면 영상. 화면 메시(StaticMeshComponent)가 있는 객체에 붙인다.
 * - 시작 전: 화면 메시 재질을 그대로 둔다. 검은 화면을 원하면 레벨에서 메시 재질을 시작 영상 재질(첫 프레임이 검정)로 둔다.
 * - condition(레벨 시나리오 조건)이 처음 참이 되는 순간: 시작 영상을 한 번 재생하고 시작 소리를 낸다.
 * - 그 뒤: 반복 영상(loopMaterial)과 반복 소리를 계속 돌린다. 조건이 다시 거짓이 돼도 멈추지 않는다.
 * 영상 재질은 플립북 시트 + ScreenVideo 계열 셰이더다. 셰이더가 시트 칸 배치를 알고, 이 컴포넌트는 재질 roughness 칸에 프레임 번호를 넣는다.
 * 게임이 매 시나리오 갱신마다 Follow로 조건 결과를 알려 준다.
 */
class ScreenVideoComponent final : public Component {
public:
  ScreenVideoComponent();
  ~ScreenVideoComponent() override;

  std::string condition; // 시작 조건 (예: upper.power). 비우면 플레이 시작과 함께 재생한다

  std::shared_ptr<const Material> introMaterial;
  int introFrames = 8;
  float introFps = 8.0f;
  std::shared_ptr<const Material> loopMaterial;
  int loopFrames = 36;
  float loopFps = 12.0f;

  std::shared_ptr<const AudioClip> introSound;
  float introVolume = 1.0f;
  std::shared_ptr<const AudioClip> loopSound;
  float loopVolume = 1.0f;
  float soundMinDistanceCm = 150.0f;
  float soundMaxDistanceCm = 2500.0f;

  void BeginPlay() override;
  void EndPlay() override;
  void Tick(float deltaTime) override;

  // 조건 결과. 처음 참이 되면 시작 영상을 튼다. 한 번 시작하면 계속 재생한다.
  void Follow(bool active);

  static bool Register(TypeRegistry<Component> &registry);

private:
  enum class Phase { Off, Intro, Loop };
  void Enter(Phase next);
  void ShowFrame(int frame);
  void StopSound();
  std::optional<SoundID> Play(const std::shared_ptr<const AudioClip> &clip, float volume, bool looping);

  Phase phase = Phase::Off;
  float clock = 0.0f;
  float startDelay = 0.0f;
  int shownFrame = -1;
  std::shared_ptr<Material> screen; // 이 화면만 쓰는 재질 사본. 프레임 번호를 바꿔 쓴다
  std::optional<SoundID> sound;
  float appliedVolume = -1.0f;
};
