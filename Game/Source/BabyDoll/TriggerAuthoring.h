#pragma once
#include "AssetManager.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "LevelScenario.h"
#include "Mesh/StaticMesh.h"
#include "PrototypeMapComponent.h"
#include "Renderer/Material.h"
#include "World.h"
#include <imgui.h>

class PrototypeTriggerVolumeComponent;
namespace TriggerAuthoring {
inline std::vector<PrototypeTriggerVolumeComponent *> volumes;
inline bool show = true, showEvents = false, panelOpen = true;
inline int floorFilter = 0;
inline const PrototypeTriggerVolumeComponent *inspected = nullptr;
inline int inspectedFrame = -1;
bool ValidSize(Vector3 v);
std::vector<std::string> Lines(const std::string &text, char separator);
std::vector<std::string> EditLines(const std::string &text,
                                          char delimiter);
std::string Join(const std::vector<std::string> &lines, char delimiter);
std::string EventName(const std::string &event);
std::string FlagName(const std::string &flag);
} // namespace TriggerAuthoring

// Game-owned editor-only mesh. A shared file-backed unit frame follows the
// trigger Transform, so native picking, scaling, saving and undo all agree.
class PrototypeTriggerVolumeComponent final : public StaticMeshComponent {
public:
  bool previewEnabled = true;
  mutable ContentItem resolvedItem;
  ~PrototypeTriggerVolumeComponent() override;
  void OnRegister() override {
    StaticMeshComponent::OnRegister();
    TriggerAuthoring::volumes.push_back(this);
  }
  void BeginPlay() override {
    StaticMeshComponent::BeginPlay();
    SetStaticMesh(nullptr);
  }
  ContentItem *Item();
  const ContentItem *Item() const;
  bool Editable() const;
  Vector3 Size() const;
  bool SetSize(Vector3 full);
  Vector3 Position() const {
    return GetGameObject()->GetComponent<TransformComponent>()->GetPosition();
  }
  bool SetPosition(Vector3 p);
  std::string NameFor(const std::string &id) const;
  std::string Summary() const;
  // Only the transient Inspector field reads this adapter. It records UI focus,
  // never object data, undo state or a serializable selection reference.
  std::string InspectSummary() const;
  std::string ConditionPreview() const {
    return TriggerAuthoring::Join(Conditions(), ';');
  }
  std::string ActionPreview() const;
  std::string RegionNote() const;
  std::vector<std::string> Conditions() const;
  std::vector<std::string> Actions() const;
  void Refresh();
};

namespace TriggerAuthoring {
inline void RefreshAll() {
  for (auto *c : volumes)
    c->Refresh();
}
// ImGui panel for editor worlds. Call only while the editor is editing (not in Play).
void DrawPanel();
bool Register(TypeRegistry<Component> &r);
} // namespace TriggerAuthoring
