#pragma once
#include "Camera/CameraViewInfo.h"
#include "DataHub_Interface.h"
#include "Image/Image.h"
#include "Image/ImageLoader.h"
namespace ScenarioPresentation {
inline constexpr wchar_t AtlasName[] = L"BabyDoll.Readable.HudLabels";
inline Hakko::DataHub::TexID LoadLabels(const wchar_t *name, const char *file) {
  if (auto id = Hakko::DataHub::GetTexId(name))
    return id;
  std::filesystem::path path;
  Image image;
  if (!Paths::GetAbsolutePath(file, path) ||
      !ImageLoader::LoadImageFile(path, image))
    return 0;
  Hakko::DataHub::Texture texture{};
  texture.data.format = Hakko::DataHub::TextureReadFormat::RGBA8_SRGB;
  texture.data.textureType = Hakko::DataHub::TextureType_2D;
  texture.data.width = image.width;
  texture.data.height = image.height;
  texture.data.depth = 1;
  texture.data.mipLevels = 1;
  texture.data.arraySize = 1;
  texture.usage = Hakko::DataHub::TextureUsage_ReadOnly;
  texture.subresources.push_back(
      {.offset = 0,
       .rowPitch = image.width * 4,
       .slicePitch = image.width * image.height * 4});
  texture.rawData = std::move(image.pixels);
  auto id = Hakko::DataHub::CreateTexture(name, std::move(texture));
  Hakko::DataHub::RTB_UpdateResources upload{};
  upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
  Hakko::DataHub::SendRTB(upload);
  return id;
}
inline Hakko::DataHub::TexID Labels() {
  return LoadLabels(
      AtlasName,
      "Game/Content/BabyDoll/LevelDesign/Presentation/HudLabels.png");
}
inline void Caption(ImDrawList *d, int row, ImVec2 p, ImVec2 size) {
  if (auto id = Labels()) {
    const float x = (row % 2) * .5f, y = (row / 2) * 96.f / 1024;
    d->AddImage(static_cast<ImTextureID>(id), p, {p.x + size.x, p.y + size.y},
                {x, y}, {x + .5f, y + 96.f / 1024});
  }
}
inline void RoomCaption(ImDrawList *d, const std::string &name, ImVec2 p) {
  const int index = name.find("수장") != std::string::npos     ? 0
                    : name.find("포토") != std::string::npos   ? 1
                    : name.find("화장실") != std::string::npos ? 3
                    : name.find("특별") != std::string::npos   ? 4
                    : name.find("고객") != std::string::npos   ? 5
                    : name.find("직원") != std::string::npos &&
                            name.find("휴게") != std::string::npos
                        ? 6
                    : name.find("기념") != std::string::npos ? 7
                    : name.find("메인") != std::string::npos ? 2
                                                             : -1;
  if (index < 0)
    return;
  if (auto id = Labels())
    d->AddImage(static_cast<ImTextureID>(id), p, {p.x + 80, p.y + 40},
                {index / 8.f, 960.f / 1024}, {(index + 1) / 8.f, 1});
}
inline void Icon(ImDrawList *d, ImVec2 p, int kind, float r, ImU32 color) {
  auto P = [&](float x, float y) { return ImVec2{p.x + x * r, p.y + y * r}; };
  if (kind == 1) { // cabinet / crawl opening
    d->AddRect(P(-.7f, -.8f), P(.7f, .8f), color, 3.f, 2.f, ImDrawFlags_None);
    d->AddRectFilled(P(-.4f, 0), P(.4f, .8f), color);
    d->AddLine(P(-.4f, -.5f), P(.4f, -.5f), color, 2);
  } else if (kind == 2) { // open-bottom hiding table
    d->AddRectFilled(P(-.85f, -.4f), P(.85f, -.15f), color, 2);
    d->AddLine(P(-.65f, -.15f), P(-.65f, .7f), color, 3);
    d->AddLine(P(.65f, -.15f), P(.65f, .7f), color, 3);
    d->AddCircleFilled(P(0, .4f), r * .22f, color);
  } else if (kind == 3) { // wind-up chick
    d->AddCircleFilled(P(-.15f, .2f), r * .48f, color);
    d->AddCircleFilled(P(.25f, -.35f), r * .33f, color);
    d->AddTriangleFilled(P(.5f, -.4f), P(.9f, -.2f), P(.5f, -.05f), color);
    d->AddLine(P(-.6f, 0), P(-.95f, -.2f), color, 3);
  } else if (kind == 4) { // card / pamphlet
    d->AddRect(P(-.8f, -.55f), P(.8f, .55f), color, 3.f, 2.f, ImDrawFlags_None);
    d->AddCircleFilled(P(-.4f, -.05f), r * .18f, color);
    d->AddLine(P(0, -.2f), P(.5f, -.2f), color, 2);
    d->AddLine(P(0, .2f), P(.5f, .2f), color, 2);
  } else if (kind == 5) { // stairs / exit
    d->AddPolyline(std::array<ImVec2, 7>{P(-.8f, .7f), P(-.3f, .7f),
                                         P(-.3f, .2f), P(.2f, .2f),
                                         P(.2f, -.3f), P(.7f, -.3f),
                                         P(.7f, -.8f)}
                       .data(),
                   7, color, 3.f, ImDrawFlags_None);
  } else if (kind == 6) {
    d->AddRect(P(-.8f, -.55f), P(.8f, .55f), color, 3.f, 2.f, ImDrawFlags_None);
    d->AddCircle(P(-.3f, 0), r * .27f, color, 12, 2.f);
    d->AddCircleFilled(P(.5f, 0), r * .1f, color);
    d->AddLine(P(-.5f, -.55f), P(.3f, -1.f), color, 2.f);
  } else if (kind == 7) {
    d->AddRectFilled(P(-.45f, -.3f), P(.45f, .45f), color, 2);
    d->AddLine(P(-.23f, -.3f), P(-.23f, -.8f), color, 3);
    d->AddLine(P(.23f, -.3f), P(.23f, -.8f), color, 3);
    d->AddLine(P(0, .45f), P(0, 1.f), color, 3);
  } else if (kind == 8) {
    d->AddTriangle(P(-.8f, .6f), P(-.1f, -.8f), P(.2f, .4f), color, 2);
    d->AddTriangle(P(.1f, .7f), P(.65f, -.45f), P(.85f, .45f), color, 2);
  } else if (kind == 9) {
    d->AddLine(P(-.8f, 0), P(.7f, 0), color, 3);
    d->AddTriangleFilled(P(.2f, -.5f), P(.9f, 0), P(.2f, .5f), color);
  } else { // real door shape with knob
    d->AddRect(P(-.6f, -.8f), P(.6f, .8f), color, 2.f, 2.f, ImDrawFlags_None);
    d->AddCircleFilled(P(.3f, .05f), r * .09f, color);
    d->AddLine(P(-.9f, .85f), P(.9f, .85f), color, 2);
  }
}
struct Goal {
  std::string id;
  int caption = 0, icon = 0;
};
inline Goal FirstFloorGoal(const LevelScenario &s, bool inPassage, bool hasItem,
                           bool doorOpen, bool creatureInside) {
  if (s.chapter != 1)
    return {!s.Flag("power")            ? "connector.slot"
            : !s.Flag("confined")       ? "shutter.panel"
            : !s.Flag("elevator.power") ? "generator"
            : !s.Flag("belt.up")        ? "belt.panel"
                                        : "cargo.reader",
            11, 5};
  if (!s.fired.contains("TRG01_02"))
    return {"L1:ul10we2moal6m", 0, 0};
  if (!s.fired.contains("TRG01_04"))
    return {"pamphlet", 1, 4};
  if (!s.Flag("toilet.visited"))
    return {"toilet.m", 2, 0};
  if (s.stage <= 7) {
    if (doorOpen && s.stage == 6)
      return {"toilet.m", 2, 0};
    return {inPassage ? "L1:lv4qmw2wxfogo" : "L1:hnqevqhjodvz4",
            inPassage ? 4 : 3, inPassage ? 2 : 1};
  }
  if (s.stage == 8)
    return {"L1:lv4qmw2wxfogo", 4, 2};
  if (!s.Flag("glass.breached"))
    return {"TRG01_08", 18, 8};
  if (!s.Flag("broken:break.table"))
    return {"L1:lv4mvn4a4wfhy", 4, 2};
  if (!s.fired.contains("TRG01_09"))
    return {"TRG01_09", 5, 9};
  if (!s.Flag("staff.opened"))
    return {s.stage < 13 ? "L1:e7l2ooiqoed2e" : "staff.lever", 6,
            s.stage < 13 ? 1 : 0};
  if (!s.Flag("card1") && !s.Flag("stairs.unlocked"))
    return {"L1:lvab69m64p2g1", 6, 4};
  if (!s.fired.contains("TRG01_10"))
    return {hasItem ? "staff.room" : "L1:lv6spsc3lkr2a", hasItem ? 8 : 7, 3};
  if (!s.Flag("staff.trapped"))
    return {"staff.door", 9, 0};
  return {s.Flag("stairs.unlocked") ? "TRG01_12" : "stairs.door", 10, 5};
}
} // namespace ScenarioPresentation
