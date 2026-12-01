#pragma once

#include "Component.h"

#include <memory>

class RenderScene;
class TextureCube;

/**
 * 원본 환경 큐브로 장면의 IBL(하늘빛 반사와 확산)을 정한다. 한 World에서 켜진 첫 컴포넌트를 쓴다.
 * AmbientLightComponent와 함께 켜면 주변광이 두 번 더해진다.
 */
class SkyLightComponent : public Component
{
public:
	/** 등록된 RenderScene에서 자신을 제거한다. */
	~SkyLightComponent() override;

	/** 소속 World의 RenderScene에 등록한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

	/** IBL을 구울 원본 큐브다. nullptr이면 IBL을 쓰지 않는다. */
	const std::shared_ptr<const TextureCube>& GetCubemap() const { return cubemap; }
	void SetCubemap(std::shared_ptr<const TextureCube> newCubemap);

	/** IBL 전체에 곱하는 상대 배율이다. 기본값은 1이다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetIntensity() const { return intensity; }
	bool SetIntensity(float newIntensity);

	/** IBL로 사용할지 설정한다. 기본값은 true다. */
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return isEnabled; }

private:
	// 비소유이며 World가 이 컴포넌트보다 오래 유지한다.
	RenderScene* registeredRenderScene = nullptr;
	std::shared_ptr<const TextureCube> cubemap;
	float intensity = 1.0f;
	bool isEnabled = true;
};
