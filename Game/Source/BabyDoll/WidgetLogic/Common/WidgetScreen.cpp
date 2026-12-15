#include "WidgetScreen.h"
#include "AssetManager.h"
#include "Core/Log.h"
#include "Texture/SpriteAtlas.h"
#include "UI/Widget.h"
#include "UI/WidgetLayer.h"
#include "World.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace BabyDoll::WidgetLogic {
WidgetScreen::WidgetScreen(std::string p) : path(std::move(p)) {}
WidgetScreen::~WidgetScreen() = default;

bool WidgetScreen::Load() {
  if (root)
    return true;
  if (failed)
    return false;
  failed = true;
  // 실패 이유는 AssetManager와 InstantiateWidgetTree가 남긴다.
  const auto tree = AssetManager::Get().LoadWidgetTree(path);
  if (!tree)
    return false;
  detached = InstantiateWidgetTree(*tree);
  if (!detached) {
    Log::Write(LogLevel::Error, "BabyDoll", "Widget screen could not be built: " + path);
    return false;
  }
  root = detached.get();
  failed = false;
  return true;
}

void WidgetScreen::Show(World *w) {
  if (world != w)
    Hide();
  if (!w || !Load() || !detached)
    return;
  w->GetWidgetLayer().AddRootWidget(std::move(detached));
  world = w;
}

void WidgetScreen::Hide() {
  if (world && root) {
    detached = world->GetWidgetLayer().RemoveRootWidget(*root);
    world = nullptr;
  }
}

std::shared_ptr<const Sprite> LoadSprite(std::string_view path) {
  return AssetManager::Get().LoadSprite(path);
}

bool Flipbook::Load(std::string_view atlasPath, float framesPerSecond) {
  frames.clear();
  fps = framesPerSecond > 0 ? framesPerSecond : 1;
  // 실패 이유는 AssetManager가 남긴다.
  const auto atlas = AssetManager::Get().LoadSpriteAtlas(atlasPath);
  if (!atlas)
    return false;
  frames = atlas->sprites;
  return !frames.empty();
}

std::shared_ptr<const Sprite> Flipbook::At(float seconds) const {
  if (frames.empty())
    return nullptr;
  const auto frame = static_cast<long long>(std::floor((std::max)(0.f, seconds) * fps));
  return frames[static_cast<std::size_t>(frame % static_cast<long long>(frames.size()))];
}
} // namespace BabyDoll::WidgetLogic
