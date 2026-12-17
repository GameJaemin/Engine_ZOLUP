#pragma once

#include "Core/Math/Vector3.h"

#include <map>
#include <string>
#include <vector>

class GameObject;

/**
 * 카메라만 막는 천장 표면. 맵의 천장(playCeiling)은 Play에서만 보이는 아트 메시이고
 * GameplaySpace 충돌 상자가 없어서, 카메라 팔이 천장을 뚫지 않도록 메시 삼각형을 따로 모은다.
 * 이동·길찾기·소리는 이 표면을 쓰지 않는다.
 */
class CameraCeiling
{
public:
	/** 이름(designID)이 같은 천장을 이미 모았으면 true다. */
	bool Has(const std::string& key) const { return groups.contains(key); }
	/** root 아래 모든 정적 메시의 현재 월드 삼각형을 key 묶음으로 모은다. */
	void Build(const std::string& key, const GameObject& root);
	/** 숨겨진 천장은 카메라를 막지 않는다. */
	void SetEnabled(const std::string& key, bool enabled);
	void Clear() { groups.clear(); }
	std::size_t TriangleCount() const
	{
		std::size_t count = 0;
		for (const auto& [key, group] : groups) { count += group.triangles.size(); }
		return count;
	}
	/**
	 * origin에서 direction(단위 벡터)으로 distance까지 반경 radius인 카메라 구가 천장에
	 * 닿기 전까지 갈 수 있는 거리. 막히지 않으면 distance를 그대로 돌려준다.
	 */
	float Clip(const Vector3& origin, const Vector3& direction, float distance, float radius) const;

private:
	struct Triangle
	{
		Vector3 a, b, c;
		Vector3 minimum, maximum;
	};
	struct Group
	{
		std::vector<Triangle> triangles;
		// 모든 삼각형을 감싼 상자다. Build가 삼각형과 함께 계산하며, 이 상자와 겹치지 않는 구간은 묶음의 어느 삼각형에도 닿지 않는다.
		// 삼각형이 없으면 minimum이 maximum보다 커서 어떤 구간과도 겹치지 않는다.
		Vector3 minimum;
		Vector3 maximum;
		bool enabled = true;
	};
	std::map<std::string, Group> groups;
};
