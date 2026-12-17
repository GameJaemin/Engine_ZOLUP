#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"

#include <string>

/**
 * 길 안내 지점. 개발자 도구 "길 안내 표시"를 켜면 플레이어가 다음에 갈 곳에 목표 마커와 남은 거리(m)가 뜬다.
 * 맵의 빈 오브젝트에 붙이고 오브젝트 위치를 안내할 자리에 둔다. 마커는 그 위치에서 markerHeight만큼 위에 뜬다.
 * - 후보: showWhen이 참이고(비우면 항상), doneWhen이 거짓이며(비우면 안 씀), 아직 도착하지 않은 지점.
 * - 후보 중 order가 가장 작은 지점 하나만 보인다. 같은 order면 플레이어에게 가까운 쪽이다.
 *   방마다 길이 갈리는 곳은 같은 order에 playerInside:방 조건을 단 경유 지점을 더 둔다.
 * - 도착: arriveRadius 안에 들어오면 그 지점은 끝나고 다음 지점이 뜬다. 0이면 도착으로 끝나지 않고 doneWhen으로만 끝난다
 *   (예: 라디오는 가까이 가는 것만으로는 안 되고 켜야 끝난다).
 * - 도착 기록은 시나리오 플래그 "nav:<key>"로 남아 체크포인트에 함께 저장된다. key를 비우면 오브젝트 이름을 쓴다.
 * - itemID를 적으면 마커가 그 아이템의 지금 위치를 따라가고, 플레이어가 그 아이템을 집었거나 쓴 동안은 끝난 지점으로 본다
 *   (예: 라디오를 들고 있으면 다음 지점, 내려놓으면 내려놓은 자리에 다시 뜬다).
 * 조건은 트리거 조건과 같은 문법이다: 플래그 이름, !부정, 쉼표는 모두 참, fired:트리거, playerInside:방, doorOpen:문, chapter:층.
 * 여기서는 |로 "또는"을 더 쓸 수 있다 (예: card1|stairs.unlocked).
 */
class NavGuidePointComponent final : public Component {
public:
  int order = 100;            // 작을수록 먼저 안내한다
  std::string showWhen;       // 이 조건이 참일 때부터 후보 (비우면 처음부터)
  std::string doneWhen;       // 참이면 끝난 지점 (비우면 도착으로만 끝남)
  float arriveRadius = 150.0f; // 도착 반경 cm. 0이면 도착으로 끝나지 않는다
  float markerHeight = 100.0f; // 마커가 뜨는 높이 cm (오브젝트 위치 기준)
  std::string key;            // 도착 기록 이름. 비우면 오브젝트 이름
  std::string itemID;         // 따라갈 아이템 designID (비우면 이 오브젝트 위치)

  // 도착 기록 플래그 이름 ("nav:" + key 또는 오브젝트 이름).
  std::string ReachedFlag() const;

  static bool Register(TypeRegistry<Component> &registry);
};
