#pragma once

#include "Asset.h"
#include "Core/Math/TransformCurve.h"

#include <cstddef>
#include <string>
#include <vector>

/** 노드 하나의 키 목록이다. */
struct AnimationNodeTrack
{
	// 값을 바꿀 노드의 glTF nodes 번호. 이 클립을 불러온 파일 안의 번호(GLTFModel::sceneNodes)다.
	std::size_t node = 0;
	// 그 노드의 이름(원본 파일 노드 이름의 사본, 에셋이라 바뀌지 않음). AnimationComponent는 이 이름으로 재생할 모델의 노드에 연결한다.
	std::string nodeName;
	// 키 시각은 0 이상이며, 값은 부모 기준이고 엔진 좌표계(왼손, cm)다.
	TransformCurve curve;
};

/**
 * glTF animation 하나를 엔진 좌표계(왼손, cm)로 바꾼 클립이다. 재생할 Model과는 트랙의 노드 이름으로 연결하므로, 다른 파일의 Model에도 쓸 수 있다.
 * 시각 0부터 duration까지 재생하며, 첫 키보다 앞이나 마지막 키보다 뒤에서는 가장 가까운 키의 값을 쓴다.
 */
class AnimationClip : public Asset
{
public:
	/** UTF-8 표시 이름과 저장소 루트 기준 상대 경로를 받는다. 경로는 "파일경로|하위이름" 모양이거나 비어 있다. */
	AnimationClip(std::string newName, std::string newPath);

public:
	// 애니메이션이 있는 노드마다 하나다. 같은 node를 가진 트랙은 둘 이상 없다.
	std::vector<AnimationNodeTrack> tracks;
	// 클립 길이(초). 모든 트랙 마지막 키 시각 중 가장 큰 값이다.
	float duration = 0.0f;
};
