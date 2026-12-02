#pragma once

#include "Asset.h"
#include "Mesh/MeshVertex.h"

#include <cstdint>
#include <memory>
#include <vector>

class Material;

/**
 * 이름과 경로 및 CPU 정점과 인덱스 배열을 소유하는 정적 메시 에셋이다. 인덱스 3개가 삼각형 하나이며,
 * 바깥에서 볼 때 시계 방향으로 감긴 면이 앞면이다. GPU 자원은 소유하지 않는다.
 * 스킨 메시면 정점별 뼈 가중치(skinWeights)도 가진다. 어느 스킨의 뼈인지는 메시가 아니라 메시를 쓰는 노드가 정한다.
 * 메시에 지정된 재질(material)은 이 메시를 쓰는 컴포넌트가 재질을 덮어쓰지 않았을 때 쓰인다.
 */
class StaticMesh : public Asset
{
public:
	/**
	 * UTF-8 표시 이름과 저장소 루트 기준 상대 경로를 받는다. 파일 없이 생성하면 빈 경로를 사용한다.
	 * 파일 안의 여러 메시 중 하나면 경로 뒤에 "|하위이름"이 붙는다.
	 */
	StaticMesh(std::string newName, std::string newPath);

public:
	std::vector<MeshVertex> vertices;
	// 각 값은 vertices의 요소 번호다.
	std::vector<std::uint32_t> indices;
	// 비어 있으면 스킨이 없는 메시다. 있으면 vertices와 같은 개수와 순서다.
	std::vector<SkinWeights> skinWeights;
	// 파일에서 이 메시에 지정된 재질이다. 다른 메시와 같은 객체를 공유할 수 있다. 코드로 만든 메시처럼 재질 정보가 없으면 nullptr이다.
	std::shared_ptr<const Material> material;
};
