#pragma once

#include "ObjectID.h"

#include <unordered_set>

class GameObject;

/**
 * 에디터 뷰포트에서만 그리지 않을 GameObject를 ObjectID로 기억한다.
 * 맵 파일에 저장하지 않고 Undo 기록도 남기지 않는다. 맵을 열면 Clear로 비운다.
 */
class EditorVisibility
{
public:
	/** 이 객체 자신의 숨김 표시를 바꾼다. 조상의 숨김 표시는 바꾸지 않는다. */
	void SetHidden(const GameObject& gameObject, bool hidden);

	/** 이 객체 자신에 숨김 표시가 있으면 true다. */
	bool IsHiddenSelf(const GameObject& gameObject) const;

	/** 자신이나 조상 중 하나라도 숨김 표시가 있으면 true다. */
	bool IsHidden(const GameObject& gameObject) const;

	void Clear() noexcept;

private:
	// 객체가 삭제되어도 ID는 남는다. Undo로 같은 ID의 객체가 돌아오면 다시 숨겨진다.
	std::unordered_set<ObjectID> hiddenObjectIDs;
};
