#include "BodyHeartVisual.h"
#include "Component/CameraComponent.h"
#include "GameplaySpace.h"
#include "HudProjection.h"
#include "Paths.h"
#include "PoseAnimatorComponent.h"
#include "rapidjson/document.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <vector>
namespace BabyDoll {
BodyHeartVisual::BodyHeartVisual(HudRoot &root) {
  // Missing/deleted config disables the entire feature. Read once per Play.
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/BodyHeartVisual.json", path))
    return;
  std::ifstream in(path);
  if (!in) return;
  const std::string json{std::istreambuf_iterator<char>(in), {}};
  rapidjson::Document doc;
  doc.Parse(json.c_str());
  if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("enabled") ||
      !doc["enabled"].IsBool() || !doc["enabled"].GetBool()) return;
  auto number = [&](const char *key, float &value, float lo, float hi) {
    if (!doc.HasMember(key)) return;
    if (doc[key].IsNumber() && std::isfinite(doc[key].GetDouble()))
      value = static_cast<float>(std::clamp(doc[key].GetDouble(), double(lo), double(hi)));
  };
  number("widthCm", widthCm, 5, 40);
  number("offsetY", offsetY, -30, 30);
  number("opacity", opacity, 0, 1);
  number("pulseScale", pulseScale, 0, .5f);
  if (doc.HasMember("anchor") && doc["anchor"].IsString()) anchor = doc["anchor"].GetString();
  enabled = true;
  // Native vector silhouette, sampled once. No downloaded art or model edits.
  // Asymmetric ventricles, tapered apex and a short aortic arch. This is an
  // organ silhouette rather than the two-lobed UI/love-heart symbol.
  const Vector2 contour[]{{-.88f,-.22f},{-.74f,-.50f},{-.42f,-.63f},
    {-.28f,-.55f},{-.20f,-.88f},{-.22f,-1.10f},{-.04f,-1.25f},
    {.22f,-1.22f},{.42f,-1.07f},{.40f,-.88f},{.23f,-.85f},
    {.23f,-1.02f},{.05f,-1.04f},{-.02f,-.95f},{.04f,-.65f},
    {.30f,-.63f},{.55f,-.55f},{.78f,-.34f},{.86f,-.02f},
    {.79f,.40f},{.61f,.77f},{.23f,1.15f},{.02f,1.31f},
    {-.22f,1.05f},{-.47f,.80f},{-.70f,.51f},{-.86f,.20f}};
  std::vector<Vector2> outline;
  constexpr int count = int(std::size(contour));
  for (int i = 0; i < count; ++i)
    for (int j = 0; j < 8; ++j) {
      float t = j / 8.f, t2 = t*t, t3 = t2*t;
      auto a = contour[(i+count-1)%count], b = contour[i],
           c = contour[(i+1)%count], d = contour[(i+2)%count];
      auto curve = [&](float p, float q, float r, float s) {
        return .5f*((2*q)+(-p+r)*t+(2*p-5*q+4*r-s)*t2+(-p+3*q-3*r+s)*t3);
      };
      outline.push_back({curve(a.x,b.x,c.x,d.x),curve(a.y,b.y,c.y,d.y)});
    }
  outline.push_back(outline.front());
  for (int col = 0; col < Columns; ++col) {
    float x = -1 + (col + .5f) * 2 / Columns, top = 2, bottom = -2;
    for (size_t i = 1; i < outline.size(); ++i) {
      auto a = outline[i-1], b = outline[i];
      if ((a.x <= x && b.x > x) || (b.x <= x && a.x > x)) {
        float y = a.y + (b.y-a.y) * (x-a.x) / (b.x-a.x);
        top = (std::min)(top, y); bottom = (std::max)(bottom, y);
      }
    }
    shape[col] = bottom > top ? Slice{top, bottom} : Slice{};
  }
  for (auto &image : images) image = root.AddImage();
}
void BodyHeartVisual::Step(float bpm, float simulationTime) {
  if (!enabled || !std::isfinite(bpm) || !std::isfinite(simulationTime)) return;
  if (previousTime >= 0 && simulationTime >= previousTime) {
    // Integrate BPM instead of time*BPM: changing heart rate never jumps phase.
    phase = std::fmod(phase + (simulationTime - previousTime) *
                      (bpm + previousBpm) / 120.f, 1.f);
  } else phase = 0;
  previousTime = simulationTime;
  previousBpm = (std::max)(bpm, 0.f);
}
void BodyHeartVisual::Draw(HudRoot &root, CameraComponent &camera,
                          const PoseAnimatorComponent *animator, Vector3 fallback,
                          const GameplaySpace &space) {
  if (!enabled) return;
  Vector3 chest = fallback;
  if (animator) animator->TryGetNodeWorldPosition(anchor, chest);
  chest.y += offsetY;
  CameraViewInfo view;
  if (!camera.GetCameraViewInfo(view)) return;
  const Vector3 eye = view.position;
  Vector3 ray = chest - eye;
  const float distance = ray.Length();
  if (distance < camera.GetNearClipDistance() + widthCm) return;
  ray = ray / distance;
  // The player mesh isn't in GameplaySpace; real walls/doors still occlude.
  if (space.CameraDistance(eye, ray, distance, 0) < distance - 3) return;
  const Vector2 canvas = root.CanvasSize();
  auto p = ProjectToHud(camera, chest, canvas);
  if (!p) return;
  const float pixelWidth = camera.GetProjectionMode() == CameraProjectionMode::Orthographic
    ? widthCm * canvas.y / camera.GetOrthographicHeight()
    : widthCm * canvas.y * .5f / ((std::max)(distance, 1.f) *
        std::tan(camera.GetVerticalFovDegrees() * .00872664626f));
  const auto bump = [](float x) { return std::exp(-x*x); };
  // One lub-dub pair per cardiac cycle, 60/BPM seconds long.
  const float beat = bump((phase-.10f)/.055f) + .45f*bump((phase-.28f)/.08f);
  const float size = pixelWidth * (1 + pulseScale * beat);
  for (int layer = 0; layer < 5; ++layer) {
    float spread = 1 + (4-layer)*.13f;
    float alpha = opacity * (layer < 4 ? .025f + .025f*beat : .58f + .28f*beat);
    for (int col = 0; col < Columns; ++col) {
      const float x = -1 + col * 2.f / Columns;
      auto slice = shape[col];
      if (slice.bottom <= slice.top) continue;
      float r = size * .5f * spread;
      float highlight = std::clamp(1 - std::abs(x + .3f)*.65f, .3f, 1.f);
      Vector3 color = layer < 4 ? Vector3{1, .015f, .035f}
        : Vector3{(.48f+.35f*beat)*highlight, .015f+.035f*highlight*beat, .035f};
      root.Set(images[layer*Columns+col], "",
        {p->x + x*r, p->y + (slice.top-.15f)*r},
        {2*r/Columns+.15f, (slice.bottom-slice.top)*r}, {}, alpha, color);
    }
  }
  // Coronary groove running down the front surface gives the small silhouette
  // a visible chamber division without a separate texture or character edit.
  for (int col = 0; col < Columns; ++col) {
    float t = col / float(Columns-1), r = size*.5f;
    root.Set(images[5*Columns+col], "",
      {p->x + (.10f-.38f*t+.12f*std::sin(t*3.14159265f))*r,
       p->y + (-.57f+1.5f*t)*r},
      {size*.032f, size*.025f}, {}, opacity*.45f,
      {.16f+.10f*beat,.008f,.018f});
  }
}
}
