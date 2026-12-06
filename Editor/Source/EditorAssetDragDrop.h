#pragma once

#include "ObjectID.h"

#include <imgui.h>

#include <cstring>

// 저장소 루트 기준 UTF-8 프리팹 경로를 널 종료 문자 없이 전달한다.
inline constexpr const char* PrefabDragPayloadType = "EDITOR_PREFAB";
// 저장소 루트 기준 UTF-8 경로를 널 종료 문자 없이 전달한다. 콘텐츠 브라우저에서 Prefab과 Model이 아닌 타일이 싣고, 콘텐츠 브라우저의 폴더가 받는다.
inline constexpr const char* ContentEntryDragPayloadType = "EDITOR_CONTENT_ENTRY";
// 끈 GameObject의 ObjectID를 그대로 전달한다. Hierarchy가 싣고, Hierarchy와 콘텐츠 브라우저가 받는다.
inline constexpr const char* GameObjectDragPayloadType = "EDITOR_GAMEOBJECT";

// 놓은 데이터에서 객체 ID를 꺼낸다. 크기가 다르면 무효 ID다.
inline ObjectID ReadDraggedObjectID(const ImGuiPayload& payload)
{
	ObjectID id;
	if (payload.DataSize == sizeof(id)) { std::memcpy(&id, payload.Data, sizeof(id)); }
	return id;
}
