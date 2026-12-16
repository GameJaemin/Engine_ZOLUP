#include "ConditionGlowComponent.h"

#include "Component/SplineComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/AABB.h"
#include "GameObject.h"
#include "Image/Image.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/Material.h"
#include "Texture/Texture2D.h"
#include "Texture/TexturePixelData.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

namespace {
std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
    s.remove_suffix(1);
  return s;
}

std::vector<std::string_view> SplitList(std::string_view text) {
  std::vector<std::string_view> tokens;
  for (std::string_view rest = text; !rest.empty();) {
    const std::size_t comma = rest.find(',');
    if (const std::string_view token = Trim(rest.substr(0, comma)); !token.empty())
      tokens.push_back(token);
    if (comma == std::string_view::npos)
      break;
    rest.remove_prefix(comma + 1);
  }
  return tokens;
}

bool MatchOne(const std::string &name, std::string_view pattern) {
  if (!pattern.empty() && pattern.back() == '*')
    return name.starts_with(pattern.substr(0, pattern.size() - 1));
  return name == pattern;
}

// 포함 목록 중 하나와 맞고, !로 시작하는 제외 목록과는 하나도 맞지 않으면 고른다.
bool Matches(const std::string &name, const std::vector<std::string_view> &patterns) {
  bool picked = false;
  for (const std::string_view pattern : patterns) {
    if (pattern.front() == '!') {
      if (MatchOne(name, Trim(pattern.substr(1))))
        return false;
    } else if (!picked && MatchOne(name, pattern))
      picked = true;
  }
  return picked;
}

std::byte EncodeSrgb(float linear) {
  const float v = std::clamp(linear, 0.0f, 1.0f);
  const float encoded = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
  return static_cast<std::byte>(std::lround(encoded * 255.0f));
}

// 발광 텍스처: 선형 색 한 픽셀을 sRGB로 담는다(재질 발광 텍스처 형식).
std::shared_ptr<const Texture2D> SolidEmissive(const Vector3 &linear) {
  Image image{1, 1, {EncodeSrgb(linear.x), EncodeSrgb(linear.y), EncodeSrgb(linear.z), std::byte{255}}};
  Texture2D texture("ConditionGlow", std::string());
  if (!texture.Initialize(std::move(image), TextureFormat::RGBA8SRGB))
    return nullptr;
  return std::make_shared<const Texture2D>(std::move(texture));
}

float Distance(const Vector3 &a, const Vector3 &b) {
  const Vector3 d{a.x - b.x, a.y - b.y, a.z - b.z};
  return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
}

// 꺾은선에서 point와 가장 가까운 자리까지 첫 점부터 따라간 거리(cm)다.
float AlongCurve(const std::vector<Vector3> &curve, const Vector3 &point) {
  float best = 1e30f, bestAlong = 0.0f, walked = 0.0f;
  for (std::size_t i = 0; i + 1 < curve.size(); ++i) {
    const Vector3 &a = curve[i], &b = curve[i + 1];
    const Vector3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
    const float length2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
    float t = 0.0f;
    if (length2 > 1e-6f)
      t = std::clamp(((point.x - a.x) * ab.x + (point.y - a.y) * ab.y + (point.z - a.z) * ab.z) / length2, 0.0f, 1.0f);
    const Vector3 closest{a.x + ab.x * t, a.y + ab.y * t, a.z + ab.z * t};
    const float length = std::sqrt(length2);
    if (const float d = Distance(closest, point); d < best) {
      best = d;
      bestAlong = walked + length * t;
    }
    walked += length;
  }
  return bestAlong;
}
} // namespace

ConditionGlowComponent::ConditionGlowComponent() { primaryTick.canEverTick = true; }

ConditionGlowComponent::~ConditionGlowComponent() = default;

SplineComponent *ConditionGlowComponent::GetPath() const { return path.Get(); }

void ConditionGlowComponent::SetPath(SplineComponent *newPath) { path = newPath; }

void ConditionGlowComponent::BeginPlay() {
  Component::BeginPlay();
  found.clear();
  levels.clear();
  resolved = false;
  on = false;
  reverse = false;
  wasWanted = false;
  settled = false;
  front = 0.0f;
  travel = 0.0f;
  // 플레이 시작 직후 게임이 월드를 직렬화하므로 재질은 그 뒤에 바꾼다(ScreenVideoComponent와 같다).
  startDelay = 0.5f;
}

void ConditionGlowComponent::EndPlay() {
  // 월드가 내려가는 중이면 대상 오브젝트가 먼저 사라졌을 수 있어 재질은 되돌리지 않는다(플레이 월드와 함께 버려진다).
  found.clear();
  levels.clear();
  Component::EndPlay();
}

void ConditionGlowComponent::Follow(bool active, bool reversed) {
  on = active;
  reverse = reversed;
}

bool ConditionGlowComponent::Glows(const Material &material) const {
  const std::vector<std::string_view> filters = SplitList(materialFilter);
  if (filters.empty())
    return true;
  const std::string &name = material.GetName();
  const std::string &assetPath = material.GetPath();
  return std::any_of(filters.begin(), filters.end(), [&](std::string_view f) {
    return name.find(f) != std::string::npos || assetPath.find(f) != std::string::npos;
  });
}

void ConditionGlowComponent::Resolve() {
  Restore();
  found.clear();
  resolved = true;
  resolvedTargets = targets;
  resolvedFilter = materialFilter;
  resolvedPath = path.Get();
  const std::vector<std::string_view> patterns = SplitList(targets);
  if (patterns.empty())
    return;

  Vector3 origin{};
  if (const auto *transform = GetGameObject()->GetComponent<TransformComponent>())
    origin = transform->GetWorldPosition();
  std::vector<Vector3> curve;
  if (resolvedPath)
    curve = resolvedPath->GetCurvePositions();

  // 이름이 맞는 오브젝트와 그 자손의 메시를 모은다. 같은 메시를 두 번 넣지 않는다.
  std::vector<GameObject *> stack;
  for (const auto &object : GetGameObject()->GetWorld().GetGameObjects())
    if (!object->IsPendingDestroy() && Matches(object->GetName(), patterns))
      stack.push_back(object.get());
  while (!stack.empty()) {
    GameObject *object = stack.back();
    stack.pop_back();
    for (GameObject *child : object->GetChildren())
      stack.push_back(child);
    auto *mesh = object->GetComponent<StaticMeshComponent>();
    if (!mesh || !mesh->GetStaticMesh() ||
        std::any_of(found.begin(), found.end(), [mesh](const Target &t) { return t.mesh == mesh; }))
      continue;
    // 빛날 슬롯이 하나도 없는 메시(검은 이음부 등)는 건드리지 않는다.
    bool any = false;
    for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount() && !any; ++slot)
      if (const auto &material = mesh->GetActiveMaterial(slot))
        any = Glows(*material);
    if (!any)
      continue;
    Target target{.object = object, .mesh = mesh};
    target.originals.assign(mesh->GetMaterials().begin(), mesh->GetMaterials().end());
    if (const auto *transform = object->GetComponent<TransformComponent>()) {
      const AABB bounds = mesh->GetStaticMesh()->CalculateLocalBounds().Transformed(transform->GetWorldMatrix());
      const Vector3 center = bounds.GetCenter();
      target.distanceCm = curve.size() >= 2 ? AlongCurve(curve, center) : Distance(center, origin);
    }
    found.push_back(std::move(target));
  }
}

const std::vector<std::shared_ptr<const Material>> &
ConditionGlowComponent::Levels(const std::shared_ptr<const Material> &source) {
  auto &list = levels[source.get()];
  if (!list.empty())
    return list;
  // 원래 재질을 복사해 발광 텍스처만 바꾼다. 경로는 원본 그대로 둔다(플레이 중 월드를 직렬화할 때 재질 경로가 있어야 한다).
  const Vector3 tint{std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f)};
  for (int step = 1; step <= levelsSteps; ++step) {
    const float b = static_cast<float>(step) / static_cast<float>(levelsSteps);
    auto glow = std::make_shared<Material>(source->GetName(), source->GetPath(), source->parameters);
    glow->parameters.emissiveTexture = SolidEmissive({tint.x * b, tint.y * b, tint.z * b});
    // 밝기 단계는 텍스처 색에 담았으므로 배율은 1로 둔다. 원래 재질의 세기가 0이어도 빛나게 한다.
    glow->parameters.emissiveStrength = 1.0f;
    list.push_back(std::move(glow));
  }
  return list;
}

void ConditionGlowComponent::Show(Target &target, int step) {
  if (target.shownStep == step || target.object->IsPendingDestroy())
    return;
  StaticMeshComponent *mesh = target.mesh;
  if (step <= 0) {
    mesh->SetMaterials(target.originals);
    target.shownStep = 0;
    return;
  }
  const auto &meshMaterials = mesh->GetStaticMesh()->materials;
  for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount(); ++slot) {
    std::shared_ptr<const Material> source;
    if (slot < target.originals.size() && target.originals[slot])
      source = target.originals[slot];
    else if (slot < meshMaterials.size())
      source = meshMaterials[slot];
    if (!source || !Glows(*source))
      continue;
    const auto &list = Levels(source);
    if (step <= static_cast<int>(list.size()))
      mesh->SetMaterial(slot, list[step - 1]);
  }
  target.shownStep = step;
}

void ConditionGlowComponent::Restore() {
  for (Target &target : found)
    Show(target, 0);
}

void ConditionGlowComponent::Tick(float deltaTime) {
  Component::Tick(deltaTime);
  if (startDelay > 0.0f) {
    startDelay -= deltaTime;
    return;
  }
  const bool wanted = condition.empty() || on;
  const bool anyLit = std::any_of(found.begin(), found.end(), [](const Target &t) { return t.lit > 0.0f; });
  if (!wanted && !anyLit) {
    wasWanted = false;
    settled = true;
    Restore();
    return;
  }
  // 플레이 중 Inspector에서 대상, 재질 필터, 경로를 바꾸면 다시 찾는다.
  if (!resolved || resolvedTargets != targets || resolvedFilter != materialFilter || resolvedPath != path.Get())
    Resolve();
  // 색이나 단계 수가 바뀌면 발광 사본을 다시 만든다. 지금 걸린 사본은 원래 재질로 돌린 뒤 다시 건다.
  const int wantSteps = std::clamp(steps, 2, 64);
  if (levelsSteps != wantSteps || levelsColor.x != color.x || levelsColor.y != color.y || levelsColor.z != color.z) {
    Restore();
    levels.clear();
    levelsSteps = wantSteps;
    levelsColor = color;
  }

  // 켜지기 시작하면 흐름 방향 앞쪽 조각부터 차례로 불을 붙인다.
  // 플레이 시작 뒤 첫 판정에서 이미 켜져 있으면(체크포인트 불러오기) 차례 없이 바로 켠다.
  const float flow = reverse ? -pulseSpeedCm : pulseSpeedCm;
  if (wanted && !wasWanted) {
    revealForward = flow >= 0.0f;
    front = settled ? 0.0f : 1e30f;
    if (!settled)
      for (Target &target : found)
        target.lit = 1.0f;
  }
  wasWanted = wanted;
  settled = true;
  if (wanted)
    front = revealSpeedCm > 0.0f ? (std::min)(front + revealSpeedCm * deltaTime, 1e30f) : 1e30f;
  float nearest = 1e30f, farthest = -1e30f;
  for (const Target &target : found) {
    nearest = (std::min)(nearest, target.distanceCm);
    farthest = (std::max)(farthest, target.distanceCm);
  }
  const float fadeIn = deltaTime / (std::max)(fadeInSeconds, 0.001f);
  const float fadeOut = deltaTime / (std::max)(fadeOutSeconds, 0.001f);
  for (Target &target : found) {
    const float reached = revealForward ? target.distanceCm - nearest : farthest - target.distanceCm;
    const bool lightUp = wanted && reached <= front;
    target.lit = std::clamp(target.lit + (lightUp ? fadeIn : -fadeOut), 0.0f, 1.0f);
  }

  travel += flow * deltaTime;
  const float depth = std::clamp(pulseAmount, 0.0f, 1.0f);
  const float length = (std::max)(pulseLengthCm, 1.0f);
  const float strength = std::clamp(intensity, 0.0f, 1.0f);
  constexpr float tau = 2.0f * std::numbers::pi_v<float>;
  for (Target &target : found) {
    // 경로 앞쪽에서 뒤쪽으로(또는 이 오브젝트에서 바깥으로) 흐르는 물결. 마루에서 1, 골에서 1 - depth.
    const float wave = 0.5f + 0.5f * std::sin(tau * (target.distanceCm - travel) / length);
    const float brightness = target.lit * strength * (1.0f - depth + depth * wave);
    Show(target, static_cast<int>(std::lround(brightness * static_cast<float>(levelsSteps))));
  }
}

bool ConditionGlowComponent::Register(TypeRegistry<Component> &registry) {
  using C = ConditionGlowComponent;
  if (!registry.Register<C, Component>(
          "ConditionGlowComponent",
          {.description = "조건 발광. 시나리오 조건이 참이 되면 지정한 오브젝트(배관 조각 등)의 메시를 빛나게 하고, 전류 경로를 따라 흐르는 맥동을 준다"}))
    return false;
  const auto text = [&](const char *name, std::string C::*field, const char *label) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field](C &c, std::string v) {
          c.*field = std::move(v);
          return true;
        },
        {.displayName = label});
  };
  const auto number = [&](const char *name, float C::*field, const char *label, float lo, float hi, float speed) {
    return registry.AddField<C>(
        name, [field](const C &c) { return c.*field; },
        [field, lo, hi](C &c, float v) {
          if (!(v >= lo && v <= hi))
            return false;
          c.*field = v;
          return true;
        },
        {.displayName = label, .dragSpeed = speed, .minValue = lo, .maxValue = hi});
  };
  return text("condition", &C::condition, "켜는 조건 (시나리오, 예: upper.power · 비우면 바로 켬)") &&
         text("reverseCondition", &C::reverseCondition, "흐름을 뒤집는 조건 (비우면 안 뒤집음)") &&
         text("targets", &C::targets, "빛낼 오브젝트 이름 (쉼표로 구분, 끝 *는 앞부분 일치, 앞 !는 제외)") &&
         text("materialFilter", &C::materialFilter, "빛낼 재질 이름 (쉼표로 구분, 예: Red · 비우면 모두)") &&
         registry.AddField<C>("path", &C::GetPath, &C::SetPath, {.displayName = "전류 경로 (스플라인, 처음 점 → 끝 점으로 흐름)"}) &&
         registry.AddField<C>(
             "color", [](const C &c) { return c.color; },
             [](C &c, Vector3 v) {
               if (!(v.x >= 0 && v.x <= 1 && v.y >= 0 && v.y <= 1 && v.z >= 0 && v.z <= 1))
                 return false;
               c.color = v;
               return true;
             },
             {.displayName = "발광 색 (0~1)", .isColor = true}) &&
         number("intensity", &C::intensity, "발광 세기 (0~1)", 0.0f, 1.0f, 0.01f) &&
         number("fadeInSeconds", &C::fadeInSeconds, "켜지는 시간 (초)", 0.0f, 10.0f, 0.01f) &&
         number("fadeOutSeconds", &C::fadeOutSeconds, "꺼지는 시간 (초)", 0.0f, 10.0f, 0.01f) &&
         number("pulseAmount", &C::pulseAmount, "맥동 깊이 (0 = 일정, 1 = 사이가 꺼짐)", 0.0f, 1.0f, 0.01f) &&
         number("pulseLengthCm", &C::pulseLengthCm, "맥동 길이 (cm)", 10.0f, 10000.0f, 1.0f) &&
         number("pulseSpeedCm", &C::pulseSpeedCm, "맥동 흐름 속도 (cm/s, 음수면 반대로)", -10000.0f, 10000.0f, 1.0f) &&
         number("revealSpeedCm", &C::revealSpeedCm, "켜질 때 조각마다 차례로 번지는 속도 (cm/s, 0 = 한꺼번에)", 0.0f, 10000.0f, 1.0f) &&
         registry.AddField<C>(
             "steps", [](const C &c) { return c.steps; },
             [](C &c, int v) {
               if (v < 2 || v > 64)
                 return false;
               c.steps = v;
               return true;
             },
             {.displayName = "밝기 단계 수 (2~64)", .minValue = 2.0f, .maxValue = 64.0f});
}
