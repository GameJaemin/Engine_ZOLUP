#pragma once

#include "Core/Math/Vector3.h"
#include "SubViewport.h"

#include <string>

class InputState;
struct AABB;

/**
 * 에셋 편집 창의 미리보기 World를 렌더 타깃에 그린다. 원점을 바라보며 둘레를 도는 카메라를 쓴다.
 * Engine::AddViewport로 넘겨 엔진이 소유하고, 편집 창이 빌려 쓴다.
 */
class AssetPreviewViewport final : public SubViewport
{
public:
	/** newRenderTargetName은 렌더러 등록 이름이라 미리보기마다 달라야 한다. */
	explicit AssetPreviewViewport(std::wstring newRenderTargetName);

	/** 보기만 하므로 게임 입력을 주지 않는다. 카메라 조작은 편집 창이 Orbit, Zoom으로 한다. */
	bool BuildGameInput(const InputState& windowInput, InputState& gameInput) override;

	/** 미리보기 World에는 위젯 층이 없다. */
	bool ShouldDrawWidgets() const override { return false; }

	/** 끈 거리(픽셀)만큼 원점 둘레를 돈다. 위아래는 MinPitchDegrees에서 MaxPitchDegrees 사이로 막는다. */
	void Orbit(float deltaX, float deltaY);

	/** 휠 칸 수만큼 다가가거나(양수) 물러난다(음수). 거리는 맞춘 거리에 MinZoomRatio와 MaxZoomRatio를 곱한 범위로 막는다. */
	void Zoom(float wheelSteps);

	/**
	 * bounds(cm)를 감싸는 구가 화면에 여유 있게 들어오는 거리로 옮기고, 휠로 바꿀 수 있는 범위도 그 거리에 맞춘다. 방향은 유지한다.
	 * 크기만 쓰므로 대상의 가운데를 원점에 두는 것은 부르는 쪽이 한다.
	 */
	void FrameBounds(const AABB& bounds);

	/** 미리보기 World에 켜진 Skybox가 없을 때의 배경 색(RGB, 0~1)이다. */
	const Vector3& GetBackgroundColor() const { return backgroundColor; }
	void SetBackgroundColor(const Vector3& newColor) { backgroundColor = newColor; }

	static constexpr float MinPitchDegrees = -89.0f;
	static constexpr float MaxPitchDegrees = 89.0f;
	// 휠로 다가가고 물러날 수 있는 거리를 맞춘 거리에 대한 비율로 정한다.
	static constexpr float MinZoomRatio = 0.25f;
	static constexpr float MaxZoomRatio = 8.0f;

protected:
	/** 원점을 바라보는 궤도 카메라로 그린다. */
	bool BuildVisibleSceneView(SceneView& view) override;

private:
	// 도 단위다. 양수 pitch는 위에서 내려다본다.
	float yawDegrees = 30.0f;
	float pitchDegrees = 20.0f;
	// 원점까지의 거리이며 단위는 cm다.
	float distance = 250.0f;
	// Zoom이 distance를 막는 범위(cm)다. FrameBounds 전에는 처음 거리 250cm에 비율을 곱한 값이다.
	float minDistance = 250.0f * MinZoomRatio;
	float maxDistance = 250.0f * MaxZoomRatio;
	// Unreal 미리보기의 기본 EnvironmentColor와 같은 회색이다.
	Vector3 backgroundColor = { 0.2f, 0.2f, 0.2f };
};
