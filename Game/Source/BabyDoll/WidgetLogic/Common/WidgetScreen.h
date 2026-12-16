#pragma once
#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include "UI/WidgetTree.h"
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
class ImageWidget;
class Sprite;
class TextBlock;
class Widget;
class World;
namespace BabyDoll::WidgetLogic {
// 위젯 파일(.widget.json) 한 장을 화면 하나로 띄운다.
//
// 계층: 위젯 파일(배치·기본 그림) ← 화면 연결(…View, 이 클래스를 쓴다)
//       ← 규칙(…Puzzle) ← 메인 호출. 이 클래스는 게임 규칙을 모른다.
//
// 파일은 처음 Load 때 한 번 읽어 위젯을 만들고, 보이지 않는 동안에도 위젯을
// 들고 있다가 Show로 World의 위젯 층 맨 위에 붙인다. World가 사라지기 전에
// Hide를 불러야 한다. 메인 스레드에서 쓴다.
class WidgetScreen {
public:
  explicit WidgetScreen(std::string path);
  ~WidgetScreen();
  WidgetScreen(const WidgetScreen &) = delete;
  WidgetScreen &operator=(const WidgetScreen &) = delete;

  // 처음 부를 때 파일을 읽어 위젯을 만든다. 실패하면 로그를 남기고 false이며
  // 다시 읽지 않는다.
  bool Load();
  bool Loaded() const { return root != nullptr; }
  // world의 위젯 층 맨 위에 붙인다. 이미 그 층에 있으면 그대로 둔다. 다른
  // World에 붙어 있었으면 거기서 먼저 뗀다. 이번에 새로 붙였으면 true다.
  bool Show(World *world);
  // 붙인 층에서 뗀다. 위젯은 그대로 들고 있다.
  void Hide();
  bool Shown() const { return world != nullptr; }

  // 이름이 name이고 T인 위젯. 없으면 경고 로그를 남기고 nullptr이다.
  template <typename T> T *Find(std::string_view name) const {
    return root ? FindWidget<T>(*root, name) : nullptr;
  }

  // 모든 그림·글자 칸의 알파를 위젯 파일 값 × fade로 되돌린다. 엔진 알파는
  // 자식에게 가지 않으므로 화면 전체를 흐리게 할 때 쓴다. 매 프레임 화면을
  // 맞추기 전에 부르고, 그 뒤에 알파를 바꾸는 칸은 부른 쪽이 fade를 곱한다.
  void ResetAlpha(float fade);

private:
  std::string path;
  std::unique_ptr<Widget> detached;
  Widget *root = nullptr;
  World *world = nullptr;
  bool failed = false;
  // 위젯 파일에 적힌 알파. Load 때 받아 둔다.
  std::vector<std::pair<ImageWidget *, float>> imageAlpha;
  std::vector<std::pair<TextBlock *, float>> textAlpha;
};

// widget이 마지막 배치에서 차지한 칸 안이면 그 안의 위치(위젯 단위, 왼쪽 위
// 0). margin만큼 칸 바깥도 안으로 친다. 아직 배치 전이거나 밖이면 nullopt.
// absolute는 뷰포트 픽셀 위치(InputState::GetMousePosition)다.
std::optional<Vector2> LocalPoint(const Widget &widget, const Vector2 &absolute,
                                  const Vector2 &margin = {});
inline bool Contains(const Widget &widget, const Vector2 &absolute) {
  return LocalPoint(widget, absolute).has_value();
}
// 글자 칸에 지금 글자를 썼을 때의 폭(위젯 단위). 글자를 바꾼 그 프레임에도 잰다.
float TextWidth(TextBlock &text);

// 폭이 글자에 따라 바뀌는 판(값 칸, 키캡). 그림 한 장을 9-slice로 늘려 쓴다.
// 테두리(slice, 그림 픽셀)는 늘리지 않으므로 모서리 모양이 폭과 상관없이 그대로다.
struct SlicedPlate {
  std::shared_ptr<const Sprite> sprite;
  Margin slice;
  // 이보다 좁게는 그리지 않는다(아트에서 가장 좁은 판의 폭).
  float minWidth = 0;
  // 그림을 읽는다. 실패하면 false(이유는 로그).
  bool Load(const char *path, float minimumWidth, const Margin &sliceMargin);
  // image에 그림과 테두리를 넣고 쓸 폭(needed와 minWidth 중 큰 값)을 돌려준다.
  // 칸 폭은 부르는 쪽이 바꾼다.
  float Apply(ImageWidget &image, float needed) const;
};

// .png 경로 하나를 스프라이트로 읽는다. 실패하면 로그를 남기고 nullptr.
// 매 프레임 부르지 말고 화면을 만들 때 받아 둔다.
std::shared_ptr<const Sprite> LoadSprite(std::string_view path);

// 아틀라스(.spriteatlas.json)의 칸을 차례로 넘기는 플립북. 칸 순서는
// 왼쪽 위부터 가로로 읽고 다음 줄이다(엔진 아틀라스 규칙).
class Flipbook {
public:
  // 아틀라스를 읽어 칸을 받아 둔다. 실패하면 로그를 남기고 false.
  bool Load(std::string_view atlasPath, float framesPerSecond);
  std::size_t Count() const { return frames.size(); }
  // seconds초 지난 때의 칸. 끝나면 처음으로 돌아간다. 비어 있으면 nullptr.
  std::shared_ptr<const Sprite> At(float seconds) const;

private:
  std::vector<std::shared_ptr<const Sprite>> frames;
  float fps = 1;
};
} // namespace BabyDoll::WidgetLogic
