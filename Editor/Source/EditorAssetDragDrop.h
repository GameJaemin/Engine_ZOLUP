#pragma once

#include "ObjectID.h"

#include <imgui.h>

#include <cstring>
#include <vector>

// 저장소 루트 기준 UTF-8 프리팹 경로를 널 종료 문자 없이 전달한다.
inline constexpr const char* PrefabDragPayloadType = "EDITOR_PREFAB";
// 저장소 루트 기준 UTF-8 경로를 널 종료 문자 없이 전달한다. 콘텐츠 브라우저에서 Prefab과 Model이 아닌 타일이 싣고, 콘텐츠 브라우저의 폴더가 받는다.
inline constexpr const char* ContentEntryDragPayloadType = "EDITOR_CONTENT_ENTRY";
// 옮길 GameObject의 ObjectID 배열(하나 이상, Hierarchy 표시 순서)을 그대로 전달한다. Hierarchy가 싣고, Hierarchy와 콘텐츠 브라우저가 받는다.
inline constexpr const char* GameObjectDragPayloadType = "EDITOR_GAMEOBJECT";

// 놓은 데이터에서 객체 ID 목록을 꺼낸다. 크기가 ID 크기의 배수가 아니면 빈 목록이다.
inline std::vector<ObjectID> ReadDraggedObjectIDs(const ImGuiPayload& payload)
{
	std::vector<ObjectID> ids;
	if (payload.DataSize <= 0 || static_cast<std::size_t>(payload.DataSize) % sizeof(ObjectID) != 0) { return ids; }
	ids.resize(static_cast<std::size_t>(payload.DataSize) / sizeof(ObjectID));
	std::memcpy(ids.data(), payload.Data, static_cast<std::size_t>(payload.DataSize));
	return ids;
}
