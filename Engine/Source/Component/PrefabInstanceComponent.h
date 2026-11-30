#pragma once

#include "Component.h"

#include <string>

/**
 * 이 객체가 Prefab 인스턴스의 루트임을 표시한다. 안쪽 객체는 "직접 소유한 인스턴스의 ID|원본 ID"로 계산한 ID로 알아본다.
 * Level을 저장할 때 이 표시가 있는 루트와 그 안쪽 객체를 인스턴스 항목 하나로 접는다.
 */
class PrefabInstanceComponent final : public Component
{
public:
	/** 원본 Prefab의 저장소 기준 경로다. .prefab.json 또는 .gltf다. */
	const std::string& GetPrefabPath() const { return prefabPath; }

	/** 빈 경로는 거부하고 false를 반환한다. */
	bool SetPrefabPath(const std::string& path);

private:
	std::string prefabPath;
};
