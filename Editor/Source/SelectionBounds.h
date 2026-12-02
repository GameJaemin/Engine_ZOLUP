#pragma once

#include "Core/Math/AABB.h"

#include <optional>

class GameObject;

/** gameObject와 자손의 StaticMesh 정점을 모두 감싸는 월드 기준 상자를 구한다. 메시 정점이 하나도 없으면 비어 있다. */
std::optional<AABB> CalculateSelectionBounds(const GameObject& gameObject);
