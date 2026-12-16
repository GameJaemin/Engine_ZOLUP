#pragma once
#include "ConveyorView.h"
#include "Core/Math/Vector2.h"
#include "GeneratorView.h"
#include <optional>
#include <string>
class World;
namespace BabyDoll::WidgetLogic {
// 이번 프레임에 띄울 미니게임 화면과 그 값. 메인(BabyDollApplication::
// UpdateMinigameScreens)이 채운다.
struct MinigameFrame {
  // 지금 열린 미니게임 모드("convpanel", "generator"). 비어 있으면 모두 내린다.
  std::string mode;
  ConveyorFrame conveyor;
  GeneratorFrame generator;
};

// 위젯 파일로 만든 미니게임 화면들. 모드에 맞는 화면 하나만 띄운다.
// 메인 스레드에서 쓰고, World가 사라지기 전에 Hide를 부른다.
class MinigameScreens {
public:
  // frame.mode의 새 화면을 띄우고 나머지는 내린다. 새 화면으로 그렸으면
  // true다. 새 화면이 없는 모드이거나 위젯 파일을 못 읽었으면 false이고,
  // 그때는 부른 쪽이 옛 화면을 그린다.
  bool Update(World *world, const MinigameFrame &frame);
  void Hide();
  // 발전기 화면이 떠 있으면 뷰포트 픽셀 위치를 추적 칸 안 0~1 좌표로 바꾼다.
  std::optional<Vector2> GeneratorTrackingPoint(const Vector2 &absolute) const {
    return generator.TrackingPoint(absolute);
  }
  // 떠 있는 화면의 취소 버튼 안이면 true(absolute는 뷰포트 픽셀).
  bool CloseAt(const Vector2 &absolute) const;
  // 발전기 비상등이 도는 중인가. 경고음 루프를 같이 켠다.
  bool GeneratorSirenOn() const { return generator.SirenOn(); }

private:
  ConveyorView conveyor;
  GeneratorView generator;
};
} // namespace BabyDoll::WidgetLogic
