#pragma once

#include "Core/Math/Vector3.h"

#include <vector>

class StaticMeshComponent;

/**
 * 한 시점의 한 프레임 동안 장면 위에 덧그릴 디버그 도형 목록이다. 후처리를 거치지 않는다.
 * 담긴 포인터는 비소유이며 렌더링 쪽은 조회 키로만 쓰고 역참조하지 않는다.
 */
struct DebugDrawList
{
	/** 그 프레임에 실제로 그려지는 메시에만 같은 모양의 와이어를 겹친다. 와이어는 앞의 장면 물체에 가려지지 않는다. */
	struct MeshWireframe
	{
		const StaticMeshComponent* component = nullptr;
		// 선형 RGB이며 각 성분은 0부터 1이다.
		Vector3 color;
	};

	std::vector<MeshWireframe> meshWireframes;
};
