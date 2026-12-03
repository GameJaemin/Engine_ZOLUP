#pragma once

#include "Component.h"
#include "Core/Math/Vector3.h"

class RenderScene;

/**
 * 장면에 높이에 따라 옅어지는 안개를 깐다. 한 World에서 켜진 첫 컴포넌트를 쓴다.
 */
class ExponentialHeightFogComponent : public Component
{
public:
	/** 등록된 RenderScene에서 자신을 제거한다. */
	~ExponentialHeightFogComponent() override;

	/** 소속 World의 RenderScene에 등록한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

	/** 안개로 사용할지 설정한다. 기본값은 true다. */
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return isEnabled; }

	/** 선형 RGB 값이다. 모든 성분이 유한한 0 이상일 때만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	Vector3 GetColor() const { return color; }
	bool SetColor(const Vector3& newColor);

	/** 기준 높이에서의 밀도다. 0이면 안개가 없다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetDensity() const { return density; }
	bool SetDensity(float newDensity);

	/** 높이에 따라 옅어지는 정도다. 클수록 바닥에 깔린다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetHeightFalloff() const { return heightFalloff; }
	bool SetHeightFalloff(float newHeightFalloff);

	/** 밀도의 기준이 되는 월드 Y 높이이며 단위는 cm다. 유한한 값만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetBaseHeight() const { return baseHeight; }
	bool SetBaseHeight(float newBaseHeight);

	/** 카메라에서 이 거리(cm)까지는 안개가 없다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetStartDistance() const { return startDistance; }
	bool SetStartDistance(float newStartDistance);

	/** 카메라에서 이 거리(cm) 너머는 안개가 없다. 0이면 끝이 없다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetCutoffDistance() const { return cutoffDistance; }
	bool SetCutoffDistance(float newCutoffDistance);

	/** 안개가 화면을 덮는 최대치다. 0 이상 1 이하만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetMaxOpacity() const { return maxOpacity; }
	bool SetMaxOpacity(float newMaxOpacity);

private:
	// 비소유이며 World가 이 컴포넌트보다 오래 유지한다.
	RenderScene* registeredRenderScene = nullptr;
	bool isEnabled = true;
	Vector3 color = { 0.5f, 0.6f, 0.7f };
	// density와 heightFalloff는 Inspector에서 다루기 쉬운 크기로 저장한다. RenderScene이 cm당 값으로 바꿔 보낸다.
	float density = 0.02f;
	float heightFalloff = 0.2f;
	float baseHeight = 0.0f;
	float startDistance = 0.0f;
	float cutoffDistance = 0.0f;
	float maxOpacity = 1.0f;
};
