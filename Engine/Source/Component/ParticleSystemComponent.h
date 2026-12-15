#pragma once

#include "Component.h"
#include "Renderer/ParticleEffect.h"
#include "WeakObjectPtr.h"

#include <memory>

class RenderScene;

/**
 * GameObject 위치에서 파티클을 뿜는 방출기다. 동작 값은 ParticleEffect 에셋이 가진다.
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
	/** 새 파티클을 내보낼지 정한다. 기본값은 true다. */
	void SetEmitting(bool emitting);
	bool IsEmitting() const { return isEmitting; }

	/** 재생할 파티클 에셋이다. 비어 있으면 아무것도 뿜지 않는다. 다른 효과로 바꾸면 처음부터 다시 시작하고, 같은 효과면 아무것도 하지 않는다. */
	void SetEffect(std::shared_ptr<const ParticleEffect> newEffect);
	const std::shared_ptr<const ParticleEffect>& GetEffect() const noexcept { return effect; }

	/** 같은 World에서 연결 방출(linkedBurstCount)을 시작시키는 독립 Burst 방출기다. 삭제되면 nullptr을 돌려준다. */
	void SetBurstSource(ParticleSystemComponent* source);
	ParticleSystemComponent* GetBurstSource() const;

	/** 켜면 방전 시작 때 같은 객체의 AudioComponent로 3D 일회음을 재생한다. */
	void SetPlayAudioOnBurst(bool enabled) { playAudioOnBurst = enabled; }
	bool GetPlayAudioOnBurst() const { return playAudioOnBurst; }

	/** RenderScene이 확정한 Burst당 한 번 호출한다. 플레이 월드에서만 들린다. */
	void PlayBurstAudio();

private:
	bool isEmitting = true;
	bool playAudioOnBurst = false;
	// 같은 파일을 쓰는 방출기끼리 AssetManager가 캐시한 같은 에셋을 공유한다.
	std::shared_ptr<const ParticleEffect> effect;
	WeakObjectPtr<ParticleSystemComponent> burstSource;
};
