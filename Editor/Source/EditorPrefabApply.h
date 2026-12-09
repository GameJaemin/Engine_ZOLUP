#pragma once

#include "Component/PrefabInstanceComponent.h"
#include "GameObject.h"
#include "Prefab/Prefab.h"

// Hierarchy 메뉴와 Inspector 버튼이 같은 문구를 쓰도록 모아 둔다.
inline constexpr const char* PrefabInsideInstanceTooltip = "다른 프리팹 인스턴스 안에 있습니다. 바깥쪽 프리팹 연결부터 해제하세요.";
inline constexpr const char* PrefabApplyTooltip = "이 인스턴스의 지금 상태로 프리팹 파일을 덮어씁니다. 다른 인스턴스의 개별 설정은 유지됩니다.";

/** 인스턴스 루트 root를 프리팹에 적용할 수 있으면 nullptr를, 막히면 그 이유를 툴팁 문구로 반환한다. root에는 PrefabInstanceComponent가 있어야 한다. */
inline const char* GetPrefabApplyBlockReason(const GameObject& root, AssetManager& assets)
{
	// 다른 인스턴스 안쪽의 루트는 바깥을 먼저 풀어야 하고, 모델 원본은 파일이 망가지므로 막는다.
	if (IsInsidePrefabInstance(root, assets)) { return PrefabInsideInstanceTooltip; }
	if (IsModelPrefabPath(root.GetComponent<PrefabInstanceComponent>()->GetPrefabPath())) { return "모델 원본에는 적용할 수 없습니다."; }
	return nullptr;
}
