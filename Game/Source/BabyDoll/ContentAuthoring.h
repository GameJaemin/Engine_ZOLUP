#pragma once
#include "SoundAuthoringSources.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/SkinComponent.h"
#include "GameObject.h"
#include "Prefab/Prefab.h"
#include "HidingAuthoring.h"
#include "LevelScenario.h"
#include "PrototypeMapComponent.h"
#include "World.h"
#include <algorithm>
#include <functional>
#include <map>
#include <unordered_map>
#include <limits>

namespace ContentAuthoring {
struct Rule {
  const char *key;
  const char *label;
  float value, minimum = .001f, maximum = 10000;
};
inline const std::vector<Rule> &Rules() {
  // Map-wide numbers first, then every designer-facing Prototype.json value
  // (PrototypeTuningFields with an editorLabel) under the same key. Their
  // defaults are the Prototype.json values, so a map saved before a key
  // existed plays exactly as before.
  static const std::vector<Rule> rules = [] {
    std::vector<Rule> list = {
      {"runSpeed", "이동 / 달리기 속도", 400.0f, .001f, 10000},
      {"minimumWalkSpeed", "이동 / 최소 보행 속도", 200.0f, .001f, 10000},
      {"patrol1", "적 1층 / 배회 속도", 80.0f, .001f, 10000},
      {"chase1", "적 1층 / 추격 속도", 160.0f, .001f, 10000},
      {"investigate1", "적 1층 / 조사 속도", 160.0f, .001f, 10000},
      {"patrol2", "적 지하 / 배회 속도", 160.0f, .001f, 10000},
      {"chase2", "적 지하 / 추격 속도", 320.0f, .001f, 10000},
      {"investigate2", "적 지하 / 조사 속도", 320.0f, .001f, 10000},
      {"monsterRadius", "충돌 / 적 반지름 cm", 28.0f, .001f, 10000},
      {"playerRadius", "충돌 / 플레이어 반지름 cm", 28.0f, .001f, 10000},
      {"navigationCell", "길찾기 / 격자 크기 cm", 10.0f, .001f, 10000},
      {"lureSpeed", "유인 / 접근 속도", 50.0f, .001f, 10000},
      {"beltDownSpeed", "벨트 / 하행 속도", 260.0f, .001f, 10000},
      {"beltUpSpeed", "벨트 / 상행 속도", 190.0f, .001f, 10000},
      {"monsterBeltSpeed", "벨트 / 적 이동 속도", 300.0f, .001f, 10000},
      {"beltAlarmInterval", "벨트 / 경보 간격 초", 1.15f, .001f, 10000},
      {"shutterBreakSeconds", "셔터 / 일반 경보 파괴 초", 3.2f, .001f, 10000},
      {"knockCount", "문 / 두드리기 횟수", 10.0f, .001f, 10000},
      {"knockInterval", "문 / 두드리기 간격 초", 1.0f, .001f, 10000},
      {"assistDeaths", "도움 / 사망 횟수 기준", 5.0f, .001f, 10000},
      {"cameraDistance", "카메라 / 기본 거리", 240.0f, .001f, 10000},
      {"cameraShoulder", "카메라 / 어깨 오프셋", 5.0f, .001f, 10000},
      {"runningCameraDistance", "카메라 / 달리기 거리", 280.0f, .001f, 10000},
      {"radioApproachSpeed", "연출 / 라디오 접근 속도", 400.0f, .001f, 10000},
      {"spaceScale1", "가져오기 / 1층 기준 배율", 1.35f, .001f, 10000},
      {"interactionFacingAngle", "상호작용 / 허용 각도", 45.0f, .001f, 180},
      {"catchDistance2", "적 지하 / 포획 거리 cm", 70.0f, .001f, 10000},
      {"generatorShutterBreakSeconds", "셔터 / 발전기 소음 파괴 초", 3.2f,
       .001f, 10000},
      {"radioCrackleSeconds", "유인 / 라디오 지직 구간 초", 3.2f, 0, 60},
      {"lureInvestigateSeconds", "유인 / 소리 끝난 뒤 조사 최대 초", 10.0f, 0, 600},
      {"lureArriveDistance", "유인 / 조사 도착 판정 거리 cm", 150.0f, .001f, 10000},
      {"cargoReadSeconds", "화물 / 카드 인식 유지 초", 1.0f, .001f, 60},
      {"cargoReadRange", "화물 / 카드 인식 거리 cm", 230.0f, .001f, 10000},
      {"catchDistance1", "적 1층 / 포획 거리 cm", 130.0f, .001f, 10000},
    };
    const PrototypeConfig defaults;
    for (const auto &field : PrototypeTuningFields())
      if (field.editorLabel)
        list.push_back({field.key, field.editorLabel, defaults.*field.member,
                        field.minimum, field.maximum});
    return list;
  }();
  return rules;
}
inline bool Positive(float v, float maximum = 10000) {
  return std::isfinite(v) && v > 0 && v <= maximum;
}
inline std::string Self(std::string text, const std::string &id) {
  for (size_t pos = 0; (pos = text.find("$self", pos)) != std::string::npos;
       pos += id.size())
    text.replace(pos, 5, id);
  return text;
}
} // namespace ContentAuthoring

class GameRulesComponent final : public Component {
public:
  std::map<std::string, float> values;
  GameRulesComponent() {
    for (auto &r : ContentAuthoring::Rules())
      values[r.key] = r.value;
  }
};
class ContentMapComponent final : public PrototypeMapComponent {
public:
  ContentMapComponent() { SetRulesVersion(6); }
};

// These are typed views of the same existing placement/runtime adapter. There
// is one source of saved data, no parallel gameplay component state to sync.
class HidingContentComponent final : public PrototypePlacementComponent {
public:
  HidingContentComponent() {
    item.behavior = ContentBehavior::Hiding;
    item.collision = true;
  }
  void OnRegister() override {
    if (!GetGameObject()->GetComponent<PrototypeHidingAuthoringComponent>())
      GetGameObject()->AddComponent(
          std::make_unique<PrototypeHidingAuthoringComponent>());
  }
};
class DoorContentComponent : public PrototypePlacementComponent {
public:
  DoorContentComponent() {
    item.behavior = ContentBehavior::Door;
    item.role = "door";
    item.collision = true;
  }
};
class ShutterContentComponent final : public DoorContentComponent {
public:
  ShutterContentComponent() {
    item.role = "shutter";
    item.initiallyLocked = false;
  }
};
class PickupContentComponent final : public PrototypePlacementComponent {
public:
  PickupContentComponent() {
    item.behavior = ContentBehavior::Key;
    item.role = "pickup";
  }
};
class PassageContentComponent final : public PrototypePlacementComponent {
public:
  PassageContentComponent() {
    item.behavior = ContentBehavior::Passage;
    item.role = "passage";
    item.collision = true;
  }
};
class LureContentComponent final : public PrototypePlacementComponent {
public:
  LureContentComponent() {
    item.behavior = ContentBehavior::Lure;
    item.role = "doll";
  }
};
class GeneratorPuzzleComponent final : public PrototypePlacementComponent {
public:
  GeneratorPuzzleComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "generator";
    item.reusableDevice = true;
    item.completionFlag = "$self.done";
    item.successSignal = "$self.done";
  }
};
class WiringPuzzleComponent final : public PrototypePlacementComponent {
public:
  WiringPuzzleComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "convpanel";
    item.reusableDevice = true;
    item.completionFlag = "$self.done";
    item.successSignal = "$self.done";
    item.failureSignal = "$self.alarm";
  }
};
class TriggerContentComponent final : public PrototypePlacementComponent {
public:
  TriggerContentComponent() {
    item.role = "trigger";
    item.triggerEvent = "enter";
    item.collision = false;
  }
  void OnRegister() override {
    if (!GetGameObject()->GetComponent<PrototypeTriggerVolumeComponent>())
      GetGameObject()->AddComponent(
          std::make_unique<PrototypeTriggerVolumeComponent>());
  }
};
class SwitchContentComponent final : public PrototypePlacementComponent {
public:
  SwitchContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "switch";
    item.triggerEvent = "interact";
    item.triggerTarget = "$self";
    item.triggerOnce = false;
  }
};
class ReadableContentComponent final : public PrototypePlacementComponent {
public:
  ReadableContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "sign";
  }
};
class PlayerStartContentComponent;
namespace PlayerStartRegistry {
// Every registered Player Start (edit and Play worlds). Walk mode looks here.
inline std::vector<PlayerStartContentComponent *> all;
} // namespace PlayerStartRegistry
class PlayerStartContentComponent final : public PrototypePlacementComponent {
public:
  PlayerStartContentComponent() {
    item.kind = ContentKind::PlayerStart;
    item.role = "start";
  }
  ~PlayerStartContentComponent() override { std::erase(PlayerStartRegistry::all, this); }
  void OnRegister() override {
    PrototypePlacementComponent::OnRegister();
    if (GetGameObject())
      PlayerStartRegistry::all.push_back(this);
  }
  bool walkAttempted = false; // Play copy only: walk mode tried once
};
class EnemyStartContentComponent final : public PrototypePlacementComponent {
public:
  EnemyStartContentComponent() {
    item.kind = ContentKind::MonsterStart;
    item.role = "enemyStart";
  }
};
class PatrolContentComponent final : public PrototypePlacementComponent {
public:
  PatrolContentComponent() {
    item.kind = ContentKind::Patrol;
    item.role = "patrol";
  }
};
class GlassContentComponent final : public PrototypePlacementComponent {
public:
  GlassContentComponent() {
    item.behavior = ContentBehavior::GlassTile;
    item.role = "glass";
  }
};
class BreakableContentComponent final : public PrototypePlacementComponent {
public:
  BreakableContentComponent() {
    item.behavior = ContentBehavior::BreakablePot;
    item.collision = true;
    item.breakable = true;
  }
};
class NoisePropContentComponent final : public PrototypePlacementComponent {
public:
  NoisePropContentComponent() { item.behavior = ContentBehavior::CymbalToy; }
};
class SecurityPanelContentComponent final : public PrototypePlacementComponent {
public:
  SecurityPanelContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "secpanel";
  }
};
class ConveyorContentComponent final : public PrototypePlacementComponent {
public:
  ConveyorContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "conveyor";
    item.successSignal = "$self.done";
  }
};
class AreaContentComponent final : public PrototypePlacementComponent {
public:
  AreaContentComponent() { item.role = "room"; }
};
class GroundContentComponent final : public PrototypePlacementComponent {
public:
  GroundContentComponent() {
    item.kind = ContentKind::Ground;
    item.role = "floor";
    item.halfExtents = {500, 1, 500};
  }
};
// Blocking volume: walls, pillars, large props. The box (halfExtents around
// collisionOffset) blocks player and Stitch; child meshes are only the look,
// so art can be swapped or removed without changing collision.
class CollisionContentComponent final : public PrototypePlacementComponent {
public:
  CollisionContentComponent() {
    item.kind = ContentKind::Box;
    item.collision = true;
  }
};
// Named point other content refers to (camera shot target, move/noise point).
class MarkerContentComponent final : public PrototypePlacementComponent {
public:
  MarkerContentComponent() {
    item.kind = ContentKind::Box;
    item.role = "marker";
  }
};
class CheckpointContentComponent final : public PrototypePlacementComponent {
public:
  CheckpointContentComponent() {
    item.kind = ContentKind::Checkpoint;
    item.role = "marker";
  }
};
class SoundEmitterContentComponent final : public PrototypePlacementComponent {
public:
  SoundEmitterContentComponent() {
    item.kind = ContentKind::Sound;
    item.role = "sound";
    item.looping = true;
  }
  ~SoundEmitterContentComponent() override { SoundAuthoring::RemoveSource(this); }
  void OnRegister() override {
    PrototypePlacementComponent::OnRegister();
    SoundAuthoring::AddSource(this);
  }
};

class TriggerActionComponent final : public Component {
public:
  // No array of opaque structs: a normal child component provides native
  // dropdowns, typed fields, duplication, reparenting and standard history.
  int order = 0, action = 0;
  bool enabled = true;
  std::string target, text;
  ObjectID targetObject;
  const PrototypePlacementComponent *TargetReference() const {
    if (!GetGameObject() || !targetObject.IsValid())
      return nullptr;
    auto *object = GetGameObject()->GetWorld().FindGameObject(targetObject);
    return object && !object->IsPendingDestroy()
               ? object->GetComponent<PrototypePlacementComponent>()
               : nullptr;
  }
  void SetTargetReference(const PrototypePlacementComponent *p) {
    targetObject = p && p->GetGameObject() ? p->GetGameObject()->GetObjectID()
                                           : ObjectID{};
  }
  float value = 1, extra = 0;
  static const std::vector<std::string> &Names() {
    static const std::vector<std::string> n = {"대기",
                                               "상태 설정",
                                               "오브젝트 파괴",
                                               "문 열기",
                                               "문 닫기",
                                               "문 잠금 해제",
                                               "신호 보내기",
                                               "상호작용 활성",
                                               "상호작용 비활성",
                                               "목표 안내",
                                               "자막",
                                               "체크포인트",
                                               "카메라 연출",
                                               "크리처 등장",
                                               "크리처 이동",
                                               "대상 공격",
                                               "순찰 경로",
                                               "강제 소음",
                                               "심박",
                                               "포효",
                                               "진행 단계",
                                               "챕터 전환",
                                               "완료",
                                               "셔터 닫기",
                                               "셔터 열기",
                                               "직접 명령 (호환)"};
    return n;
  }
  std::string Line() const {
    std::string target = this->target;
    if (auto *object = TargetReference())
      target = object->DesignID();
    auto number = [](float v) {
      std::string s = std::to_string(v);
      while (s.size() > 1 && s.back() == '0')
        s.pop_back();
      if (s.back() == '.')
        s.pop_back();
      return s;
    };
    switch (action) {
    case 0:
      return "wait|" + number(value);
    case 1:
      return "flag|" + target + "|" + (value != 0 ? "1" : "0");
    case 2:
      return "break|" + target;
    case 3:
      return "door|" + target + "|open";
    case 4:
      return "door|" + target + "|close";
    case 5:
      return "door|" + target + "|unlock";
    case 6:
      return "signal|" + target;
    case 7:
      return "enable|" + target + "|1";
    case 8:
      return "enable|" + target + "|0";
    case 9:
      return "objectiveCustom|" + text + "|" + target;
    case 10:
      return "say|" + text;
    case 11:
      return "checkpoint";
    case 12:
      return "shot|" + target + "|" + number(value) + "|" + text;
    case 13:
      return "spawn|" + target;
    case 14:
      return "move|" + target +
             (extra > 0 ? "|" + number(extra) + "|" + text : "");
    case 15:
      return "attack|" + target;
    case 16:
      return "patrol|" + target;
    case 17:
      return "noise|" + target + "|" + number(value) + (text.empty() || text == target ? "" : "|" + text);
    case 18:
      return "heart|" + (value != 0 ? std::string("max") : std::string("off"));
    case 19:
      return "roar";
    case 20:
      return "stage|" + number(value);
    case 21:
      return "chapter|" + number(value);
    case 22:
      return "clear";
    case 23:
      return "shutter|" + target + "|close";
    case 24:
      return "shutter|" + target + "|open";
    case 25:
      return text;
    }
    return {};
  }
};

// Editor-only translucent box that shows a wall/floor's collision volume after
// its art is removed (background replacement). Hidden as soon as Play begins.
class CollisionPreviewComponent final : public StaticMeshComponent {
public:
  void BeginPlay() override {
    StaticMeshComponent::BeginPlay();
    SetStaticMesh(nullptr);
  }
};

namespace ContentAuthoring {
// True when the subtree is only looks (meshes, skins, animation, prefab art):
// no gameplay data such as anchors, steps, sound rows, lights or sub-features.
inline bool IsArtOnly(const GameObject &node) {
  for (const auto &component : node.GetComponents()) {
    const Component *c = component.get();
    if (dynamic_cast<const CollisionPreviewComponent *>(c))
      return false;
    if (!dynamic_cast<const TransformComponent *>(c) && !dynamic_cast<const StaticMeshComponent *>(c) &&
        !dynamic_cast<const SkinComponent *>(c) && !dynamic_cast<const AnimationComponent *>(c) &&
        !dynamic_cast<const PrefabInstanceComponent *>(c))
      return false;
  }
  for (auto *child : node.GetChildren())
    if (!IsArtOnly(*child))
      return false;
  return true;
}
// Editor action: replace this object's art with a glTF / prefab, in the Edit
// World (visible and saved). Gameplay data, collision box and children that
// carry gameplay components are kept; only art-only children are replaced.
inline bool ReplaceArt(PrototypePlacementComponent &p, std::string path) {
  auto *root = p.GetGameObject();
  if (path.empty() || !root || root->GetWorld().HasBegunPlay())
    return false;
  const auto prefab = AssetManager::Get().LoadPrefab(path);
  if (!prefab)
    return false;
  Prefab art = *prefab;
  for (auto &object : art.objects) // art never brings its own physics
    std::erase_if(object.components, [](const ComponentSnapshot &c) {
      return c.typeName == "BoxColliderComponent" || c.typeName == "RigidBodyComponent";
    });
  auto &world = root->GetWorld();
  auto *visual = InstantiatePrefab(world, art, {.name = std::string("Art")});
  if (!visual)
    return false;
  std::vector<GameObject *> old;
  for (auto *child : root->GetChildren())
    if (child != visual && !child->IsPendingDestroy() && IsArtOnly(*child))
      old.push_back(child);
  for (auto *child : old)
    world.DestroyGameObject(child);
  if (auto *mesh = root->GetComponent<StaticMeshComponent>(); mesh && !dynamic_cast<PrototypeTriggerVolumeComponent *>(mesh))
    mesh->SetStaticMesh(nullptr);
  if (!visual->SetParent(root))
    return false;
  visual->GetComponent<TransformComponent>()->SetTransform(Transform{});
  p.item.visualAsset.clear(); // the art is now placed; nothing to build at Play
  return true;
}
// The prefab instance root this object belongs to (itself or an ancestor).
inline GameObject *InstanceRootOf(GameObject *o) {
  for (; o; o = o->GetParent())
    if (o->GetComponent<PrefabInstanceComponent>())
      return o;
  return nullptr;
}
// Puts the prefab's art back on one instance: every StaticMesh takes the
// prefab's mesh and material, and art-only objects also its local transform.
// The values then equal the prefab's, so saving keeps no art override and a
// later art change in the prefab reaches this instance. Gameplay values and
// the instance's own placement stay. Returns the number of values changed,
// or -1 when root is not an instance or the prefab cannot be read.
inline int ArtFromPrefab(GameObject &root) {
  auto *marker = root.GetComponent<PrefabInstanceComponent>();
  if (!marker)
    return -1;
  const auto prefab = AssetManager::Get().LoadPrefab(marker->GetPrefabPath());
  if (!prefab)
    return -1;
  std::unordered_map<ObjectID, const GameObjectSnapshot *> source;
  for (const auto &o : prefab->objects)
    source[o.objectID] = &o;
  const auto start = source.find(prefab->rootObjectID);
  if (start == source.end())
    return -1;
  auto &registry = ComponentTypeRegistry::Get();
  int changed = 0;
  std::function<void(GameObject &, const GameObjectSnapshot &)> walk = [&](GameObject &live,
                                                                           const GameObjectSnapshot &from) {
    const bool art = &live != &root && IsArtOnly(live);
    for (const auto &snapshot : from.components) {
      if (snapshot.typeName != "StaticMeshComponent" && !(art && snapshot.typeName == "TransformComponent"))
        continue;
      const auto *type = registry.FindByName(snapshot.typeName);
      Component *target = nullptr;
      for (const auto &c : live.GetComponents())
        if (registry.Find(*c) == type) // exact type: a trigger volume is not art
          target = c.get();
      if (!type || !target)
        continue;
      for (const auto &[name, value] : snapshot.fields) {
        const auto *field = ComponentTypeRegistry::FindField(*type, name);
        if (!field || field->isTransient)
          continue;
        if (const auto now = field->get(*target); now && AreFieldValuesEqual(*now, value))
          continue;
        changed += field->set(*target, value);
      }
    }
    // Children pair up by name (k-th of that name), so removed or added
    // children of the instance are skipped.
    std::map<std::string, int> seen;
    for (auto *child : live.GetChildren()) {
      if (child->IsPendingDestroy())
        continue;
      int k = seen[child->GetName()]++;
      for (const auto id : from.childObjectIDs)
        if (const auto it = source.find(id); it != source.end() && it->second->name == child->GetName() && k-- == 0) {
          walk(*child, *it->second);
          break;
        }
    }
  };
  walk(root, *start->second);
  return changed;
}
// Editor actions on a content component: art from the prefab for this
// instance, or for every instance of the same prefab in this world.
inline bool ArtFromPrefabAction(PrototypePlacementComponent &p, bool run, bool everyInstance) {
  auto *root = p.GetGameObject() ? InstanceRootOf(p.GetGameObject()) : nullptr;
  if (!run || !root || root->GetWorld().HasBegunPlay())
    return false;
  if (!everyInstance)
    return ArtFromPrefab(*root) >= 0;
  const std::string path = root->GetComponent<PrefabInstanceComponent>()->GetPrefabPath();
  bool ok = true;
  for (const auto &o : root->GetWorld().GetGameObjects())
    if (auto *marker = o->GetComponent<PrefabInstanceComponent>();
        marker && !o->IsPendingDestroy() && marker->GetPrefabPath() == path)
      ok = ArtFromPrefab(*o) >= 0 && ok;
  return ok;
}
// Editor action for replacing the whole background: walls (Collision) and
// floors (Ground) lose their art and get an editor-only box showing exactly
// what blocks / supports the player. Gameplay is unchanged; place the new
// environment art, then align the boxes to it. Run again to refresh boxes.
inline int SceneryArtToCollisionPreview(World &world) {
  if (world.HasBegunPlay())
    return 0;
  const auto mesh = AssetManager::Get().LoadStaticMesh("Game/Content/BabyDoll/TriggerAuthoring/Frame.gltf|#0");
  const auto material = AssetManager::Get().LoadMaterial("Game/Content/BabyDoll/TriggerAuthoring/Disabled.material.json");
  std::vector<GameObject *> scenery;
  for (const auto &o : world.GetGameObjects())
    if (auto *p = o->GetComponent<PrototypePlacementComponent>(); p && !o->IsPendingDestroy() &&
        (dynamic_cast<CollisionContentComponent *>(p) || dynamic_cast<GroundContentComponent *>(p)))
      scenery.push_back(o.get());
  int count = 0;
  for (auto *root : scenery) {
    const auto &item = root->GetComponent<PrototypePlacementComponent>()->item;
    GameObject *preview = nullptr;
    std::vector<GameObject *> art;
    for (auto *child : root->GetChildren())
      if (child->IsPendingDestroy())
        continue;
      else if (child->GetComponent<CollisionPreviewComponent>())
        preview = child;
      else if (IsArtOnly(*child))
        art.push_back(child);
    for (auto *child : art)
      world.DestroyGameObject(child);
    if (auto *own = root->GetComponent<StaticMeshComponent>())
      own->SetStaticMesh(nullptr);
    if (!preview) {
      preview = world.CreateGameObject("Collision preview", {});
      if (!preview || !preview->SetParent(root))
        continue;
      preview->AddComponent(std::make_unique<CollisionPreviewComponent>());
    }
    auto *box = preview->GetComponent<CollisionPreviewComponent>();
    box->SetStaticMesh(mesh);
    (void)box->SetMaterial(material);
    const bool ground = item.kind == ContentKind::Ground;
    Transform t;
    t.position = ground ? Vector3{} : item.collisionOffset;
    t.scale = {2 * item.halfExtents.x, ground ? 2.f : 2 * item.halfExtents.y, 2 * item.halfExtents.z};
    preview->GetComponent<TransformComponent>()->SetTransform(t);
    ++count;
  }
  return count;
}
inline bool FitVisualBounds(PrototypePlacementComponent &p, bool fit) {
  auto *root = p.GetGameObject();
  if (!fit || !root || root->GetWorld().HasBegunPlay())
    return false;
  Matrix4x4 inverse;
  if (!root->GetComponent<TransformComponent>()
           ->GetWorldMatrix()
           .GetAffineInverse(inverse))
    return false;
  Vector3 lo{1e20f, 1e20f, 1e20f}, hi{-1e20f, -1e20f, -1e20f};
  bool found = false;
  std::vector<GameObject *> nodes = {root};
  while (!nodes.empty()) {
    auto *node = nodes.back();
    nodes.pop_back();
    if (node != root && (node->GetComponent<PrototypeHidingAnchorComponent>() ||
                         node->GetComponent<PrototypePlacementComponent>()))
      continue;
    auto matrix = node->GetComponent<TransformComponent>()->GetWorldMatrix();
    for (const auto &component : node->GetComponents())
      if (auto *mesh = dynamic_cast<StaticMeshComponent *>(component.get());
          mesh && !dynamic_cast<PrototypeTriggerVolumeComponent *>(mesh) &&
          mesh->GetStaticMesh())
        for (const auto &vertex : mesh->GetStaticMesh()->vertices) {
          auto v =
              inverse.TransformPoint(matrix.TransformPoint(vertex.position));
          if (!HidingAuthoring::Finite(v))
            return false;
          found = true;
          lo = {(std::min)(lo.x, v.x), (std::min)(lo.y, v.y),
                (std::min)(lo.z, v.z)};
          hi = {(std::max)(hi.x, v.x), (std::max)(hi.y, v.y),
                (std::max)(hi.z, v.z)};
        }
    for (auto *child : node->GetChildren())
      nodes.push_back(child);
  }
  if (!found)
    return false;
  p.item.collisionOffset = (lo + hi) * .5f;
  auto half = (hi - lo) * .5f;
  p.item.halfExtents = {(std::max)(.5f, half.x), (std::max)(.5f, half.y),
                        (std::max)(.5f, half.z)};
  return true;
}
inline std::vector<const TriggerActionComponent *>
Steps(const GameObject *root) {
  std::vector<const TriggerActionComponent *> out;
  if (root)
    for (auto *child : root->GetChildren())
      if (auto *s = child->GetComponent<TriggerActionComponent>();
          s && !child->IsPendingDestroy())
        out.push_back(s);
  std::sort(out.begin(), out.end(), [](auto *a, auto *b) {
    if (a->order != b->order)
      return a->order < b->order;
    return a->GetGameObject()->GetObjectID().ToString() <
           b->GetGameObject()->GetObjectID().ToString();
  });
  return out;
}
inline std::string Compile(const PrototypePlacementComponent &p) {
  if (!p.useStructuredSteps)
    return p.item.triggerActions;
  std::string out;
  for (auto *s : Steps(p.GetGameObject()))
    if (s->enabled) {
      if (!out.empty())
        out += '\n';
      out += s->Line();
    }
  return out;
}
inline std::unique_ptr<TriggerActionComponent> Parse(const std::string &line) {
  auto s = std::make_unique<TriggerActionComponent>();
  auto a = LevelDesign::Split(line);
  auto arg = [&](size_t n) { return n < a.size() ? a[n] : std::string{}; };
  auto number = [&](size_t n, float fallback) {
    try {
      return std::stof(arg(n));
    } catch (...) {
      return fallback;
    }
  };
  auto op = arg(0);
  s->target = arg(1);
  s->text = arg(1);
  static const std::map<std::string, int> codes = {
      {"wait", 0},      {"flag", 1},   {"break", 2},       {"signal", 6},
      {"objective", 9}, {"say", 10},   {"checkpoint", 11}, {"shot", 12},
      {"spawn", 13},    {"move", 14},  {"attack", 15},     {"patrol", 16},
      {"noise", 17},    {"heart", 18}, {"roar", 19},       {"stage", 20},
      {"chapter", 21},  {"clear", 22}};
  auto it = codes.find(op);
  s->action = it == codes.end() ? 25 : it->second;
  if (op == "door")
    s->action = arg(2) == "open" ? 3 : arg(2) == "close" ? 4 : 5;
  if (op == "enable")
    s->action = arg(2) == "0" ? 8 : 7;
  if (op == "shutter")
    s->action = arg(2) == "open" ? 24 : 23;
  if (op == "wait" || op == "stage" || op == "chapter")
    s->value = number(1, 1);
  if (op == "flag")
    s->value = arg(2) == "0" ? 0.f : 1.f;
  if (op == "heart")
    s->value = arg(1) == "max" ? 1.f : 0.f;
  if (op == "shot") {
    s->value = number(2, 2);
    s->text = arg(3);
  }
  if (op == "move") {
    s->extra = number(2, 0);
    s->text = arg(3);
  }
  if (op == "noise") {
    s->value = number(2, 1500);
    s->text = arg(3); // optional cue id (Config/AudioCues.json)
  }
  if (op == "objective" || op == "objectiveCustom") {
    s->action = 9;
    s->target = arg(2);
    s->text = arg(1);
  }
  if (s->action == 25)
    s->text = line;
  return s;
}
inline bool AddStep(PrototypePlacementComponent &p, bool create) {
  if (!create || !p.GetGameObject() ||
      p.GetGameObject()->GetWorld().HasBegunPlay())
    return false;
  auto list = Steps(p.GetGameObject());
  if (list.empty() && !p.useStructuredSteps && !p.item.triggerActions.empty()) {
    int order = 0;
    for (const auto &line : LevelDesign::Split(p.item.triggerActions, '\n'))
      if (!line.empty()) {
        auto *node = p.GetGameObject()->GetWorld().CreateGameObject(
            "트리거 실행 단계", {});
        if (!node || !node->SetParent(p.GetGameObject()))
          return false;
        auto step = Parse(line);
        step->order = order++;
        node->AddComponent(std::move(step));
      }
    list = Steps(p.GetGameObject());
  }
  int order = list.empty() ? 0 : list.back()->order + 1;
  auto *child =
      p.GetGameObject()->GetWorld().CreateGameObject("트리거 실행 단계", {});
  if (!child || !child->SetParent(p.GetGameObject()))
    return false;
  auto step = std::make_unique<TriggerActionComponent>();
  step->order = order;
  child->AddComponent(std::move(step));
  p.useStructuredSteps = true;
  return true;
}
// Content component types. Registered right after the placement base and
// before its fields, so each type can show the fields it uses.
inline bool RegisterViews(ComponentTypeRegistry &r) {
  bool ok = true;
#define MODULE(Type, Description, Base)                                        \
  ok = r.Register<Type, Base>(#Type, {.description = Description}) && ok
  MODULE(HidingContentComponent,
         "은신 가능한 모델/박스 · 기존 은신 동작 재사용",
         PrototypePlacementComponent);
  MODULE(DoorContentComponent, "문 · 키/개폐 시간/회전/소리 편집",
         PrototypePlacementComponent);
  MODULE(ShutterContentComponent, "방화셔터 · 소속 방과 경보 반응",
         DoorContentComponent);
  MODULE(PickupContentComponent, "아이템 습득 · 키 ID와 상호작용 범위",
         PrototypePlacementComponent);
  MODULE(PassageContentComponent, "플레이어 전용 통로 · 진입/탈출점",
         PrototypePlacementComponent);
  MODULE(LureContentComponent, "유인 아이템 · 지속 시간/소리 범위",
         PrototypePlacementComponent);
  MODULE(GeneratorPuzzleComponent, "재사용 발전 퍼즐 · 성공 수/판정/완료 신호",
         PrototypePlacementComponent);
  MODULE(WiringPuzzleComponent, "재사용 배선 퍼즐 · 시간/실수/완료·실패 신호",
         PrototypePlacementComponent);
  MODULE(TriggerContentComponent, "트리거 영역/이벤트 · 조건과 순차 실행",
         PrototypePlacementComponent);
  MODULE(SwitchContentComponent, "상호작용 스위치 · 트리거 단계 실행",
         PrototypePlacementComponent);
  MODULE(ReadableContentComponent, "읽기/안내 장치",
         PrototypePlacementComponent);
  MODULE(PlayerStartContentComponent, "플레이어 시작 위치",
         PrototypePlacementComponent);
  MODULE(EnemyStartContentComponent, "적 시작 위치",
         PrototypePlacementComponent);
  MODULE(PatrolContentComponent, "순찰 지점 · order로 경로 순서 지정",
         PrototypePlacementComponent);
  MODULE(GlassContentComponent, "밟으면 소리 나는 유리 타일",
         PrototypePlacementComponent);
  MODULE(BreakableContentComponent, "파괴 가능한 소품",
         PrototypePlacementComponent);
  MODULE(NoisePropContentComponent, "충돌 소음 소품",
         PrototypePlacementComponent);
  MODULE(SecurityPanelContentComponent, "같은 층 방화셔터 지도 제어판",
         PrototypePlacementComponent);
  MODULE(ConveyorContentComponent,
         "진입·탈출점 사이 이동 장치 · mechanismSeconds가 이동 시간",
         PrototypePlacementComponent);
  MODULE(AreaContentComponent,
         "방/조건 판정 영역 · 다른 컴포넌트가 참조하는 영역",
         PrototypePlacementComponent);
  MODULE(GroundContentComponent, "바닥/계단 지지 영역 · 크기·높이·groundRise",
         PrototypePlacementComponent);
  MODULE(CheckpointContentComponent, "체크포인트 위치",
         PrototypePlacementComponent);
  MODULE(CollisionContentComponent,
         "벽·기둥 충돌 영역 · 크기(halfExtents)가 막는 범위, 자식 메시는 모양만",
         PrototypePlacementComponent);
  MODULE(MarkerContentComponent,
         "위치 표시 · 카메라/이동/소음 단계가 designID로 가리키는 지점",
         PrototypePlacementComponent);
  MODULE(SoundEmitterContentComponent, "음원 · asset WAV / 반복·거리·볼륨",
         PrototypePlacementComponent);
#undef MODULE
  return ok;
}
inline bool Register(ComponentTypeRegistry &r) {
  bool ok = r.Register<GameRulesComponent, Component>(
      "GameRulesComponent",
      {.description =
           "이 맵의 게임 수치. Play 재시작 시 적용 / 맵 저장·Undo 지원"});
  ok = r.Register<ContentMapComponent, PrototypeMapComponent>(
           "ContentMapComponent",
           {.description = "재사용 콘텐츠 전용 맵 실행기 · 1층/지하 스토리 ID "
                           "없이 동작"}) &&
       ok;
  for (auto &rule : Rules()) {
    auto key = std::string(rule.key);
    const bool integral = key == "knockCount" || key == "assistDeaths";
    auto lo = integral ? 1.f : rule.minimum, hi = rule.maximum;
    ok = r.AddField<GameRulesComponent>(
             key, [key](const auto &c) { return c.values.at(key); },
             [key, lo, hi, integral](auto &c, float v) {
               if (!std::isfinite(v) || v < lo || v > hi ||
                   (integral && std::floor(v) != v))
                 return false;
               c.values[key] = v;
               return true;
             },
             {.displayName = rule.label,
              .dragSpeed = integral ? 1.f : .1f,
              .minValue = lo,
              .maxValue = hi}) &&
         ok;
  }
  ok = r.Register<CollisionPreviewComponent, StaticMeshComponent>(
           "CollisionPreviewComponent",
           {.isInternal = true, .description = "편집 전용 충돌 영역 표시 · Play에서는 숨김"}) &&
       ok;
  ok = r.Register<TriggerActionComponent, Component>(
           "TriggerActionComponent",
           {.description =
                "트리거 자식에 부착 · order 순서 · $self는 부모 트리거 ID"}) &&
       ok;
  using S = TriggerActionComponent;
#define SF(name, label)                                                        \
  ok = r.AddField<S>(                                                          \
           #name, [](const S &s) { return s.name; },                           \
           [](S &s, decltype(S::name) v) { s.name = v; },                      \
           {.displayName = label}) &&                                          \
       ok
  SF(order, "실행 순서");
  SF(enabled, "단계 활성");
  SF(target, "대상 ID / 상태 이름 ($self 가능)");
  SF(text, "문구 / 자막 / 소음 효과음 ID");
#undef SF
  ok = r.AddField<S>(
           "action", [](const S &s) { return s.action; },
           [](S &s, int v) {
             if (v < 0 || v >= int(S::Names().size()))
               return false;
             s.action = v;
             return true;
           },
           {.displayName = "실행 동작", .enumNames = S::Names()}) &&
       ok;
  for (bool additional : {false, true})
    ok =
        r.AddField<S>(
            additional ? "extra" : "value",
            [additional](const S &s) { return additional ? s.extra : s.value; },
            [additional](S &s, float v) {
              if (!std::isfinite(v) || v < 0 || v > 100000)
                return false;
              (additional ? s.extra : s.value) = v;
              return true;
            },
            {.displayName = additional ? "이동 동시 연출 시간 (0=없음)"
                                       : "초 / 반경 / 단계 / 상태 (0·1)",
             .dragSpeed = .1f,
             .minValue = 0,
             .maxValue = 100000}) &&
        ok;
  ok = r.AddField<S>(
           "compiled", &S::Line, [](S &, std::string) {},
           {.displayName = "실제 실행 명령",
            .visibility = ComponentFieldVisibility::ReadOnly},
           true) &&
       ok;
  ok =
      r.AddField<S>("targetObject", &S::TargetReference, &S::SetTargetReference,
                    {.displayName = "대상 오브젝트 (선택하면 ID보다 우선)"}) &&
      ok;
  return ok;
}
} // namespace ContentAuthoring
