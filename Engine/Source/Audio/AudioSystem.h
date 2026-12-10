#pragma once

#include "SoundAttenuation.h"
#include "SoundGroupID.h"
#include "SoundID.h"
#include "SoundPlayOptions.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

struct ma_engine;
struct Vector3;
class AudioClip;
class PlayingSound;

/** miniaudio 엔진과 기본 출력 장치의 수명을 관리한다. 메인 스레드에서 사용한다. */
class AudioSystem
{
public:
	AudioSystem();
	~AudioSystem();

	AudioSystem(const AudioSystem&) = delete;
	AudioSystem& operator=(const AudioSystem&) = delete;
	AudioSystem(AudioSystem&&) = delete;
	AudioSystem& operator=(AudioSystem&&) = delete;

	/** 볼륨 배율로 쓸 수 있는 값이면 true다. 유한한 0 이상이어야 하며 상한은 없다. */
	static bool IsValidVolume(float volume);

	/** 재생 속도 배율로 쓸 수 있는 값이면 true다. 유한한 0 초과여야 하며 상한은 없다. */
	static bool IsValidPitch(float pitch);

	/** 거리 감쇠로 쓸 수 있는 값이면 true다. 최소 거리는 유한한 양수, 최대 거리는 0이거나 최소 거리보다 큰 유한한 값, 최대 거리 볼륨은 0~1이어야 한다. */
	static bool IsValidAttenuation(const SoundAttenuation& attenuation);

	/** 기본 출력 장치를 연다. 이미 열었거나 장치를 열지 못하면 false를 반환한다. */
	bool Initialize();

	/** 재생 중인 소리를 모두 멈추고 장치를 닫는다. 열지 않았으면 바로 반환한다. */
	void Shutdown();

	/** 클립을 공간 효과 없이 재생한다. 끝난 재생 인스턴스는 정리하며, 반복 재생은 StopSound 또는 Shutdown 전까지 끝나지 않으므로 반환된 ID를 보관해야 한다. 옵션이 잘못됐거나 시작하지 못하면 nullopt를 반환한다. */
	std::optional<SoundID> PlaySound2D(std::shared_ptr<const AudioClip> clip, const SoundPlayOptions& options = {});

	/** 월드 위치(cm)에서 클립을 재생하며 거리 감쇠는 attenuation을 따른다. 반복 재생은 StopSound 또는 Shutdown 전까지 끝나지 않으므로 반환된 ID를 보관해야 한다. 옵션이나 감쇠 설정이 잘못됐거나 시작하지 못하면 nullopt를 반환한다. */
	std::optional<SoundID> PlaySoundAtLocation(std::shared_ptr<const AudioClip> clip, const Vector3& position, const SoundPlayOptions& options = {}, const SoundAttenuation& attenuation = {});

	/** 재생 중이면 true다. 멈춘 재생도 끝나지 않았으므로 true다. 끝에 도달한 재생은 Update가 정리하기 전에도 false이며, 찾을 수 없는 ID도 false다. */
	bool IsSoundPlaying(SoundID soundID) const;

	/** 재생을 바로 멈추고 정리한다. 이미 끝났거나 찾을 수 없는 ID이면 아무것도 하지 않는다. */
	void StopSound(SoundID soundID);

	/** 재생의 월드 위치(cm)를 바꾼다. 2D 재생에는 효과가 없다. 재생이 끝나 목록에서 정리됐거나 찾을 수 없는 ID이면 false다. */
	bool SetSoundLocation(SoundID soundID, const Vector3& position);

	/** 재생 볼륨 배율을 바로 바꾼다. 1이 원래 크기이고 1보다 크면 증폭한다. 진행 중인 페이드는 취소된다. 유한한 0 이상이 아니거나 찾을 수 없는 ID이면 false다. */
	bool SetSoundVolume(SoundID soundID, float volume);

	/** 재생 볼륨 배율을 fadeSeconds초 동안 현재 값에서 volume까지 선형으로 바꾼다. 0초이면 바로 적용한다. 값이 유한한 0 이상이 아니거나 찾을 수 없는 ID이면 false다. */
	bool FadeSoundVolume(SoundID soundID, float volume, float fadeSeconds);

	/** 재생의 반복 여부를 바꾼다. 끄면 지금 회차를 끝까지 재생한 뒤 끝난다. 찾을 수 없는 ID이면 false다. */
	bool SetSoundLooping(SoundID soundID, bool isLooping);

	/** 새 소리 묶음을 발급한다. 묶음마다 청취자를 하나 받으며, 남은 청취자가 없으면 묶음 없는 재생의 청취자를 같이 쓴다. 장치를 열지 않았어도 발급한다. */
	SoundGroupID CreateSoundGroup();

	/** 묶음의 재생을 모두 멈추고 정리한 뒤 묶음을 없앤다. 이후 그 ID는 쓰지 않는다. 묶음 없음이면 아무것도 하지 않는다. */
	void ReleaseSoundGroup(SoundGroupID group);

	/** 묶음의 재생을 모두 멈추거나 멈춘 자리에서 이어서 재생한다. 멈춘 동안 이 묶음으로 시작한 재생은 멈춘 채로 만들어진다. 묶음 없음이면 아무것도 하지 않는다. */
	void SetSoundGroupPaused(SoundGroupID group, bool isPaused);

	/** 묶음의 3D 재생이 쓰는 청취자의 월드 위치(cm)와 방향을 설정한다. forward와 up은 서로 직교하는 단위 벡터다. 묶음 없음이거나 찾을 수 없는 묶음이면 아무것도 하지 않는다. */
	void SetSoundGroupListenerPose(SoundGroupID group, const Vector3& position, const Vector3& forward, const Vector3& up);

	/** 묶음 없는 3D 재생이 쓰는 청취자의 월드 위치(cm)와 방향을 설정한다. forward와 up은 서로 직교하는 단위 벡터다. */
	void SetListenerPose(const Vector3& position, const Vector3& forward, const Vector3& up);

	/** 모든 재생에 곱하는 장치 전체 볼륨 배율을 정한다. 1이 원래 크기다. 장치를 열기 전에 정해도 열 때 적용한다. 유한한 0 이상이 아니면 바꾸지 않고 false다. */
	bool SetMasterVolume(float volume);
	float GetMasterVolume() const noexcept { return masterVolume; }

	/** 재생이 끝난 인스턴스를 목록에서 제거한다. */
	void Update();

private:
	/** 발급한 묶음 하나의 상태다. */
	struct SoundGroupState
	{
		SoundGroupID id;
		// 이 묶음의 3D 재생이 쓰는 miniaudio 청취자 번호다. 0은 묶음 없는 재생과 같이 쓰는 칸이다.
		std::uint32_t listenerIndex = 0;
		bool isPaused = false;
	};

	PlayingSound* FindPlayingSound(SoundID soundID);
	/** 묶음 없음이거나 찾을 수 없으면 nullptr다. */
	const SoundGroupState* FindSoundGroup(SoundGroupID group) const;
	SoundGroupState* FindSoundGroup(SoundGroupID group);
	bool IsSoundGroupPaused(SoundGroupID group) const;
	/** 재생이 쓸 청취자 번호다. 묶음 없음이거나 찾을 수 없는 묶음이면 0이다. */
	std::uint32_t GetListenerIndex(SoundGroupID group) const;
	/** 장치가 열려 있으면 listenerIndex 청취자의 위치(cm)와 방향을 설정한다. */
	void SetListenerPoseAt(std::uint32_t listenerIndex, const Vector3& position, const Vector3& forward, const Vector3& up);

private:
	// 초기화에 성공한 엔진만 소유한다. nullptr이면 장치가 열려 있지 않다.
	std::unique_ptr<ma_engine> audioEngine;
	std::vector<std::unique_ptr<PlayingSound>> playingSounds;
	// 다음에 발급할 재생 ID다. 장치를 다시 열어도 초기화하지 않는다.
	std::uint64_t nextSoundID = 1;
	// 다음에 발급할 묶음 ID다.
	std::uint64_t nextSoundGroupID = 1;
	// 발급한 묶음이다. 몇 개뿐이라 vector로 둔다.
	std::vector<SoundGroupState> soundGroups;
	// 장치 전체 볼륨 배율이다. 장치를 다시 열어도 유지한다.
	float masterVolume = 1.0f;
};
