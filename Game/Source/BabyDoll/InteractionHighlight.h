#pragma once

#include "Core/Math/Vector3.h"
#include "ObjectID.h"

#include <cstddef>
#include <map>
#include <string>

struct DebugDrawList;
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
 * 오브젝트는 ObjectID로만 기억하고 메시는 그릴 때(AppendTo) World에서 찾는다. 그래서 요청한 오브젝트가 그사이 사라져도 안전하며 그 요청은 그리지 않는다.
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
	 * world에서 요청한 오브젝트와 자손의 StaticMeshComponent를 찾아 debugDraws에 외곽선으로 넣고, 넣은 메시 수를 반환한다.
	 * 엔진은 이번 프레임에 실제로 그려지는 메시에만 외곽선을 두르므로 꺼진 오브젝트나 메시가 비어 있는 컴포넌트는 넣어도 보이지 않는다.
	 * 같은 메시를 여러 owner가 요청하면 owner 이름순으로 뒤의 색이 이긴다.
	 */
	std::size_t AppendTo(const World& world, DebugDrawList& debugDraws) const;

	/**
	 * style의 외곽선 색이다. 선형 RGB이며 각 성분은 0부터 1이다.
	 * 엔진은 처음 보는 색마다 GPU 색 데이터를 하나씩 만들고 지우지 않으므로 고정된 색만 쓴다. 매 프레임 바뀌는 색(깜빡임 등)을 만들지 않는다.
	 */
	static Vector3 GetColor(InteractionHighlightStyle style);

private:
	std::map<std::string, InteractionHighlightTarget> targets;
};
