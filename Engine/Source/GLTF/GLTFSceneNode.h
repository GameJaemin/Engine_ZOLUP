#pragma once

#include "Core/Math/Transform.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

/**
 * glTF 노드 하나를 엔진 좌표계(왼손, cm)로 바꾼 배치 정보다.
 * 배치표의 번호는 glTF nodes 번호와 같다.
 */
struct GLTFSceneNode
{
	// 부모 노드의 배치표 번호. 없으면 최상위 노드다.
	std::optional<std::size_t> parent;
	// 자식 노드들의 배치표 번호. 부모 번호와 같은 관계를 반대 방향으로 담는다.
	std::vector<std::size_t> children;
	// 그릴 glTF meshes 번호. 없으면 메시 없이 위치만 갖는 노드다.
	std::optional<std::size_t> mesh;
	// 메시를 휘게 할 skins 번호. 있으면 mesh도 있다.
	std::optional<std::size_t> skin;
	// 부모 기준 위치, 회전, 크기. 최상위 노드는 파일 원점 기준이다.
	Transform localTransform;
	// 사람이 보기 위한 이름
	std::string name;
	// 파일 안에서 이 노드를 가리키는 하위 이름이다(Paths::MakeSubAssetNames). 노드끼리 겹치지 않는다.
	std::string subAssetName;
};
