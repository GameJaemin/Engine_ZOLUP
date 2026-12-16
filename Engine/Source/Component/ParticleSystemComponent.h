#pragma once

#include "Component.h"
#include "Renderer/ParticleEffect.h"
#include "WeakObjectPtr.h"

#include <memory>
#include <vector>

class RenderScene;
class TransformComponent;

/**
 * GameObject 위치에서 파티클을 뿜는 방출기다. 입자 모양과 방출 설정은 ParticleEffect 에셋이 가진다.
 */
class ParticleSystemComponent : public Component
{
	// 등록
public:
	/** 등록된 RenderScene에서 자신을 제거한다. */
	~ParticleSystemComponent() override;

	/** 소속 World의 RenderScene에 등록한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

private:
	// 비소유이며 World가 이 컴포넌트보다 오래 유지한다.
	RenderScene* registeredRenderScene = nullptr;

	// 방출
public:
	/** 방출을 시작한다. 에셋이 Burst + Once면 다음 갱신에서 한 번 터지고 스스로 비활성이 된다. */
	void Activate() { isActive = true; }
	/** 새 방출을 멈춘다. 이미 나온 입자는 수명대로 사라진다. */
	void Deactivate() { isActive = false; }
	bool IsActive() const { return isActive; }

	/** 등록될 때 Activate할지 정한다. 기본값은 true다. 저장되는 값이며 실행 중의 활성 상태는 저장하지 않는다. */
	void SetAutoActivate(bool enabled) { autoActivate = enabled; }
	bool GetAutoActivate() const { return autoActivate; }

	/** 재생할 파티클 에셋이다. 비어 있으면 아무것도 뿜지 않는다. 다른 효과로 바꾸면 처음부터 다시 시작하고, 같은 효과면 아무것도 하지 않는다. */
	void SetEffect(std::shared_ptr<const ParticleEffect> newEffect);
	const std::shared_ptr<const ParticleEffect>& GetEffect() const noexcept { return effect; }

	/** 같은 World에서 연결 방출(linkedBurstCount)이나 Pulse를 시작시키는 독립 Burst 방출기다. 삭제되면 nullptr을 돌려준다. */
	void SetBurstSource(ParticleSystemComponent* source);
	ParticleSystemComponent* GetBurstSource() const;

	/**
	 * Burst 입자가 나올 출발점 객체의 TransformComponent 목록이다. 비어 있거나 유효한 점이 없으면 이 객체 위치에서 나온다.
	 * Burst마다 점을 섞어 에셋의 burstPointSeparation 이상 떨어진 점을 고르고, 입자는 고른 점을 돌아가며 쓴다. 방출 축은 각 점의 위쪽이다.
	 */
	void SetBurstPoints(std::vector<TransformComponent*> newPoints);
	/** 출발점 목록을 복사해 준다. 비어 있거나 점 객체가 삭제된 칸은 nullptr다. */
	std::vector<TransformComponent*> GetBurstPoints() const;
	/** 복사하지 않고 읽는 출발점 목록이다. 칸의 Get이 nullptr면 건너뛴다. */
	const std::vector<WeakObjectPtr<TransformComponent>>& GetBurstPointReferences() const noexcept { return burstPoints; }

	/** RenderScene이 GPU 입자의 수평 충돌 평면 높이로 참조할 Transform이다. 월드 Y만 사용한다. */
	void SetFloorBouncePlane(TransformComponent* plane);
	TransformComponent* GetFloorBouncePlane() const;

	/** 접촉마다 되돌리는 수직 속도의 비율(0~1)이다. 0이면 닿자마자 바닥에 눕는다. 범위 밖이면 false다. */
	bool SetFloorBounceRestitution(float restitution);
	float GetFloorBounceRestitution() const { return floorBounceRestitution; }

	/** 바닥에 누운 입자의 수평 속도가 초당 줄어드는 비율(0 이상, drag와 같은 방식)이다. 0이면 마찰이 없다. 범위 밖이면 false다. */
	bool SetFloorBounceFriction(float friction);
	float GetFloorBounceFriction() const { return floorBounceFriction; }

	/** 켜면 방전 시작 때 같은 객체의 AudioComponent로 3D 일회음을 재생한다. */
	void SetPlayAudioOnBurst(bool enabled) { playAudioOnBurst = enabled; }
	bool GetPlayAudioOnBurst() const { return playAudioOnBurst; }

	/** RenderScene이 확정한 Burst당 한 번 호출한다. 플레이 월드에서만 들린다. */
	void PlayBurstAudio();

private:
	bool autoActivate = true;
	// OnRegister에서 autoActivate로 정한다. Once Burst는 RenderScene이 터뜨린 뒤 false로 바꾼다.
	bool isActive = false;
	bool playAudioOnBurst = false;
	// 같은 파일을 쓰는 방출기끼리 AssetManager가 캐시한 같은 에셋을 공유한다.
	std::shared_ptr<const ParticleEffect> effect;
	WeakObjectPtr<ParticleSystemComponent> burstSource;
	// 비소유이며 점 객체가 삭제되면 그 칸의 Get이 nullptr다.
	std::vector<WeakObjectPtr<TransformComponent>> burstPoints;
	WeakObjectPtr<TransformComponent> floorBouncePlane;
	float floorBounceRestitution = 0.3f;
	float floorBounceFriction = 0.0f;
};
