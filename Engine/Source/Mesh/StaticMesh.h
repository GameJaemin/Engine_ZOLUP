#pragma once

#include "Asset.h"
#include "Core/Math/AABB.h"
#include "Mesh/MeshVertex.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class Material;

/** 한 재질로 그리는 인덱스 구간이다. 렌더러의 SubMesh 하나이며, 렌더러 요청의 subMeshId는 섹션 번호다. */
struct StaticMeshSection
{
	// StaticMesh::indices 안의 시작 위치다.
	std::uint32_t firstIndex = 0;
	// 3의 배수다.
	std::uint32_t indexCount = 0;
	// 재질 슬롯 번호다. StaticMesh::GetMaterialSlotCount()보다 작다.
	std::uint32_t materialIndex = 0;
};

/** 스킨 메시에서 뼈 하나가 움직이는 정점(가중치가 0보다 큰 정점)을 감싸는 메시 좌표 상자(cm)다. */
struct StaticMeshJointBounds
{
	// SkinWeights::joints와 같은 번호, 즉 메시를 쓰는 스킨의 joints 배열 번호다.
	std::uint16_t joint = 0;
	AABB bounds;
};

/**
 * 이름과 경로 및 CPU 정점과 인덱스 배열을 소유하는 정적 메시 에셋이다. 인덱스 3개가 삼각형 하나이며,
 * 바깥에서 볼 때 시계 방향으로 감긴 면이 앞면이다. GPU 자원은 소유하지 않는다.
 * 스킨 메시면 정점별 뼈 가중치(skinWeights)도 가진다. 어느 스킨의 뼈인지는 메시가 아니라 메시를 쓰는 노드가 정한다.
 * 섹션마다 재질 슬롯 하나를 쓰며, 슬롯의 재질(materials)은 이 메시를 쓰는 컴포넌트가 그 슬롯을 덮어쓰지 않았을 때 쓰인다.
 */
class StaticMesh : public Asset
{
public:
	/**
	 * UTF-8 표시 이름과 저장소 루트 기준 상대 경로를 받는다. 파일 없이 생성하면 빈 경로를 사용한다.
	 * 파일 안의 여러 메시 중 하나면 경로 뒤에 "|하위이름"이 붙는다.
	 */
	StaticMesh(std::string newName, std::string newPath);

	/** 그릴 섹션 수다. sections가 비어 있으면 인덱스 전체를 섹션 하나로 보아 1이다. */
	std::size_t GetSectionCount() const;

	/** sectionIndex번 섹션이다. sections가 비어 있으면 인덱스 전체이며 슬롯 0을 쓴다. sectionIndex는 GetSectionCount()보다 작아야 한다. */
	StaticMeshSection GetSection(std::size_t sectionIndex) const;

	/** 재질 슬롯 수다. 코드로 만든 메시처럼 materials가 비어 있어도 슬롯 0은 있으므로 1 이상이다. */
	std::size_t GetMaterialSlotCount() const;

	/** 모든 정점 위치를 감싸는 로컬 경계 상자(cm)를 계산해 반환한다. 정점이 없으면 크기 0인 원점 상자다. 호출마다 정점 전체를 읽는다. */
	AABB CalculateLocalBounds() const;

	/**
	 * 가중치가 0보다 큰 정점이 있는 뼈마다 그 정점들을 감싸는 상자(cm)를 뼈 번호 순서로 계산해 반환한다.
	 * 스킨 메시가 아니면 비어 있다. 호출마다 정점 전체를 읽는다.
	 */
	std::vector<StaticMeshJointBounds> CalculateJointBounds() const;

public:
	std::vector<MeshVertex> vertices;
	// 각 값은 vertices 전체 기준 요소 번호다. 섹션이 나뉘어도 번호는 섹션마다 다시 세지 않는다.
	std::vector<std::uint32_t> indices;
	// 비어 있으면 스킨이 없는 메시다. 있으면 vertices와 같은 개수와 순서다.
	std::vector<SkinWeights> skinWeights;
	// 인덱스 순서대로 이어진 구간이다. 비어 있으면 인덱스 전체가 섹션 하나다.
	std::vector<StaticMeshSection> sections;
	// 슬롯 번호 순서인, 파일에서 이 메시에 지정된 재질이다. 다른 메시와 같은 객체를 공유할 수 있다.
	// 코드로 만든 메시처럼 재질 정보가 없으면 비어 있거나 원소가 nullptr이다.
	std::vector<std::shared_ptr<const Material>> materials;
};
