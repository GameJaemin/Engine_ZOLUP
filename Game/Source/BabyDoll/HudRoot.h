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
class HudRoot {
public:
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
  HudRoot();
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
           Vector3 color);
  // Shows the latest result of target; draws nothing once the target's owner
  // has released it. An image used here is used only for render targets.
  void SetRenderTarget(Image &image,
                       std::shared_ptr<const TextureRenderTarget2D> target,
                       Vector2 position, Vector2 size, Vector2 anchor = {},
                       float alpha = 1);
  void Fade(float alpha);
  // Viewport pixel (InputState mouse position) to this HUD's 1920x1080 design
  // coordinates, using the layout of the last drawn frame.
  Vector2 ToCanvas(const Vector2 &absolute) const;
  static std::string Wrap(TextBlock &measure, const std::string &value,
                          float maxWidth, int maxLines = 0);
  static std::string Typed(const std::string &value, float elapsed,
                           float speed);

private:
  std::unique_ptr<Widget> detached;
  CanvasPanel *root = nullptr;
  World *world = nullptr;
  std::vector<TextBlock *> texts;
  std::vector<ImageWidget *> images;
};
} // namespace BabyDoll
