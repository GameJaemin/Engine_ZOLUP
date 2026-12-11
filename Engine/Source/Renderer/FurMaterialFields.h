#pragma once

#include "Reflection/FieldInfo.h"
#include "Renderer/Material.h"

#include <optional>
#include <string_view>
#include <vector>

// 털 겹 수의 상한이다. FurViewer 편집 범위를 따랐고 렌더러 쪽 상한은 확인하지 않았다.
inline constexpr int MaxFurShellCount = 64;

/**
 * FurMaterialParameters의 편집용 속성 목록이다. 이름은 재질 파일 "fur" 객체의 항목 이름과 같다.
 * 처음 부를 때 한 번 만들고 프로그램이 끝날 때까지 유효하다. 범위 검사는 하지 않으므로 편집한 뒤 FindInvalidFurMaterialField로 검사한다.
 */
const std::vector<FieldInfo<FurMaterialParameters>>& GetFurMaterialFields();

/**
 * 범위를 벗어난 첫 값의 이름을, 모두 올바르면 nullopt를 반환한다. 모든 값은 유한해야 한다.
 * shellCount는 1 이상 MaxFurShellCount 이하, 비율 값과 색 성분은 0 이상 1 이하, shadeThreshold는 -1 이상 1 이하,
 * 길이, 밀도, 굵기, 휨, 몸통, 뾰족함, 집중도, 강도는 양수, 나머지 세기와 감쇠는 0 이상, fineDensity는 1 이상이다.
 */
std::optional<std::string_view> FindInvalidFurMaterialField(const FurMaterialParameters& fur);
