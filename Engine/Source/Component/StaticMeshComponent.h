#pragma once

#include "Component.h"
#include "Core/Math/Vector3.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

class Material;
class RenderScene;
class StaticMesh;

/**
 * 그릴 정적 메시를 공유 참조로 보관한다. 위치, 회전, 크기는 같은 객체의 TransformComponent를 따른다.
 * 재질은 메시의 재질 슬롯마다 덮어쓸 수 있다. 덮어쓰지 않은 슬롯은 메시에 지정된 재질로 그리므로, 메시를 바꾸면 그 슬롯의 재질도 바뀐다.
 * 부착 시 소속 World의 RenderScene에 추가되고 소멸 시 제거된다.
 */
class StaticMeshComponent : public Component
{
	// 생성과 소멸
public:
	StaticMeshComponent() = default;

	/** 추가된 RenderScene이 있으면 그곳에서 이 컴포넌트를 제거한다. */
	~StaticMeshComponent() override;

	// 등록
public:
	/** 소속 World의 RenderScene에 이 컴포넌트를 추가한다. GameObject::AddComponent가 호출한다. */
	void OnRegister() override;

private:
	// 소멸 시 GameObject를 거치지 않고 제거하려고 보관한다. 비소유이며 World가 이 컴포넌트보다 오래 산다.
	RenderScene* registeredRenderScene = nullptr;

	// 메시
public:
	/** 그릴 메시를 지정한다. nullptr는 그리지 않음이다. 여러 컴포넌트가 공유하므로 지정한 메시 데이터는 이후 바꾸지 않는다. */
	void SetStaticMesh(std::shared_ptr<const StaticMesh> newStaticMesh);

	/** 지정한 메시의 공유 참조를 빌려준다. 지정하지 않았으면 비어 있다. */
	const std::shared_ptr<const StaticMesh>& GetStaticMesh() const { return staticMesh; }

private:
	std::shared_ptr<const StaticMesh> staticMesh;

	// 재질
public:
	/**
	 * slotIndex번 슬롯에서 메시의 재질 대신 쓸 재질을 공유 참조로 보관한다. nullptr는 덮어쓰지 않음이며 true를 반환한다.
	 * 메시의 슬롯 수를 넘는 번호도 보관하며, 그 슬롯이 있는 메시로 바꾸면 쓰인다.
	 * 색상의 각 성분, 거칠기와 금속성은 모두 유한한 0 이상 1 이하의 값이어야 한다.
	 * 잘못된 값이 있으면 그 슬롯의 기존 덮어쓰기를 해제하고 false를 반환한다.
	 * 값은 지정할 때만 검사한다. 재질 파일을 다시 읽어 바뀐 값은 파일을 읽는 쪽이 같은 범위로 검사한다.
	 */
	bool SetMaterial(std::size_t slotIndex, std::shared_ptr<const Material> newMaterial);

	/** slotIndex번 슬롯에 덮어쓴 재질의 공유 참조를 빌려준다. 덮어쓰지 않았으면 비어 있다. 실제로 그릴 재질은 GetActiveMaterial로 얻는다. */
	const std::shared_ptr<const Material>& GetMaterial(std::size_t slotIndex) const;

	/**
	 * 슬롯 번호 순서인 덮어쓴 재질 목록을 통째로 바꾼다. 저장 파일과 Inspector의 목록 편집이 쓴다.
	 * 원소마다 SetMaterial과 같은 규칙이며, 잘못된 원소가 하나라도 있으면 그 원소를 비우고 false를 반환한다.
	 */
	bool SetMaterials(std::vector<std::shared_ptr<const Material>> newMaterials);

	/** 슬롯 번호 순서인 덮어쓴 재질 목록을 빌려준다. 끝쪽의 덮어쓰지 않은 슬롯은 목록에 없다. */
	const std::vector<std::shared_ptr<const Material>>& GetMaterials() const { return materials; }

	/** slotIndex번 슬롯을 그릴 때 쓸 재질을 빌려준다. 덮어쓴 재질이 있으면 그것을, 없으면 메시의 그 슬롯 재질을 돌려준다. 둘 다 없으면 비어 있다. */
	const std::shared_ptr<const Material>& GetActiveMaterial(std::size_t slotIndex) const;

	/** 지정한 메시의 재질 슬롯 수다. 메시가 없거나 쓸 수 없으면 0이다. */
	std::size_t GetMaterialSlotCount() const;

private:
	/** materials 끝쪽의 nullptr를 지운다. 덮어쓰기가 같으면 저장 값도 같아야 프리팹 Override 비교가 맞는다. */
	void TrimMaterials();

	// 슬롯 번호 순서인 덮어쓴 재질이다. nullptr거나 목록보다 뒤인 슬롯은 메시의 재질을 쓴다. 끝 원소는 nullptr가 아니다.
	std::vector<std::shared_ptr<const Material>> materials;

	// 털
public:
	/** 다음 털 계산에서 털끝을 쉬는 자리에 놓는다. 순간이동처럼 지난 움직임을 이어받으면 안 될 때 부른다. 털 재질이 없으면 아무 일도 없다. */
	void ResetFurSimulation();

	// 그림자
public:
	/** true면 방향광 그림자에 이 메시를 넣는다. 털 섹션도 따른다. 털을 그림자에 얼마나 넣을지는 털 재질의 shadowCast가 정한다. */
	void SetCastShadow(bool newCastShadow) { castShadow = newCastShadow; }
	bool CastsShadow() const { return castShadow; }

private:
	bool castShadow = true;

	// 외곽선
public:
	/**
	 * 이 메시를 그리는 모든 화면에서 메시 실루엣 바깥에 두를 외곽선 색이다. 선형 RGB이며 각 성분은 0부터 1이다. nullopt면 두르지 않는다. 저장하지 않는다.
	 * 처음 보는 색마다 GPU 색 데이터가 하나씩 생기고 지워지지 않으므로 고정된 색만 쓴다. 뷰포트가 넣는 외곽선(에디터 선택)이 같은 메시에 있으면 그 색이 앞선다.
	 */
	void SetOutlineColor(std::optional<Vector3> newOutlineColor) { outlineColor = newOutlineColor; }
	const std::optional<Vector3>& GetOutlineColor() const { return outlineColor; }

private:
	std::optional<Vector3> outlineColor;
};
