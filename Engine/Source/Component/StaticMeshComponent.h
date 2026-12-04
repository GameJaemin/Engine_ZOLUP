#pragma once

#include "Component.h"

#include <memory>

class Material;
class RenderScene;
class StaticMesh;

/**
 * 그릴 정적 메시를 공유 참조로 보관한다. 위치, 회전, 크기는 같은 객체의 TransformComponent를 따른다.
 * 재질을 덮어쓰지 않으면 메시에 지정된 재질로 그리므로, 메시를 바꾸면 재질도 그 메시의 재질로 바뀐다.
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
	 * 메시의 재질 대신 쓸 재질을 공유 참조로 보관한다. nullptr는 덮어쓰지 않음이며 true를 반환한다.
	 * 색상의 각 성분, 거칠기와 금속성은 모두 유한한 0 이상 1 이하의 값이어야 한다.
	 * 잘못된 값이 있으면 기존 덮어쓰기를 해제하고 false를 반환한다.
	 * 값은 지정할 때만 검사한다. 재질 파일을 다시 읽어 바뀐 값은 파일을 읽는 쪽이 같은 범위로 검사한다.
	 */
	bool SetMaterial(std::shared_ptr<const Material> newMaterial);

	/** 덮어쓴 재질의 공유 참조를 빌려준다. 덮어쓰지 않았으면 비어 있다. 실제로 그릴 재질은 GetActiveMaterial로 얻는다. */
	const std::shared_ptr<const Material>& GetMaterial() const { return material; }

	/** 그릴 때 쓸 재질을 빌려준다. 덮어쓴 재질이 있으면 그것을, 없으면 메시의 재질을 돌려준다. 둘 다 없으면 비어 있다. */
	const std::shared_ptr<const Material>& GetActiveMaterial() const;

private:
	// 덮어쓴 재질이다. nullptr면 메시의 재질을 쓴다.
	std::shared_ptr<const Material> material;
};
