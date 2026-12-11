#pragma once

#include "Reflection/FieldInfo.h"
#include "Renderer/ParticleEffect.h"

#include <vector>

/**
 * ParticleSettings의 편집용 속성 목록이다. 이름은 .particle.json의 항목 이름과 같고, texturePath는 들어 있지 않다.
 * 처음 부를 때 한 번 만들고 프로그램이 끝날 때까지 유효하다. 범위 검사는 하지 않으므로 편집한 뒤 FindInvalidParticleField로 검사한다.
 */
const std::vector<FieldInfo<ParticleSettings>>& GetParticleSettingsFields();
