#pragma once

#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"

class GameObject;

/**
 * 은신 테이블 아래의 아트 칸 하나. 스티치가 테이블을 부술 때 보일 모습을 담는다.
 * 아트는 이 오브젝트에 메시를 넣거나 모델(애니메이션 포함)을 자식으로 놓는다.
 * 칸이 비어 있으면 게임이 원래 테이블을 기울이는 임시 모습을 쓴다.
 */
class HideTableStageComponent final : public Component {
public:
  // 0 = 망가짐(첫 내리치기 후), 1 = 파편(부서진 뒤 남는 것).
  int stage = 0;
};

namespace HideTableStages {
bool Register(TypeRegistry<Component> &registry);

/**
 * root(은신 테이블 배치) 아래 아트를 단계에 맞춰 켜고 끈다.
 * stage: 0 멀쩡함, 1 망가짐, 2 부서짐. 그 단계의 아트 칸에 메시가 있으면 원래 아트를
 * 끄고 그 칸을 켠 뒤 true를 반환한다. 없으면 원래 아트를 그대로 두고 false를 반환한다.
 * 파편 칸에 애니메이션이 있으면 첫 클립을 한 번 재생한다. live가 false(체크포인트
 * 복구 등)면 마지막 프레임으로 바로 간다.
 */
bool Apply(GameObject &root, int stage, bool live);
} // namespace HideTableStages
