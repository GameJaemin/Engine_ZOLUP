#pragma once
#include <memory>
#include <string>
#include <vector>
class World;
struct Vector2;
namespace BabyDoll::WidgetLogic {
class MapPlan;
// 지도 위젯(WBP_Map_<층>)에 MapPlan 상태를 옮긴다. 층마다 위젯 한 장이고 보고
// 있는 층의 위젯만 띄운다. 층 탭은 층 위젯마다 그 층이 밝게 그려져 있어 바꾸지
// 않는다. 칸 이름과 바꾸는 값은 위젯 폴더의 SOURCE.md에 있다.
class MapView {
public:
  MapView();
  ~MapView();
  MapView(const MapView &) = delete;
  MapView &operator=(const MapView &) = delete;

  // plan으로 열린 지도를 world 위에 띄운다. closeKey는 닫기 판에 쓸 상호작용 키
  // 이름(GameKeyBindings::Name)이다. 열린 지도가 없거나 그 층 위젯을 못 읽으면
  // false이며 아무것도 띄우지 않는다.
  bool Show(World *world, const MapPlan &plan, const std::string &closeKey);
  // 화면을 내린다. 붙인 World가 살아 있을 때 부른다.
  void Hide();
  // 띄운 층 위젯에서 absolute(뷰포트 픽셀) 아래의 층 탭(Tab_<층 id>)이 가리키는
  // 층 번호(MapPlan::Floors). 탭 밖이거나 띄운 화면이 없으면 -1.
  int TabAt(const Vector2 &absolute) const;
  // 띄운 층의 닫기 판 전체에 대한 클릭 판정. absolute는 뷰포트 픽셀이다.
  bool CloseAt(const Vector2 &absolute) const;

private:
  struct FloorScreen;
  std::vector<std::unique_ptr<FloorScreen>> floors;
  std::vector<std::string> floorIDs;
  int shownFloor = -1;
};
} // namespace BabyDoll::WidgetLogic
