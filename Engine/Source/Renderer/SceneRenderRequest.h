#pragma once

#include "Camera/CameraViewInfo.h"
#include "Core/Math/Vector3.h"
#include "Renderer/DebugDrawList.h"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

class GameObject;
class RenderScene;
class TextureRenderTarget2D;

// 후처리 하나에 넘길 수 있는 값의 최대 개수다. 렌더러의 액션 데이터 칸 수와 같다.
inline constexpr std::size_t MaxPostProcessParameters = 64;

/** 내장 후처리(톤맵, FXAA) 뒤에 실행할 화면 전체 후처리 하나다. */
struct PostProcessPass
{
	// 저장소 루트 기준 픽셀 셰이더 경로다. 셰이더는 g_SR0으로 이전 결과를, g_SR8로 장면 깊이를 읽고 결과 색 하나를 출력한다.
	std::string shaderPath;

	// 셰이더의 ACTION_DATA_CB에 앞에서부터 순서대로 들어간다. 최대 MaxPostProcessParameters개다.
	std::vector<float> parameters;
};

/** 장면을 그리는 방식이다. 둘 중 하나만 고른다. */
enum class SceneViewMode
{
	Lit,
	// 조명, 그림자, 안개, 톤맵 곡선과 사용자 후처리 없이 기본 색과 발광만 그린다. 확인용이다.
	// 털 셸은 털 색과 민둥 자리 기본 색만 그린다. 셰이더를 직접 지정한 재질과 파티클은 Lit과 같게 그린다.
	Unlit
};

/** 한 시점으로 장면을 그리는 데 쓰는 값이다. 뷰포트와 장면 캡처가 프레임마다 채우고 RenderScene이 읽는다. */
struct SceneView
{
	CameraViewInfo camera;

	SceneViewMode viewMode = SceneViewMode::Lit;

	// 0은 흑백, 1은 기본 채도다.
	float saturation = 1.0f;

	// true면 DisplaySettings의 밝기 감마를 적용한다. 게임 카메라 시점과 장면 캡처만 켜고, 에디터 카메라와 미리보기는 원래 색으로 둔다.
	bool usesDisplayGamma = false;

	// 내장 후처리 뒤에 순서대로 실행한다. 비어 있으면 추가 후처리가 없다.
	std::vector<PostProcessPass> postProcessPasses;

	// 이 시점에만 덧그린다. 비어 있으면 디버그 그리기가 없다.
	DebugDrawList debugDraws;

	// 이 시점에서만 메시를 그리지 않을 객체다. 비소유이며 같은 프레임의 렌더 제출 처리가 끝날 때까지 살아 있어야 한다.
	std::unordered_set<const GameObject*> hiddenGameObjects;

	// true면 털 섹션을 조명 없이 털 마스크 값(흰색 = 털, 검은색 = 털 없음)으로 그린다. 확인용이다.
	bool showFurMask = false;

	// 켜진 Skybox가 없을 때 배경을 채우는 색(RGB, 0~1)이다.
	Vector3 backgroundColor = { 0.3f, 0.05f, 0.1f };
};

/** 이번 프레임에 그릴 장면, 출력 대상 및 그 시점의 값이다. */
struct SceneRenderRequest
{
	// 같은 프레임의 렌더 제출 처리가 끝날 때까지 빌린다.
	std::reference_wrapper<RenderScene> scene;

	// nullptr면 백버퍼다. 지정한 객체는 렌더 제출 처리가 끝날 때까지 빌린다.
	const TextureRenderTarget2D* target = nullptr;

	// 요청을 만들 때의 값을 복사하거나 옮겨 받는다.
	SceneView view;
};
