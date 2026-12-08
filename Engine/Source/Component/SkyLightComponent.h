#pragma once

#include "Component.h"
#include "Core/Math/Vector3.h"

#include <memory>

class RenderScene;
class TextureCube;

/** SkyLightComponent가 IBL을 만드는 재료다. 저장 값은 순서 번호이므로 순서를 바꾸지 않는다. */
enum class SkyLightSourceType
{
	Cubemap, // cubemap을 구운 환경(.ibl)
	Color,   // 모든 방향에서 같은 color가 들어오는 하늘
};

/**
 * 원본 환경 큐브 또는 단색으로 장면의 IBL(하늘빛 반사와 확산)을 정한다. 한 World에서 켜진 첫 컴포넌트를 쓴다.
 * 방향 없는 단색 환경광이 필요하면 Color 모드를 쓴다.
 */
class SkyLightComponent : public Component
{
public:
	/** 등록된 RenderScene에서 자신을 제거한다. */
	~SkyLightComponent() override;

	/** 소속 World의 RenderScene에 등록한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

	/** IBL을 cubemap과 color 중 무엇으로 만들지 정한다. 기본값은 Cubemap이다. */
	SkyLightSourceType GetSourceType() const { return sourceType; }
	void SetSourceType(SkyLightSourceType newSourceType);

	/** IBL을 구울 원본 큐브다. Cubemap 모드에서 nullptr이면 IBL을 쓰지 않는다. */
	const std::shared_ptr<const TextureCube>& GetCubemap() const { return cubemap; }
	void SetCubemap(std::shared_ptr<const TextureCube> newCubemap);

	/** Color 모드에서 모든 방향의 하늘빛 색이다(선형, intensity를 곱하기 전). 기본값은 흰색이다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	Vector3 GetColor() const { return color; }
	bool SetColor(const Vector3& newColor);

	/** IBL 전체에 곱하는 상대 배율이다. 기본값은 1이다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetIntensity() const { return intensity; }
	bool SetIntensity(float newIntensity);

	/** IBL로 사용할지 설정한다. 기본값은 true다. */
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return isEnabled; }

private:
	// 비소유이며 World가 이 컴포넌트보다 오래 유지한다.
	RenderScene* registeredRenderScene = nullptr;
	SkyLightSourceType sourceType = SkyLightSourceType::Cubemap;
	std::shared_ptr<const TextureCube> cubemap;
	Vector3 color{ 1.0f, 1.0f, 1.0f };
	float intensity = 1.0f;
	bool isEnabled = true;
};
