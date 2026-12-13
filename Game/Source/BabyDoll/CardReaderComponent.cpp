#include "CardReaderComponent.h"

#include "AssetManager.h"
#include "GameObject.h"
#include "Component/LightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Core/Log.h"

#include <algorithm>
#include <format>

namespace {
std::vector<CardReaderComponent *> &Live() {
  static std::vector<CardReaderComponent *> readers;
  return readers;
}

void Gather(GameObject &node, const std::string &part, std::vector<GameObject *> &out) {
  for (auto *child : node.GetChildren()) {
    if (child->IsPendingDestroy())
      continue;
    if (!part.empty() && child->GetName().find(part) != std::string::npos)
      out.push_back(child);
    else
      Gather(*child, part, out);
  }
}

void Paint(GameObject &node, const std::shared_ptr<const Material> &material, bool lit) {
  for (const auto &component : node.GetComponents()) {
    if (auto *mesh = dynamic_cast<StaticMeshComponent *>(component.get())) {
      if (material && mesh->GetStaticMesh())
        for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount(); ++slot)
          mesh->SetMaterial(slot, material);
    } else if (auto *light = dynamic_cast<LightComponent *>(component.get()))
      light->SetEnabled(lit);
  }
  for (auto *child : node.GetChildren())
    Paint(*child, material, lit);
}

std::shared_ptr<const Material> Load(const std::string &path) {
  if (path.empty())
    return nullptr;
  auto material = AssetManager::Get().LoadMaterial(path);
  if (!material)
    Log::Write(LogLevel::Warning, "CardReader", std::format("LED material not found: {}", path));
  return material;
}
} // namespace

CardReaderComponent::~CardReaderComponent() { std::erase(Live(), this); }

void CardReaderComponent::BeginPlay() {
  Component::BeginPlay();
  if (std::find(Live().begin(), Live().end(), this) == Live().end())
    Live().push_back(this);
  state = 0;
  remaining = 0;
  held = false;
  Apply();
}

void CardReaderComponent::EndPlay() {
  std::erase(Live(), this);
  Component::EndPlay();
}

void CardReaderComponent::Tick(float deltaTime) {
  Component::Tick(deltaTime);
  if (state == 0 || held)
    return;
  remaining -= deltaTime;
  if (remaining <= 0) {
    state = 0;
    Apply();
  }
}

void CardReaderComponent::Show(bool accepted) {
  if (held)
    return;
  state = accepted ? 2 : 1;
  remaining = (std::max)(0.05f, showSeconds);
  Apply();
}

void CardReaderComponent::Hold(bool on) {
  if (!HasBegunPlay() || on == held)
    return;
  held = on;
  state = on ? 2 : 0;
  remaining = 0;
  Apply();
}

void CardReaderComponent::Collect() {
  if (collected)
    return;
  collected = true;
  if (auto *owner = GetGameObject()) {
    Gather(*owner, redName, reds);
    Gather(*owner, greenName, greens);
  }
  if (reds.empty() || greens.empty())
    Log::Write(LogLevel::Warning, "CardReader",
               std::format("'{}': LED objects not found (red {}, green {})",
                           GetGameObject() ? GetGameObject()->GetName() : std::string(), reds.size(), greens.size()));
}

void CardReaderComponent::Apply() {
  Collect();
  // 평상시(0)와 거부(1)는 빨간 LED가 켜진 상태다. 카드를 인식한 동안(2)만 초록으로 바뀐다.
  const bool redLit = state != 2;
  const auto red = Load(redLit ? redOnMaterial : redOffMaterial);
  const auto green = Load(state == 2 ? greenOnMaterial : greenOffMaterial);
  for (auto *o : reds)
    Paint(*o, red, redLit);
  for (auto *o : greens)
    Paint(*o, green, state == 2);
}

int CardReaderComponent::Notify(const std::string &id, bool accepted) {
  if (id.empty())
    return 0;
  int shown = 0;
  for (auto *reader : Live())
    if (reader->linkedID == id) {
      reader->Show(accepted);
      ++shown;
    }
  return shown;
}

bool CardReaderComponent::Register(TypeRegistry<Component> &registry) {
  using C = CardReaderComponent;
  if (!registry.Register<C, Component>(
          "CardReaderComponent",
          {.description = "카드 리더기 LED. 평상시와 카드 없이 상호작용하면 빨강, 카드를 인식하면 showSeconds 동안 초록"}))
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
  return text("linkedID", &C::linkedID, "반응할 상호작용 designID") &&
         text("redOffMaterial", &C::redOffMaterial, "빨간 LED 꺼짐 재질") &&
         text("redOnMaterial", &C::redOnMaterial, "빨간 LED 켜짐 재질") &&
         text("greenOffMaterial", &C::greenOffMaterial, "초록 LED 꺼짐 재질") &&
         text("greenOnMaterial", &C::greenOnMaterial, "초록 LED 켜짐 재질") &&
         text("redName", &C::redName, "빨간 LED 이름 포함") &&
         text("greenName", &C::greenName, "초록 LED 이름 포함") &&
         text("greenCondition", &C::greenCondition, "초록 유지 시나리오 조건 (예: fired:TRG02_15)") &&
         registry.AddField<C>(
             "showSeconds", [](const C &c) { return c.showSeconds; },
             [](C &c, float v) {
               if (!(v > 0 && v <= 60))
                 return false;
               c.showSeconds = v;
               return true;
             },
             {.displayName = "표시 시간(초)"});
}
