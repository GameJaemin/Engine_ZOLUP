#pragma once

#include "WeakObjectPtr.h"

#include <memory>

class Engine;
class SkyboxComponent;
class SubViewport;
class World;
class WorldContext;

/**
 * 편집 창 하나의 미리보기 장면이다. 갱신하지 않는 Inactive World를 담은 칸과 그 칸을 그리는 뷰포트를 엔진에 등록한다.
 * 칸과 뷰포트는 Engine이 소유하며 Engine이 이 객체보다 오래 산다.
 */
class PreviewScene
{
public:
	/** 칸을 만들고 viewport를 그 칸에 붙여 엔진에 넘긴다. OnInitialize에서 한 번 부른다. */
	void Initialize(Engine& engine, std::unique_ptr<SubViewport> viewport);

	/** DataHub 종료 전에 렌더 타깃 해제를 요청한다. Initialize 전이면 아무것도 하지 않는다. */
	void Shutdown();

	/** 미리보기 대상을 놓을 World다. Initialize 전이나 엔진이 World를 내린 뒤에는 nullptr이다. */
	World* GetWorld() const;

	/** 방향광과 엔진 HDR 하늘(Skybox, SkyLight)을 놓는다. 두 번째 호출부터는 아무것도 하지 않는다. */
	void AddDefaultEnvironment();

	/** 기본 환경의 Skybox를 켜거나 끈다. SkyLight(조명)는 그대로다. 하늘이 없으면 아무것도 하지 않는다. */
	void SetSkyVisible(bool visible);

	/** 기본 환경의 Skybox가 있고 켜져 있으면 true다. */
	bool IsSkyVisible() const;

private:
	// 둘 다 Engine이 소유한다. Initialize 전에는 nullptr이다.
	WorldContext* context = nullptr;
	SubViewport* viewport = nullptr;
	bool hasDefaultEnvironment = false;
	// AddDefaultEnvironment가 하늘을 읽었을 때만 채운다. World가 내려가면 Get이 nullptr다.
	WeakObjectPtr<SkyboxComponent> defaultSkybox;
};
