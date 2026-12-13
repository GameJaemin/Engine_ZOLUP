#pragma once
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include <array>
#include <memory>
#include <string>
#include <vector>
class Widget;
class World;
class CanvasPanel;
class CanvasPanelSlot;
class TextBlock;
class ImageWidget;
class TextureRenderTarget2D;
namespace BabyDoll {
// Retained Game-owned view helpers. No simulation mutation and no per-frame
// widget allocation.
//
// 배치 규칙 (언리얼 UMG · 유니티 Canvas Scaler와 같다): 엔진이 1920×1080 기준
// 해상도 전체가 들어가는 배율로 맞추므로, 화면 비율이 다르면 캔버스는 한 축으로
// 1920×1080보다 길어진다(CanvasSize). 그래서
//  - 화면 가장자리에 붙는 HUD는 그 모서리를 앵커로 두고 앵커에서의 거리로 놓는다.
//  - 화면 전체를 덮는 그늘·페이드는 SetFill / SetStretch로 늘인다.
//  - 한 장으로 짠 메뉴·모달은 Layout::Artboard로 만든다. 1920×1080 아트보드가
//    화면 가운데에 놓이고 좌표·앵커는 아트보드 기준이 된다.
class HudRoot {
public:
  enum class Layout { Screen, Artboard };
  struct Text {
    TextBlock *view = nullptr;
    CanvasPanelSlot *slot = nullptr;
  };
  struct Image {
    ImageWidget *view = nullptr;
    CanvasPanelSlot *slot = nullptr;
    std::string path;
  };
  struct Panel {
    std::array<Image, 9> slices;
  };
  explicit HudRoot(Layout layout = Layout::Screen);
  ~HudRoot();
  HudRoot(const HudRoot &) = delete;
  HudRoot &operator=(const HudRoot &) = delete;
  void Attach(World *world);
  void Detach();
  Text AddText(float size = 26, bool title = false);
  Image AddImage();
  Panel AddPanel();
  void Set(Text &text, const std::string &value, Vector2 position,
           Vector2 anchor = {}, Vector2 alignment = {}, float alpha = 1,
           Vector3 color = {1, 1, 1});
  void Set(Image &image, const std::string &path, Vector2 position,
           Vector2 size, Vector2 anchor = {}, float alpha = 1,
           Vector3 color = {1, 1, 1});
  void Set(Panel &panel, Vector2 position, Vector2 size, float alpha,
           Vector3 color, Vector2 anchor = {});
  // 화면(Artboard여도 화면 전체)에서 minimum~maximum 비율 영역을 덮는다.
  void SetStretch(Image &image, const std::string &path, Vector2 minimum,
                  Vector2 maximum, float alpha = 1, Vector3 color = {1, 1, 1});
  void SetFill(Image &image, const std::string &path, float alpha = 1,
               Vector3 color = {1, 1, 1}) {
    SetStretch(image, path, {0, 0}, {1, 1}, alpha, color);
  }
  // Shows the latest result of target; draws nothing once the target's owner
  // has released it. An image used here is used only for render targets.
  void SetRenderTarget(Image &image,
                       std::shared_ptr<const TextureRenderTarget2D> target,
                       Vector2 position, Vector2 size, Vector2 anchor = {},
                       float alpha = 1);
  void Fade(float alpha);
  // Viewport pixel (InputState mouse position) to this HUD's coordinates
  // (Screen: canvas, Artboard: 1920x1080 artboard), using the layout of the
  // last drawn frame.
  Vector2 ToCanvas(const Vector2 &absolute) const;
  // 화면 전체 캔버스의 크기(위젯 기준 단위). 한 축은 기준 해상도와 같고 다른
  // 축은 같거나 길다. 아직 배치 전이면 기준 해상도다.
  Vector2 CanvasSize() const;
  static std::string Wrap(TextBlock &measure, const std::string &value,
                          float maxWidth, int maxLines = 0);
  static std::string Typed(const std::string &value, float elapsed,
                           float speed);

private:
  void Place(CanvasPanelSlot &slot, Vector2 position, Vector2 size,
             Vector2 anchor) const;
  Layout layout;
  std::unique_ptr<Widget> detached;
  CanvasPanel *root = nullptr;
  World *world = nullptr;
  std::vector<TextBlock *> texts;
  std::vector<ImageWidget *> images;
};
} // namespace BabyDoll
