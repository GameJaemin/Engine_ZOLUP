#pragma once

#include "Camera/CameraViewInfo.h"
#include "CursorMode.h"
#include "Renderer/DebugDrawList.h"
#include "Renderer/SceneRenderRequest.h"

#include <unordered_set>
#include <vector>

class GameObject;
class InputState;
class TextureRenderTarget2D;
class WorldContext;

/** 뷰포트가 이번 프레임의 장면을 그리는 데 쓰는 값이다. Viewport::BuildSceneView가 프레임마다 새로 채운다. */
struct SceneView
{
	CameraViewInfo camera;

	// 0은 흑백, 1은 기본 채도다.
	float saturation = 1.0f;

	// 내장 후처리 뒤에 순서대로 실행한다.
	std::vector<PostProcessPass> postProcessPasses;

	// 이 뷰포트의 시점에만 덧그린다.
	DebugDrawList debugDraws;

	// 이 뷰포트에서만 메시를 그리지 않을 객체다. 비소유이며 같은 프레임의 렌더 제출 처리가 끝날 때까지 살아 있어야 한다.
	std::unordered_set<const GameObject*> hiddenGameObjects;
};

/** 뷰포트가 이번 프레임에 소리를 듣는 위치와 방향이다. Viewport::BuildAudioListener가 채운다. */
struct AudioListenerPose
{
	// 월드 좌표이며 단위는 cm다.
	Vector3 position;
	// forward와 up은 서로 직교하는 단위 벡터다.
	Vector3 forward{ 0.0f, 0.0f, 1.0f };
	Vector3 up{ 0.0f, 1.0f, 0.0f };
};

/** 월드 위치(cm)와 회전으로 청취 자세를 만든다. 정면은 로컬 +Z, 위는 로컬 +Y다. */
AudioListenerPose MakeAudioListenerPose(const Vector3& position, const Quaternion& rotation);

/**
 * 칸 하나의 World를 출력 대상 하나에 보여 주는 단위다. Engine::AddViewport로 넘기면 Engine이 소유한다.
 * 메인 스레드에서 사용한다.
 */
class Viewport
{
public:
	Viewport();
	virtual ~Viewport();

	Viewport(const Viewport&) = delete;
	Viewport& operator=(const Viewport&) = delete;
	Viewport(Viewport&&) = delete;
	Viewport& operator=(Viewport&&) = delete;

	/** 보여 줄 칸이다. nullptr면 아무것도 보여 주지 않는다. 칸은 이 뷰포트보다 오래 살아야 한다. */
	void SetWorldContext(WorldContext* newContext) { context = newContext; }
	WorldContext* GetWorldContext() const { return context; }

	/** 출력 대상이다. nullptr면 창의 백버퍼다. 대상은 이 뷰포트보다 오래 살아야 한다. */
	void SetRenderTarget(const TextureRenderTarget2D* newTarget) { target = newTarget; }
	const TextureRenderTarget2D* GetRenderTarget() const { return target; }

	/**
	 * 엔진이 장면을 준비할 때 프레임마다 호출한다. 그릴 값을 view에 채우고 true를 반환한다. 이번 프레임에 그리지 않으려면 false다.
	 * 기본 구현은 칸 World의 활성 카메라가 가진 시점, 채도, 후처리를 쓰고, 활성 카메라가 없거나 그 객체가 꺼져 있으면 false다.
	 */
	virtual bool BuildSceneView(SceneView& view);

	/**
	 * 엔진이 칸을 갱신하기 전에 프레임마다 호출한다. 창 입력에서 이 뷰포트의 World가 볼 입력을 gameInput에 만들고 true를 반환한다.
	 * 이번 프레임에 입력을 주지 않으려면 false다. 기본 구현은 창 입력을 그대로 준다.
	 * gameInput의 마우스 위치는 이 뷰포트 출력 대상의 픽셀 좌표여야 한다. UI 입력 판정이 이 좌표를 쓴다.
	 * 출력 대상이 창의 일부에 그려지면 재정의해서 마우스 위치를 옮긴다.
	 * 출력 대상이 창이면(렌더 타깃 없음) 엔진이 이 결과에서 위에 그려지는 ImGui가 가져간 입력을 뺀다.
	 */
	virtual bool BuildGameInput(const InputState& windowInput, InputState& gameInput);

	/**
	 * 엔진이 칸을 갱신한 뒤 프레임마다 호출한다. 이 뷰포트의 World가 소리를 들을 자세를 pose에 채우고 true를 반환한다. 주지 않으려면 false다.
	 * 기본 구현은 켜진 AudioListenerComponent를 쓰고, 없으면 BuildSceneView와 같은 조건의 활성 카메라를 쓴다. 둘 다 없으면 false다.
	 */
	virtual bool BuildAudioListener(AudioListenerPose& pose);

	/**
	 * 엔진이 OnGui 뒤 프레임마다 호출한다. 이 뷰포트가 커서 상태를 정하면 mode에 채우고 true를 반환한다.
	 * 엔진은 처음으로 true를 준 뷰포트의 값을 쓰고, 아무도 정하지 않으면 Visible로 둔다. 기본 구현은 돌아가는 칸 World의 요청을 쓴다.
	 */
	virtual bool BuildCursorMode(CursorMode& mode);

	/** 이번 프레임에 그려진 뷰포트마다 호출한다. false면 이 뷰포트에는 World의 위젯 층을 배치하지도 그리지도 않는다. 기본은 true다. */
	virtual bool ShouldDrawWidgets() const { return true; }

private:
	// 둘 다 비소유다.
	WorldContext* context = nullptr;
	const TextureRenderTarget2D* target = nullptr;
};
