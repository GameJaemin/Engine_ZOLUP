#include "HideTableStages.h"

#include "AssetManager.h"
#include "GameObject.h"
#include "HidingAuthoring.h"
#include "Animation/AnimationClip.h"
#include "Component/AnimationComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/StaticMeshComponent.h"

#include <algorithm>
#include <vector>

namespace {
// True when node or a descendant draws an art mesh (editor markers do not count).
bool HasArt(const GameObject &node) {
  for (const auto &component : node.GetComponents()) {
    const auto *mesh = dynamic_cast<const StaticMeshComponent *>(component.get());
    if (mesh && !dynamic_cast<const PrototypeHidingAnchorComponent *>(mesh) && mesh->GetStaticMesh())
      return true;
  }
  for (const auto *child : node.GetChildren())
    if (HasArt(*child))
      return true;
  return false;
}

void Show(GameObject &node, bool shown) {
  if (node.IsActiveSelf() != shown)
    node.SetActive(shown);
}

// Plays the first clip of every model under node once; jumps to its end unless live.
void PlayClips(GameObject &node, bool live) {
  if (auto *animation = node.GetComponent<AnimationComponent>()) {
    const auto &model = animation->GetModel();
    if (model && !model->animations.empty() && model->animations.front()) {
      const auto &clip = model->animations.front();
      if (animation->Play(clip, false) && !live)
        animation->Tick(clip->duration);
    }
  }
  for (auto *child : node.GetChildren())
    PlayClips(*child, live);
}
} // namespace

bool HideTableStages::Register(ComponentTypeRegistry &registry) {
  using S = HideTableStageComponent;
  if (!registry.Register<S, Component>(
          "HideTableStageComponent",
          {.description = "은신 테이블이 부서질 때 보일 아트 칸. 메시나 모델을 넣는다. 비어 있으면 임시 모습"}))
    return false;
  return registry.AddField<S>(
      "stage", [](const S &c) { return c.stage; },
      [](S &c, int v) {
        if (v < 0 || v > 1)
          return false;
        c.stage = v;
        return true;
      },
      {.displayName = "단계", .enumNames = {"망가짐 (첫 내리치기 후)", "파편 (부서진 뒤, 애니메이션 첫 클립 1회 재생)"}});
}

bool HideTableStages::Apply(GameObject &root, int stage, bool live) {
  std::vector<GameObject *> intact, slots[2];
  for (auto *child : root.GetChildren()) {
    if (child->IsPendingDestroy() || child->GetComponent<PrototypeHidingAnchorComponent>())
      continue;
    if (const auto *slot = child->GetComponent<HideTableStageComponent>())
      slots[std::clamp(slot->stage, 0, 1)].push_back(child);
    else if (HasArt(*child))
      intact.push_back(child);
  }
  const int shown = stage - 1; // slot index for this stage, -1 = intact
  const bool art = shown >= 0 && std::any_of(slots[shown].begin(), slots[shown].end(),
                                             [](const GameObject *o) { return HasArt(*o); });
  for (auto *o : intact)
    Show(*o, !art);
  for (int i = 0; i < 2; ++i)
    for (auto *o : slots[i])
      Show(*o, art && i == shown);
  if (art && stage == 2)
    for (auto *o : slots[1])
      PlayClips(*o, live);
  return art;
}
