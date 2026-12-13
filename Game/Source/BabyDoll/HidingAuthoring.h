#pragma once
#include "Component/StaticMeshComponent.h"
#include "HideTableComponent.h"
#include "Paths.h"
#include "TriggerAuthoring.h"
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <fstream>
#include <set>

class PrototypeHidingAnchorComponent;
class PrototypeHidingAuthoringComponent;
namespace HidingAuthoring {
inline std::vector<PrototypeHidingAnchorComponent *> anchors;
inline std::vector<PrototypeHidingAuthoringComponent *> owners;
inline const Component *inspected = nullptr;
inline int inspectedFrame = -1;
inline bool show = true, panelOpen = true;
inline int floorFilter = 0;
// Entry / exit directions in mask bit order, seen from the hiding point toward
// the entry (or exit) marker: 1 front (that marker's side), 2 right, 4 back,
// 8 left. The entry marker edits hidingEntryMask, the exit marker
// hidingExitMask.
inline const char *DirectionLabel(int d) {
  return d == 0 ? "앞" : d == 1 ? "오른쪽" : d == 2 ? "뒤" : "왼쪽";
}
// Anchor kinds: 0 entry, 1 hide, 2 authored exit. All three are dragged.
inline const char *Label(int kind) {
  return kind == 0 ? "진입 위치" : kind == 1 ? "숨는 위치" : "지정 탈출 위치";
}
inline constexpr int AnchorKinds = 3;
// Mask a marker edits (entry or exit); the hiding point has none.
inline int MarkerMask(const ContentItem &i, int kind) {
  return kind == 0 ? i.EffectiveEntryMask() : kind == 2 ? i.hidingExitMask : 0;
}
inline bool Finite(Vector3 p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
inline Vector3 RawPoint(const ContentItem &i, int kind) {
  return kind == 0 ? i.entryPoint : kind == 1 ? i.hidePoint : i.exitPoint;
}
inline void RawSet(ContentItem &i, int kind, Vector3 p) {
  (kind == 0 ? i.entryPoint : kind == 1 ? i.hidePoint : i.exitPoint) = p;
}
Vector3 Point(const PrototypePlacementComponent &, int);
bool SetPoint(PrototypePlacementComponent &, int, Vector3);
ContentItem SnapshotItem(const PrototypePlacementComponent &);
std::string Status(const GameObject *root);
void RefreshAll();
} // namespace HidingAuthoring

// Direct children are the canonical editable anchor transforms. Reflection and
// Play read them synchronously: saving during a gizmo drag cannot save stale
// placement points, and native undo snapshots contain both representations.
class PrototypeHidingAnchorComponent final : public StaticMeshComponent {
public:
  int kind = 0;
  // Editor icon state Refresh last chose: "Entry", "Hide", "Clear",
  // "Alternative", "Blocked" or "Disabled". nullptr while the marker is hidden.
  const char *markerState = nullptr;
  ~PrototypeHidingAnchorComponent() override;
  void OnRegister() override {
    StaticMeshComponent::OnRegister();
    HidingAuthoring::anchors.push_back(this);
  }
  void BeginPlay() override {
    StaticMeshComponent::BeginPlay();
    SetStaticMesh(nullptr);
  }
  const GameObject *Root() const {
    return GetGameObject() ? GetGameObject()->GetParent() : nullptr;
  }
  const PrototypePlacementComponent *Placement() const;
  Vector3 Position() const {
    return GetGameObject()->GetComponent<TransformComponent>()->GetPosition();
  }
  PrototypePlacementComponent *Placement();
  bool SetPosition(Vector3 p);
  std::string Inspect() const;
  void Refresh();
};

class PrototypeHidingAuthoringComponent final : public Component {
public:
  bool previewEnabled = true;
  ~PrototypeHidingAuthoringComponent() override;
  void OnRegister() override { HidingAuthoring::owners.push_back(this); }
  const PrototypePlacementComponent *Placement() const;
  PrototypePlacementComponent *Placement();
  bool Ready() const;
  bool CreateMarkers(bool create);
  std::string Inspect() const;
};

namespace HidingAuthoring {
PrototypeHidingAnchorComponent *Anchor(const GameObject *root,
                                              int kind);
Vector3 Point(const PrototypePlacementComponent &p, int kind);
bool SetPoint(PrototypePlacementComponent &p, int kind, Vector3 v);
ContentItem SnapshotItem(const PrototypePlacementComponent &p);
struct Report {
  bool entryClear = false, hideClear = false, literalExitClear = false,
       canEnter = false, enabled = true;
  std::vector<Vector3> exits;
  // All four directions, including the ones the mask turns off (world cm).
  std::array<HideTableComponent::ExitCandidate, 4> directions;
  // The four entry directions (safe = a player can stand there and walk in).
  std::array<HideTableComponent::ExitCandidate, 4> entries;
};
struct Cache {
  size_t fingerprint = 0;
  bool valid = false;
  GameplaySpace space;
  std::map<const GameObject *, Report> reports;
  float radius = 28, height = 120;
};
inline std::map<const World *, Cache> caches;
float Radius();
Report Evaluate(const ContentItem &i, const GameplaySpace &space,
                       size_t own, float radius, float height);
const Report *GetReport(const GameObject *root);
std::string Status(const GameObject *root);
void Rebuild(const World &world);
void RefreshAll();
} // namespace HidingAuthoring

namespace HidingAuthoring {
const GameObject *SelectedRoot();
// ImGui panel for editor worlds. Call every frame while the editor is editing
// (not in Play): it also refreshes the marker states the viewport draws next frame.
void DrawPanel();
bool Register(TypeRegistry<Component> &r);
} // namespace HidingAuthoring
