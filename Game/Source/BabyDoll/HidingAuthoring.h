#pragma once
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
  ~PrototypeHidingAnchorComponent() override {
    std::erase(HidingAuthoring::anchors, this);
    if (HidingAuthoring::inspected == this)
      HidingAuthoring::inspected = nullptr;
  }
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
  const PrototypePlacementComponent *Placement() const {
    auto *root = Root();
    auto *p =
        root ? root->GetComponent<PrototypePlacementComponent>() : nullptr;
    return p && p->item.behavior == ContentBehavior::Hiding ? p : nullptr;
  }
  Vector3 Position() const {
    return GetGameObject()->GetComponent<TransformComponent>()->GetPosition();
  }
  PrototypePlacementComponent *Placement() {
    return const_cast<PrototypePlacementComponent *>(
        std::as_const(*this).Placement());
  }
  bool SetPosition(Vector3 p) {
    auto *c = Placement();
    return c && kind <= 2 && HidingAuthoring::SetPoint(*c, kind, p);
  }
  std::string Inspect() const {
    HidingAuthoring::inspected = this;
    HidingAuthoring::inspectedFrame = ImGui::GetFrameCount();
    return std::string(HidingAuthoring::Label(kind)) + " / " +
           HidingAuthoring::Status(Root());
  }
  void Refresh();
};

class PrototypeHidingAuthoringComponent final : public Component {
public:
  bool previewEnabled = true;
  ~PrototypeHidingAuthoringComponent() override {
    std::erase(HidingAuthoring::owners, this);
    if (HidingAuthoring::inspected == this)
      HidingAuthoring::inspected = nullptr;
  }
  void OnRegister() override { HidingAuthoring::owners.push_back(this); }
  const PrototypePlacementComponent *Placement() const {
    return GetGameObject()
               ? GetGameObject()->GetComponent<PrototypePlacementComponent>()
               : nullptr;
  }
  PrototypePlacementComponent *Placement() {
    return const_cast<PrototypePlacementComponent *>(
        std::as_const(*this).Placement());
  }
  bool Ready() const;
  bool CreateMarkers(bool create);
  std::string Inspect() const {
    HidingAuthoring::inspected = this;
    HidingAuthoring::inspectedFrame = ImGui::GetFrameCount();
    return HidingAuthoring::Status(GetGameObject());
  }
};

namespace HidingAuthoring {
inline PrototypeHidingAnchorComponent *Anchor(const GameObject *root,
                                              int kind) {
  if (root)
    for (auto *child : root->GetChildren())
      if (auto *c = child->GetComponent<PrototypeHidingAnchorComponent>();
          c && c->kind == kind && !child->IsPendingDestroy())
        return c;
  return nullptr;
}
inline Vector3 Point(const PrototypePlacementComponent &p, int kind) {
  if (p.item.behavior == ContentBehavior::Hiding)
    if (auto *a = Anchor(p.GetGameObject(), kind))
      return a->Position();
  return RawPoint(p.item, kind);
}
inline bool SetPoint(PrototypePlacementComponent &p, int kind, Vector3 v) {
  if (kind < 0 || kind > 2 || !Finite(v) ||
      (p.GetGameObject() && p.GetGameObject()->GetWorld().HasBegunPlay()))
    return false;
  RawSet(p.item, kind, v);
  if (auto *a = Anchor(p.GetGameObject(), kind))
    a->GetGameObject()->GetComponent<TransformComponent>()->SetPosition(v);
  return true;
}
inline ContentItem SnapshotItem(const PrototypePlacementComponent &p) {
  auto i = p.Export();
  for (int k = 0; k < 3; ++k)
    RawSet(i, k, Point(p, k));
  return i;
}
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
inline float Radius() {
  static std::filesystem::file_time_type stamp{};
  static float radius = 28;
  std::filesystem::path path;
  Paths::GetAbsolutePath("Game/Content/BabyDoll/LevelDesign/Rules.json", path);
  std::error_code ec;
  auto current = std::filesystem::last_write_time(path, ec);
  if (!ec && current != stamp) {
    stamp = current;
    std::ifstream file(path);
    std::string text((std::istreambuf_iterator<char>(file)), {});
    rapidjson::Document d;
    d.Parse(text.c_str());
    if (d.IsObject() && d.HasMember("playerRadius") &&
        d["playerRadius"].IsNumber()) {
      float r = d["playerRadius"].GetFloat();
      if (std::isfinite(r) && r > 0 && r <= 10000)
        radius = r;
    }
  }
  return radius;
}
inline Report Evaluate(const ContentItem &i, const GameplaySpace &space,
                       size_t own, float radius, float height) {
  Report r;
  r.enabled = i.enabled;
  auto matrix = i.transform.ToMatrix();
  HideTableComponent prop;
  prop.authored = true;
  prop.center = matrix.TransformPoint(i.hidePoint);
  prop.authoredExit = matrix.TransformPoint(i.exitPoint);
  prop.interactionPosition = matrix.TransformPoint(i.entryPoint);
  prop.exitMask = i.hidingExitMask;
  prop.entryMask = i.EffectiveEntryMask();
  prop.obstacleIndex = own;
  auto supported = [&](Vector3 p) {
    auto h = space.GroundHeight(p, p.y);
    return h && std::abs(*h - p.y) < 1.f;
  };
  auto route = space;
  if (own < route.obstacles.size())
    route.obstacles[own].enabled = false;
  r.entryClear = supported(prop.interactionPosition) &&
                 space.IsFree(prop.interactionPosition, radius, height);
  r.hideClear = supported(prop.center) && route.IsFree(prop.center, radius, 45);
  r.literalExitClear =
      supported(prop.authoredExit) &&
      space.IsFree(prop.authoredExit, radius, height) &&
      route.CanTraverse(prop.center, prop.authoredExit, radius, 45);
  r.directions = prop.ExitCandidates(space, radius, height);
  r.entries = prop.EntryCandidates(space, radius, height);
  r.exits =
      prop.AvailableExits(space, radius, height, &prop.interactionPosition);
  // Enterable when any allowed entry direction has a clear way in.
  for (int d = 0; d < 4; ++d)
    if (r.entries[d].allowed) {
      auto at = d == 0 ? prop.interactionPosition : r.entries[d].position;
      r.entries[d].safe = r.entries[d].safe &&
                          prop.CanEnter(at, space, radius, height);
      if (d == 0)
        r.entries[d].safe = prop.CanEnter(at, space, radius, height);
      r.canEnter = r.canEnter || r.entries[d].safe;
    }
  return r;
}
inline const Report *GetReport(const GameObject *root) {
  if (!root)
    return nullptr;
  auto w = caches.find(&root->GetWorld());
  if (w == caches.end())
    return nullptr;
  auto r = w->second.reports.find(root);
  return r == w->second.reports.end() ? nullptr : &r->second;
}
inline std::string Status(const GameObject *root) {
  auto *p = root ? root->GetComponent<PrototypePlacementComponent>() : nullptr;
  if (!p || p->item.behavior != ContentBehavior::Hiding)
    return "PrototypePlacementComponent의 Hiding 설정이 필요합니다.";
  auto *r = GetReport(root);
  if (!r)
    return "판정 준비 중";
  if (!r->enabled)
    return "비활성 은신처";
  if (!r->hideClear)
    return "막힘: 숨는 위치가 바닥/다른 충돌과 겹칩니다.";
  if (r->exits.empty())
    return "출구 막힘: 허용된 방향에 서서 나갈 공간/경로가 없습니다.";
  if (!r->entryClear)
    return "진입 막힘: 진입 위치에 서기 공간/바닥이 없습니다.";
  if (!r->canEnter)
    return "진입 경로 막힘: 위치/방향 제한과 주변 충돌을 확인하세요.";
  if (!r->literalExitClear)
    return "대체 탈출 가능: 지정 탈출점은 막혔지만 안전한 출구가 있습니다.";
  return "출입 가능: 진입 경로와 안전한 탈출 위치 확인됨";
}
inline void Rebuild(const World &world) {
  ContentSceneState scene;
  scene.absolutePlacements = true;
  scene.document.independent = true;
  scene.originalSpace.baseGroundEnabled = false;
  std::vector<const GameObject *> objects;
  size_t hash = 1;
  auto combine = [&](size_t value) {
    hash ^= value + 0x9e3779b9 + (hash << 6) + (hash >> 2);
  };
  auto vector = [&](Vector3 v) {
    for (float x : {v.x, v.y, v.z})
      combine(std::bit_cast<unsigned>(x));
  };
  for (const auto &o : world.GetGameObjects())
    if (auto *p = o->GetComponent<PrototypePlacementComponent>()) {
      if (o->IsPendingDestroy())
        continue;
      auto i = SnapshotItem(*p);
      i.id = o->GetObjectID().ToString();
      i.transform = o->GetComponent<TransformComponent>()->GetWorldTransform();
      combine(std::hash<std::string>{}(i.id));
      // Native Undo may recreate identical IDs/poses inside the same World.
      // Reports borrow object pointers, so replacing objects invalidates them.
      combine(reinterpret_cast<size_t>(o.get()));
      combine(i.enabled);
      combine(i.collision);
      combine(int(i.kind));
      combine(int(i.behavior));
      auto m = i.transform.ToMatrix();
      for (auto &row : m.m)
        for (float x : row)
          combine(std::bit_cast<unsigned>(x));
      for (auto v : {i.halfExtents, i.collisionOffset, i.entryPoint,
                     i.hidePoint, i.exitPoint})
        vector(v);
      combine(i.hidingExitMask);
      combine(i.hidingEntrySideOnly);
      combine(i.hidingEntryMask);
      combine(i.order);
      combine(std::bit_cast<unsigned>(i.groundRise));
      combine(std::hash<std::string>{}(i.source));
      combine(std::hash<std::string>{}(i.templateSource));
      scene.document.items.push_back(i);
      objects.push_back(o.get());
    }
  auto radius = FindMapRule(world,"playerRadius").value_or(Radius());
  combine(std::bit_cast<unsigned>(radius));
  auto &cache = caches[&world];
  if (cache.valid && cache.fingerprint == hash)
    return;
  cache.valid = true;
  cache.fingerprint = hash;
  cache.radius = radius;
  cache.reports.clear();
  ComposeContentGameplaySpace(scene, cache.space);
  size_t obstacle = 0;
  for (size_t n = 0; n < objects.size(); ++n) {
    const auto &i = scene.document.items[n];
    size_t own = size_t(-1);
    if (i.enabled && i.collision && i.source.empty() &&
        i.templateSource.empty() &&
        (i.kind == ContentKind::Box || i.kind == ContentKind::Model ||
         i.kind == ContentKind::Obstacle))
      own = obstacle++;
    if (i.behavior == ContentBehavior::Hiding)
      cache.reports[objects[n]] = Evaluate(i, cache.space, own, radius, 120);
  }
}
inline void RefreshAll() {
  std::set<const World *> worlds;
  for (auto *o : owners)
    if (o->GetGameObject() && !o->GetGameObject()->GetWorld().HasBegunPlay())
      worlds.insert(&o->GetGameObject()->GetWorld());
  for (auto *a : anchors)
    if (a->Root() && !a->Root()->GetWorld().HasBegunPlay())
      worlds.insert(&a->Root()->GetWorld());
  std::erase_if(caches,
                [&](const auto &row) { return !worlds.contains(row.first); });
  for (auto *w : worlds)
    Rebuild(*w);
  for (auto *a : anchors)
    a->Refresh();
}
} // namespace HidingAuthoring

inline bool PrototypeHidingAuthoringComponent::Ready() const {
  for (int k = 0; k < HidingAuthoring::AnchorKinds; ++k)
    if (!HidingAuthoring::Anchor(GetGameObject(), k))
      return false;
  return true;
}
inline bool PrototypeHidingAuthoringComponent::CreateMarkers(bool create) {
  auto *p = Placement();
  if (!create || !p || p->item.behavior != ContentBehavior::Hiding ||
      GetGameObject()->GetWorld().HasBegunPlay())
    return false;
  bool changed = false;
  for (int k = 0; k < HidingAuthoring::AnchorKinds; ++k)
    if (!HidingAuthoring::Anchor(GetGameObject(), k)) {
      Transform t;
      t.position = HidingAuthoring::RawPoint(p->item, k);
      auto *child = GetGameObject()->GetWorld().CreateGameObject(
          std::string("은신 ") + HidingAuthoring::Label(k), t);
      if (!child || !child->SetParent(GetGameObject()))
        return false;
      auto c = std::make_unique<PrototypeHidingAnchorComponent>();
      c->kind = k;
      child->AddComponent(std::move(c));
      changed = true;
    }
  HidingAuthoring::RefreshAll();
  return changed;
}
inline void PrototypeHidingAnchorComponent::Refresh() {
  auto *p = Placement();
  auto *root = Root();
  auto *owner =
      root ? root->GetComponent<PrototypeHidingAuthoringComponent>() : nullptr;
  if (!p || kind < 0 || kind >= HidingAuthoring::AnchorKinds || HasBegunPlay() ||
      GetGameObject()->GetWorld().HasBegunPlay() || !HidingAuthoring::show ||
      (owner && !owner->previewEnabled)) {
    SetStaticMesh(nullptr);
    return;
  }
  float y = root->GetComponent<TransformComponent>()->GetWorldPosition().y;
  if ((HidingAuthoring::floorFilter == 1 && y < -100) ||
      (HidingAuthoring::floorFilter == 2 && y >= -100)) {
    SetStaticMesh(nullptr);
    return;
  }
  const char *material = kind == 0 ? "Entry" : kind == 1 ? "Hide" : "Clear";
  auto *r = HidingAuthoring::GetReport(root);
  const int mask = HidingAuthoring::MarkerMask(p->item, kind);
  if (r) {
    if (!r->enabled || (kind != 1 && (mask & 15) == 0))
      material = "Disabled";
    else if (kind == 0 && !r->canEnter)
      material = "Blocked";
    else if (kind == 1 && !r->hideClear)
      material = "Blocked";
    else if (kind == 2)
      material = r->exits.empty() ? "Blocked"
                 : r->literalExitClear || !(mask & 1) ? "Clear"
                                                      : "Alternative";
  }
  const char *shape = kind == 0 ? "Entry" : kind == 1 ? "Hide" : "Exit";
  std::string path = std::string("Game/Content/BabyDoll/HidingAuthoring/") + shape + ".gltf|#0";
  if (kind != 1) {
    // Entry / exit marker: an arrow per turned-on direction. The marker turns
    // so its arrows read from the hiding point (front = away from it).
    path = std::string("Game/Content/BabyDoll/HidingAuthoring/Directions/") + shape + "_" +
           std::to_string(mask & 15) + ".gltf|#0";
    auto *t = GetGameObject()->GetComponent<TransformComponent>();
    const Vector3 out = Position() - HidingAuthoring::Point(*p, 1);
    if (std::abs(out.x) + std::abs(out.z) > .01f) {
      const float yaw = std::atan2(out.x, out.z) * 57.2957795f;
      const auto want = Quaternion::CreateFromEulerAngles({0, yaw, 0});
      const auto now = t->GetRotationQuaternion();
      if (std::abs(want.x * now.x + want.y * now.y + want.z * now.z + want.w * now.w) < .99999f)
        t->SetRotation({0, yaw, 0});
    }
  }
  SetStaticMesh(AssetManager::Get().LoadStaticMesh(path));
  (void)SetMaterial(AssetManager::Get().LoadMaterial(
      std::string("Game/Content/BabyDoll/HidingAuthoring/") + material +
      ".material.json"));
}

namespace HidingAuthoring {
inline const GameObject *SelectedRoot() {
  if (!inspected || inspectedFrame != ImGui::GetFrameCount())
    return nullptr;
  if (auto *a = dynamic_cast<const PrototypeHidingAnchorComponent *>(inspected))
    return a->Root();
  return inspected->GetGameObject();
}
inline void DrawPanel() {
  if (PrototypeMap::active || owners.empty())
    return;
  RefreshAll();
  if (ImGui::IsKeyPressed(ImGuiKey_F8, false))
    panelOpen = !panelOpen;
  if (!panelOpen)
    return;
  ImGui::SetNextWindowSize({470, 650}, ImGuiCond_FirstUseEver);
  if (ImGui::Begin("BabyDoll 은신 편집 (F8)", &panelOpen)) {
    ImGui::Checkbox("은신 위치 마커 표시", &show);
    ImGui::Combo("표시 층", &floorFilter, "전체\0001층\000지하 1층\000");
    ImGui::TextWrapped("파랑: 진입 / 보라: 숨기 / 출구: 초록·주황·빨강 / 꺼진 탈출 방향: 회색");
    ImGui::TextWrapped("진입·탈출 4방향은 은신 컴포넌트의 '진입 방향' / '탈출 방향' 체크박스로 켜고 끕니다. 꺼진 방향은 회색입니다.");
    ImGui::TextWrapped("마커 클릭 → 이동 기즈모 / Inspector 로컬 cm 편집");
    if (ImGui::CollapsingHeader("편집 도움말 / 새 은신처")) {
      ImGui::TextWrapped("화살표: 진입 / 십자 기둥: 숨기 / 문틀: 지정 탈출. "
                         "바닥 십자의 중심이 실제 위치입니다. 위쪽 기호는 "
                         "위치가 겹쳐도 선택하기 쉽게 좌우로 벌려 표시합니다.");
      ImGui::TextWrapped("부모 Transform을 움직이면 세 위치가 함께 움직입니다. "
                         "F: 초점 / Ctrl+Z,Y: 되돌리기 / Ctrl+S: 저장");
      ImGui::TextWrapped("새 은신처: PrototypePlacementComponent의 Hiding 설정 "
                         "후 PrototypeHidingAuthoringComponent를 추가하고 "
                         "'없는 위치 마커 만들기'를 켜세요.");
    }
    ImGui::Separator();
    if (auto *root = SelectedRoot()) {
      auto *p = root->GetComponent<PrototypePlacementComponent>();
      auto *r = GetReport(root);
      ImGui::TextWrapped("선택: %s", root->GetName().c_str());
      auto statusColor = r && !r->enabled ? ImVec4{.6f, .6f, .6f, 1}
                         : r && r->canEnter
                             ? (r->literalExitClear ? ImVec4{.2f, 1, .55f, 1}
                                                    : ImVec4{1, .65f, .2f, 1})
                             : ImVec4{1, .3f, .3f, 1};
      ImGui::PushStyleColor(ImGuiCol_Text, statusColor);
      ImGui::TextWrapped("%s", Status(root).c_str());
      ImGui::PopStyleColor();
      if (p && r) {
        for (int k = 0; k < 3; ++k) {
          auto v = Point(*p, k);
          ImGui::Text("%s: %.1f / %.1f / %.1f cm", Label(k), v.x, v.y, v.z);
        }
        ImGui::TextWrapped("진입: %s / 숨는 공간: %s / 지정 탈출점: %s",
                           r->entryClear ? "여유" : "막힘",
                           r->hideClear ? "여유" : "막힘",
                           r->literalExitClear ? "여유" : "막힘");
        ImGui::TextWrapped("실제 안전 출구: %zu개 · 탈출 마스크 %d · 진입 마스크 %d",
                           r->exits.size(), p->item.hidingExitMask,
                           p->item.EffectiveEntryMask());
        for (int d = 0; d < 4; ++d) {
          const auto &c = r->entries[d];
          ImGui::TextColored(!c.allowed ? ImVec4{.6f, .6f, .6f, 1}
                             : c.safe   ? ImVec4{.35f, .7f, 1, 1}
                                        : ImVec4{1, .3f, .3f, 1},
                             "진입 %s: %s", d == 0 ? "진입 위치 쪽" : DirectionLabel(d),
                             !c.allowed ? "꺼짐"
                             : c.safe   ? "켜짐 · 들어갈 수 있음"
                                        : "켜짐 · 막힘");
        }
        for (int d = 0; d < 4; ++d) {
          const auto &c = r->directions[d];
          ImGui::TextColored(!c.allowed ? ImVec4{.6f, .6f, .6f, 1}
                             : c.safe   ? ImVec4{.2f, 1, .55f, 1}
                                        : ImVec4{1, .3f, .3f, 1},
                             "탈출 %s: %s", DirectionLabel(d),
                             !c.allowed ? "꺼짐"
                             : c.safe   ? "켜짐 · 나갈 수 있음"
                                        : "켜짐 · 막힘");
        }
        if (ImGui::CollapsingHeader("실제 탈출 좌표 (월드 cm)"))
          for (size_t n = 0; n < r->exits.size(); ++n) {
            auto v = r->exits[n];
            ImGui::Text("%zu. 실제 탈출 (월드 cm): %.0f / %.0f / %.0f", n + 1,
                        v.x, v.y, v.z);
          }
        // Local top view connects authored points with actual safe landings.
        ImVec2 start = ImGui::GetCursorScreenPos(),
               size{ImGui::GetContentRegionAvail().x, 180};
        ImGui::InvisibleButton("은신 경로 미리보기", size);
        auto *draw = ImGui::GetWindowDrawList();
        ImVec2 mid{start.x + size.x * .5f, start.y + size.y * .5f};
        Matrix4x4 inv;
        auto matrix = root->GetComponent<TransformComponent>()
                          ->GetWorldTransform()
                          .ToMatrix();
        if (matrix.GetAffineInverse(inv)) {
          std::vector<Vector3> points;
          for (int k = 0; k < 3; ++k)
            points.push_back(Point(*p, k));
          for (const auto &c : r->directions)
            points.push_back(inv.TransformPoint(c.position));
          for (int d = 1; d < 4; ++d)
            points.push_back(inv.TransformPoint(r->entries[d].position));
          float extent = 100;
          for (auto v : points)
            extent =
                (std::max)(extent, (std::max)(std::abs(v.x - points[1].x),
                                              std::abs(v.z - points[1].z)));
          auto at = [&](Vector3 v) {
            return ImVec2{mid.x + (v.x - points[1].x) * 70 / extent,
                          mid.y - (v.z - points[1].z) * 70 / extent};
          };
          draw->AddRectFilled(start, {start.x + size.x, start.y + size.y},
                              IM_COL32(23, 28, 35, 255));
          for (int k : {0, 2})
            draw->AddLine(at(points[1]), at(points[k]),
                          IM_COL32(170, 170, 170, 255), 2);
          for (size_t k = 0; k < points.size(); ++k) {
            auto q = at(points[k]);
            auto exitColor = r->exits.empty() ? IM_COL32(255, 70, 70, 255)
                             : r->literalExitClear
                                 ? IM_COL32(50, 235, 130, 255)
                                 : IM_COL32(255, 165, 40, 255);
            ImU32 direction = IM_COL32(50, 235, 130, 255);
            if (k >= 7) {
              const auto &c = r->entries[k - 6];
              direction = !c.allowed ? IM_COL32(120, 120, 120, 255)
                          : c.safe   ? IM_COL32(60, 180, 255, 255)
                                     : IM_COL32(255, 70, 70, 255);
              draw->AddLine(at(points[1]), q, (direction & 0x00FFFFFF) | 0x80000000, 1);
              draw->AddText({q.x + 6, q.y - 14}, direction,
                            (std::string("진입 ") + DirectionLabel(int(k - 6))).c_str());
            } else if (k >= 3) {
              const auto &c = r->directions[k - 3];
              direction = !c.allowed ? IM_COL32(120, 120, 120, 255)
                          : c.safe   ? IM_COL32(50, 235, 130, 255)
                                     : IM_COL32(255, 70, 70, 255);
              draw->AddLine(at(points[1]), q, (direction & 0x00FFFFFF) | 0x80000000, 1);
              draw->AddText({q.x + 6, q.y + 2}, direction, DirectionLabel(int(k - 3)));
            }
            auto color = k == 0   ? IM_COL32(60, 180, 255, 255)
                         : k == 1 ? IM_COL32(205, 100, 255, 255)
                         : k == 2 ? exitColor
                                  : direction;
            draw->AddCircleFilled(q, k < 3 ? 6.f : 4.f, color);
            if (k < 3) {
              auto width = ImGui::CalcTextSize(Label(int(k))).x;
              ImVec2 label = k == 0   ? ImVec2{q.x - width - 8, q.y - 27}
                             : k == 1 ? ImVec2{q.x + 8, q.y + 7}
                                      : ImVec2{q.x + 8, q.y - 10};
              draw->AddText(label, color, Label(int(k)));
            }
          }
        }
      }
    } else
      ImGui::TextWrapped("은신 오브젝트의 편집 컴포넌트 또는 위치 마커를 "
                         "선택하고 Inspector를 펼치세요.");
    ImGui::Separator();
    ImGui::TextWrapped(
        "저장된 정적 배치와 실제 게임의 충돌/탈출 판정 기준입니다. 문 "
        "개폐·파괴·이동 물체는 Play 중 결과를 바꿀 수 있습니다. 주황 출구는 "
        "지정점 대신 다른 안전한 출구를 사용합니다.");
  }
  ImGui::End();
  for (auto *a : anchors)
    a->Refresh();
}
inline bool Register(ComponentTypeRegistry &r) {
  using A = PrototypeHidingAnchorComponent;
  using C = PrototypeHidingAuthoringComponent;
  if (!r.Register<A, StaticMeshComponent>(
          "PrototypeHidingAnchorComponent",
          {.isInternal = true,
           .description =
               "은신 위치 편집 전용: 부모 은신 오브젝트의 로컬 위치"}) ||
      !r.Register<C, Component>(
          "PrototypeHidingAuthoringComponent",
          {.description = "은신 진입/숨기/탈출 위치와 실제 출구 판정 안내"}))
    return false;
  bool ok = r.AddField<A>(
      "kind", [](const A &c) { return c.kind; },
      [](A &c, int v) {
        // 3-8: retired direction markers a map may still hold; never drawn.
        if (v < 0 || v > 8)
          return false;
        c.kind = v;
        return true;
      },
      {.displayName = "마커 역할",
       .visibility = ComponentFieldVisibility::ReadOnly,
       .enumNames = {"진입", "숨기", "탈출", "사용 안 함", "사용 안 함", "사용 안 함",
                     "사용 안 함", "사용 안 함", "사용 안 함"}});
  // Direction checkboxes on the entry and exit markers. Each edits one bit of
  // the hiding spot's entry / exit mask; the arrows on the marker follow.
  for (int d = 0; d < 4; ++d)
    ok = r.AddField<A>(
             d == 0   ? "directionFront"
             : d == 1 ? "directionRight"
             : d == 2 ? "directionBack"
                      : "directionLeft",
             [d](const A &c) {
               auto *p = c.Placement();
               return p && (HidingAuthoring::MarkerMask(p->item, c.kind) & (1 << d)) != 0;
             },
             [d](A &c, bool on) {
               auto *p = c.Placement();
               if (!p || (c.kind != 0 && c.kind != 2) || c.GetGameObject()->GetWorld().HasBegunPlay())
                 return false;
               const int mask = HidingAuthoring::MarkerMask(p->item, c.kind);
               const int next = on ? mask | (1 << d) : mask & ~(1 << d);
               if (c.kind == 0) {
                 p->item.hidingEntryMask = next;
                 p->item.hidingEntrySideOnly = false;
               } else
                 p->item.hidingExitMask = next;
               HidingAuthoring::RefreshAll();
               return true;
             },
             {.displayName = std::string("방향 / ") + HidingAuthoring::DirectionLabel(d) +
                             (d == 0 ? " (숨는 위치에서 이 마커 쪽 · 진입/탈출 마커만)" : "")},
             true) &&
         ok;
  ok = r.AddField<A>("positionCm", &A::Position, &A::SetPosition,
                     {.displayName = "위치 (부모 로컬 cm)", .dragSpeed = 1},
                     true) &&
       ok;
  ok = r.AddField<A>(
           "status", &A::Inspect, [](A &, std::string) {},
           {.displayName = "은신 출입 상태",
            .visibility = ComponentFieldVisibility::ReadOnly},
           true) &&
       ok;
  ok = r.AddField<C>(
           "previewEnabled", [](const C &c) { return c.previewEnabled; },
           [](C &c, bool v) { c.previewEnabled = v; },
           {.displayName = "이 은신처 마커 표시"}) &&
       ok;
  ok = r.AddField<C>("createMarkers", &C::Ready, &C::CreateMarkers,
                     {.displayName = "없는 위치 마커 만들기"}, true) &&
       ok;
  for (int k = 0; k < 3; ++k)
    ok = r.AddField<C>(
             k == 0   ? "entryCm"
             : k == 1 ? "hideCm"
                      : "exitCm",
             [k](const C &c) {
               return c.Placement() ? Point(*c.Placement(), k) : Vector3{};
             },
             [k](C &c, Vector3 v) {
               return c.Placement() && SetPoint(*c.Placement(), k, v);
             },
             {.displayName = std::string(Label(k)) + " (로컬 cm)",
              .dragSpeed = 1},
             true) &&
         ok;
  ok = r.AddField<C>(
           "status", &C::Inspect, [](C &, std::string) {},
           {.displayName = "은신 출입 상태",
            .visibility = ComponentFieldVisibility::ReadOnly},
           true) &&
       ok;
  return ok;
}
} // namespace HidingAuthoring
