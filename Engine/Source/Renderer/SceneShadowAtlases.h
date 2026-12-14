#pragma once

#include "DataHub_Interface.h"

/**
 * 렌더러 전체가 함께 쓰는 그림자 깊이 텍스처다. DataHub가 소유하며 Engine이 하나만 만들어 모든 장면에 넘긴다.
 * 크기와 칸 배치는 RenderScene::CreateShadowAtlases가 정한다.
 */
struct SceneShadowAtlases
{
	Hakko::DataHub::ShadowAtlas directional;
	// 털 몸통 그림자와 로컬 조명 그림자가 칸을 나눠 쓴다. 셰이더는 레이어마다 로컬 그림자 텍스처를 한 장만 읽는다.
	Hakko::DataHub::ShadowAtlas local;
};
