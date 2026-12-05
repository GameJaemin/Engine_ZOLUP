#pragma once

#include "PrototypeMapComponent.h"
#include "Component/CameraComponent.h"
#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "Viewport.h"
#include "World.h"
#include "WorldContext.h"

/** 기본 Viewport 탭이 숨겨졌을 때 캡처 요청만 전달한다. 편집기 내부 상태에는 접근하지 않는다. */
class PrototypeMapViewport final : public Viewport
{
public:
	PrototypeMapViewport()
	{
		// 렌더 요청을 담는 빈 칸이다. Play World를 소유하거나 복제하지 않고 갱신에도 등록하지 않는다.
		relayContext.SetWorld(std::make_unique<World>());
		relayContext.SetRunning(false);
		SetWorldContext(&relayContext);
	}

	void ClearCaptures()
	{
		RenderScene& relay = relayContext.GetWorld()->GetRenderScene();
		for (SceneCapture2DComponent* capture : captures)
		{
			// 원본 월드가 Stop으로 파괴된 뒤에도 주소값만 제거하며 원본을 역참조하지 않는다.
			relay.RemoveSceneCaptureComponent(capture);
		}
		captures.clear();
	}

	bool BuildSceneView(SceneView& view) override
	{
		ClearCaptures();
		if (!PrototypeMap::active || !PrototypeMap::active->IsReady()) { return false; }
		GameObject* owner = PrototypeMap::active->GetGameObject();
		const CameraComponent* camera = owner->GetComponent<CameraComponent>();
		if (!camera || !camera->GetCameraViewInfo(view.camera)) { return false; }

		// 각 캡처의 공개 BuildRenderRequest가 원래 Play World의 렌더 씬과 타깃을 그대로 사용한다.
		RenderScene& relay = relayContext.GetWorld()->GetRenderScene();
		for (const std::unique_ptr<GameObject>& object : owner->GetWorld().GetGameObjects())
		{
			if (SceneCapture2DComponent* capture = object->GetComponent<SceneCapture2DComponent>())
			{
				captures.push_back(capture);
				relay.AddSceneCaptureComponent(capture);
			}
		}
		return true;
	}

	bool BuildGameInput(const InputState&, InputState&) override { return false; }

private:
	WorldContext relayContext;
	std::vector<SceneCapture2DComponent*> captures;
};
