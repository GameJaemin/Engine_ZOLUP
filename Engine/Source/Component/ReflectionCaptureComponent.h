#pragma once

#include "Component.h"
#include "Core/Math/Vector3.h"

#include <memory>

class RenderScene;
class TextureCube;

/**
 * 상자 범위 안에서 쓰는 IBL(반사와 확산)을 원본 환경 큐브로 정한다. 한 World에 여러 개를 둘 수 있다.
 * 범위 밖과 어느 상자에도 들지 않는 곳은 SkyLightComponent의 IBL을 쓴다.
 */
class ReflectionCaptureComponent : public Component
{
public:
	/** 등록된 RenderScene에서 자신을 제거한다. */
	~ReflectionCaptureComponent() override;

	/** 소속 World의 RenderScene에 등록한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

	/** IBL을 구울 원본 큐브다. nullptr이면 이 범위는 쓰이지 않는다. */
	const std::shared_ptr<const TextureCube>& GetCubemap() const { return cubemap; }
	void SetCubemap(std::shared_ptr<const TextureCube> newCubemap);

	/** IBL 전체에 곱하는 상대 배율이다. 기본값은 1이다. 유한한 0 이상만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetIntensity() const { return intensity; }
	bool SetIntensity(float newIntensity);

	/** GameObject 원점이 중심인 로컬 상자의 반크기(cm)다. 각 축이 유한한 양수일 때만 저장하고, 아니면 false를 반환한다. */
	Vector3 GetBoxHalfExtents() const { return boxHalfExtents; }
	bool SetBoxHalfExtents(const Vector3& newHalfExtents);

	/**
	 * 월드 좌표의 점(cm)이 GameObject의 위치, 회전, 배율을 적용한 상자 안에 있는지 반환한다. 면 위의 점은 안으로 본다.
	 * GameObject나 TransformComponent가 없거나 배율이 0인 축이 있으면 false다.
	 */
	bool ContainsWorldPoint(const Vector3& worldPoint) const;

	/** 이 범위를 사용할지 설정한다. 기본값은 true다. */
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return isEnabled; }

private:
	// 비소유이며 World가 이 컴포넌트보다 오래 유지한다.
	RenderScene* registeredRenderScene = nullptr;
	std::shared_ptr<const TextureCube> cubemap;
	float intensity = 1.0f;
	Vector3 boxHalfExtents{ 500.0f, 500.0f, 500.0f };
	bool isEnabled = true;
};
