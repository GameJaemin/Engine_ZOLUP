#pragma once
#include "Paths.h"
#include "LevelScenario.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include "Camera/CameraViewInfo.h"
#include "DataHub_Interface.h"
#include "Image/Image.h"
#include "Image/ImageLoader.h"
namespace ScenarioPresentation {
inline constexpr wchar_t AtlasName[] = L"BabyDoll.Readable.HudLabels";
Hakko::DataHub::TexID LoadLabels(const wchar_t *name, const char *file);
Hakko::DataHub::TexID Labels();
void Caption(ImDrawList *d, int row, ImVec2 p, ImVec2 size);
void RoomCaption(ImDrawList *d, const std::string &name, ImVec2 p);
void Icon(ImDrawList *d, ImVec2 p, int kind, float r, ImU32 color);
struct Goal {
  std::string id;
  int caption = 0, icon = 0;
};
Goal FirstFloorGoal(const LevelScenario &s, bool inPassage, bool hasItem,
                           bool doorOpen, bool creatureInside);
} // namespace ScenarioPresentation
