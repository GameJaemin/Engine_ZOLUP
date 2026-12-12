#pragma once

#include "Core/Math/Vector3.h"
#include "ObjectID.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

class World;

/** 외곽선 모양이다. 상호작용 안내 UI의 색 상태와 짝을 이룬다 (v5 4.8). */
enum class InteractionHighlightStyle
{
	// 표시 반경 안이지만 아직 쓸 수 없는 대상이다. 안내는 어두운 회색이다.
	Preview,
	// 지금 T로 쓸 수 있는 대상이다. 안내는 흰색이다.
	Active,
	// 쓸 수 있는 거리지만 잠겨 있어 눌러도 동작하지 않는 대상이다. 안내는 회색이다.
	Locked,
};

/** 외곽선을 두를 오브젝트 하나와 그 모양이다. */
struct InteractionHighlightTarget
{
	ObjectID root;
	InteractionHighlightStyle style = InteractionHighlightStyle::Active;
};

/**
 * 게임 오브젝트와 그 모든 자손의 메시에 외곽선을 두르는 요청을 모은다.
 * 요청은 owner(요청한 시스템의 이름)마다 하나이며 Hide할 때까지 유지된다. 상호작용 안내, 튜토리얼 등 여러 시스템이 서로의 요청을 지우지 않고 쓸 수 있다.
 * 오브젝트는 ObjectID로만 기억하고 메시는 Apply할 때 World에서 찾는다. 그래서 요청한 오브젝트가 그사이 사라져도 안전하며 그 요청은 두르지 않는다.
 * Apply가 칠한 오브젝트 아래 메시의 외곽선 색(StaticMeshComponent::SetOutlineColor)은 이 클래스가 관리한다. 다른 코드가 같은 메시의 색을 바꾸지 않는다.
 * 메인 스레드에서 사용한다.
 */
class InteractionHighlight
{
public:
	/** owner의 외곽선 대상을 root와 style로 바꾼다. root가 무효 ID면 Hide(owner)와 같다. */
	void Show(const std::string& owner, const ObjectID& root, InteractionHighlightStyle style);
	/** owner의 외곽선을 끈다. 요청이 없으면 아무것도 하지 않는다. */
	void Hide(const std::string& owner);
	/** 모든 owner의 외곽선을 끈다. 플레이를 다시 시작하거나 World를 바꿀 때 쓴다. */
	void HideAll();
	/** owner가 지금 요청한 대상이다. 요청이 없으면 nullptr이다. 반환한 포인터는 다음 Show/Hide 호출 전까지만 유효하다. */
	const InteractionHighlightTarget* Find(const std::string& owner) const;

	/**
	 * 지난 Apply에서 칠한 메시의 외곽선을 지우고, world에서 요청한 오브젝트와 자손의 메시에 외곽선 색을 넣는다. 칠한 메시 수를 반환한다.
	 * Show, Hide, HideAll 뒤에 불러야 화면에 반영된다. 같은 메시를 여러 owner가 요청하면 owner 이름순으로 뒤의 색이 이긴다.
	 * World를 놓기 전에 HideAll 뒤 Apply를 불러 남은 색을 지운다.
	 */
	std::size_t Apply(World& world);

	/**
	 * style의 외곽선 색이다. 선형 RGB이며 각 성분은 0부터 1이다.
	 * 엔진은 처음 보는 색마다 GPU 색 데이터를 하나씩 만들고 지우지 않으므로 고정된 색만 쓴다. 매 프레임 바뀌는 색(깜빡임 등)을 만들지 않는다.
	 */
	static Vector3 GetColor(InteractionHighlightStyle style);

private:
	std::map<std::string, InteractionHighlightTarget> targets;
	// 지난 Apply에서 칠한 오브젝트다. 다음 Apply가 이 오브젝트 아래 메시의 색을 지운다.
	std::vector<ObjectID> paintedRoots;
};
