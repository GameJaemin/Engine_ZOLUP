#pragma once
#include "UI/WidgetTree.h"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
class Sprite;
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
  // World에 붙어 있었으면 거기서 먼저 뗀다.
  void Show(World *world);
  // 붙인 층에서 뗀다. 위젯은 그대로 들고 있다.
  void Hide();
  bool Shown() const { return world != nullptr; }

  // 이름이 name이고 T인 위젯. 없으면 경고 로그를 남기고 nullptr이다.
  template <typename T> T *Find(std::string_view name) const {
    return root ? FindWidget<T>(*root, name) : nullptr;
  }

private:
  std::string path;
  std::unique_ptr<Widget> detached;
  Widget *root = nullptr;
  World *world = nullptr;
  bool failed = false;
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
