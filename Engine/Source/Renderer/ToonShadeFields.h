#pragma once

#include "Reflection/FieldInfo.h"
#include "Renderer/Material.h"

#include <optional>
#include <string_view>
#include <vector>

/**
 * ToonShadeParameters의 편집용 속성 목록이다. 이름은 재질 파일 "toon" 객체의 항목 이름과 같다.
 * 처음 부를 때 한 번 만들고 프로그램이 끝날 때까지 유효하다. 범위 검사는 하지 않으므로 편집한 뒤 FindInvalidToonShadeField로 검사한다.
 */
const std::vector<FieldInfo<ToonShadeParameters>>& GetToonShadeFields();

/**
 * 범위를 벗어난 첫 값의 이름을, 모두 올바르면 nullopt를 반환한다. 모든 값은 유한해야 한다.
 * shadeColor 성분, shadeStrength, shadeSoftness는 0 이상 1 이하, shadeThreshold는 -1 이상 1 이하, rimPower는 양수, 나머지 세기는 0 이상이다.
 */
std::optional<std::string_view> FindInvalidToonShadeField(const ToonShadeParameters& toon);
