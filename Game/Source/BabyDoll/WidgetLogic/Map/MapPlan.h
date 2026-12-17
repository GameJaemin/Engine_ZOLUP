#pragma once
#include "Core/Math/Vector2.h"
#include <string>
#include <vector>
namespace BabyDoll::WidgetLogic {
// 지도 한 층. 층마다 위젯 파일 한 장(WidgetLogic/Map/WBP_Map_<층>)이다.
struct MapFloor {
  std::string id;
  std::string widget;
};

// 지도를 여는 물체 하나(안내판·팸플릿). 핀 자리는 물체마다 정해 둔다.
struct MapObject {
  std::string designID;
  // 물체가 있는 층(MapPlan::Floors 번호). 지도를 열면 이 층부터 보인다.
  int floor = 0;
  // 데이터를 적을 때 물체가 있던 월드 위치(x, z). 지금 자리와 비교한다.
  Vector2 world;
  // 현재 위치 핀 끝이 가리킬 평면도 좌표(위젯의 PlanAndLabels 안 좌표).
  Vector2 pin;
};

// 지도 데이터(MapPlans.json)와 열린 지도에서 보고 있는 층. 화면은 모른다.
// 데이터에 있고 적힌 자리(matchRadius 안)에 놓인 물체만 새 지도로 연다.
// 나머지는 Open이 false이고, 부른 쪽이 옛 화면을 그린다.
class MapPlan {
public:
  // 데이터 파일을 읽는다. 처음 한 번만 읽고, 실패하면 다시 읽지 않는다(이유는 로그).
  bool Load();
  // designID 물체로 지도를 연다. worldX, worldZ는 그 물체의 지금 월드 위치다.
  // 같은 물체가 이미 열려 있으면 보던 층을 그대로 둔다. 새 지도로 열면 true.
  bool Open(const std::string &designID, float worldX, float worldZ);
  void Close();
  // ←(-1)·→(+1)로 보는 층을 바꾼다. 끝 층에서 멈춘다.
  void Step(int delta);
  // 층 탭을 눌러 그 층(Floors 번호)을 본다. 범위 밖이면 그대로 둔다.
  void Select(int index);

  const std::vector<MapFloor> &Floors() const { return floors; }
  // 새 지도로 열린 물체. 아니면 nullptr.
  const MapObject *Opened() const { return opened; }
  // 보고 있는 층(Floors 번호).
  int Floor() const { return floor; }
  // 핀은 물체가 있는 층을 볼 때만 그린다.
  bool PinShown() const { return opened && floor == opened->floor; }

private:
  std::vector<MapFloor> floors;
  std::vector<MapObject> objects;
  // 데이터의 물체 자리와 지금 자리가 이 거리(cm) 안이면 같은 물체로 본다.
  float matchRadius = 100;
  bool loaded = false, loadFailed = false;
  // 마지막으로 연 designID. 옛 화면으로 보낸 것도 적어 두어 경고를 한 번만 남긴다.
  std::string openID;
  const MapObject *opened = nullptr;
  int floor = 0;
};
} // namespace BabyDoll::WidgetLogic
