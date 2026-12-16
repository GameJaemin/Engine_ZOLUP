#include "ContentAuthoring.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/SkinComponent.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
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

auto ContentAuthoring::Rules() -> const std::vector<Rule> & {
  // Map-wide numbers first, then every designer-facing Prototype.json value
  // (PrototypeTuningFields with an editorLabel) under the same key. Their
  // defaults are the Prototype.json values, so a map saved before a key
  // existed plays exactly as before.
  static const std::vector<Rule> rules = [] {
    std::vector<Rule> list = {
      {"tentacleOpenStartDistance", "촉수 / 열리기 시작 거리 cm (OpenStartDist)", 1500.f, .001f, 10000},
      {"tentacleOpenFullDistance", "촉수 / 완전히 열리는 거리 cm (OpenFullDist)", 650.f, 0, 10000},
      {"tentacleOpenSpeed", "촉수 / 열리는 속도 (OpenSpeed)", .9f, .001f, 10},
      {"tentacleCloseSpeed", "촉수 / 닫히는 속도 (CloseSpeed)", .55f, .001f, 10},
      {"titleCameraBlendSeconds", "화면 / 시작 카메라 전환 초", 1.8f, 1.5f, 2.0f},
      {"titleCameraEasePower", "화면 / 시작 카메라 보간 곡선 지수", 2.0f, 1.f, 4.f},
      {"runSpeed", "이동 / 최고 속도 (PlayerMaxSpeed)", 680.0f, .001f, 10000},
      {"minimumWalkSpeed", "이동 / 최소 보행 속도", 200.0f, .001f, 10000},
      {"patrol1", "적 1층 / 배회 속도", 170.0f, .001f, 10000},
      {"chase1", "적 1층 / 추격 속도", 400.0f, .001f, 10000},
      {"investigate1", "적 1층 / 조사 속도", 600.0f, .001f, 10000},
      {"patrol2", "적 지하 / 배회 속도", 170.0f, .001f, 10000},
      {"chase2", "적 지하 / 추격 속도", 400.0f, .001f, 10000},
      {"investigate2", "적 지하 / 조사 속도", 600.0f, .001f, 10000},
      {"monsterRadius", "충돌 / 적 반지름 cm", 28.0f, .001f, 10000},
      {"playerRadius", "충돌 / 플레이어 반지름 cm", 28.0f, .001f, 10000},
      {"navigationCell", "길찾기 / 격자 크기 cm", 10.0f, .001f, 10000},
      {"lureSpeed", "유인 / 접근 속도", 50.0f, .001f, 10000},
      {"fixedCamBlendTime", "통로 / 고정 카메라 전환 초 (FixedCamBlendTime)", .5f, .001f, 15},
      {"pickupSeconds", "동작 / 아이템 줍기 잠금 초", 1.2f, .001f, 15},
      {"radioDuration", "유인 / 라디오 소리 지속 초 (RadioDuration)", 10.f, .1f, 600},
      {"lureDuration", "유인 / 인형 소리 지속 초 (LureDuration)", 10.f, .1f, 30},
      {"lureRadius", "유인 / 소리 반경 cm (LureRadius)", 4500.f, .001f, 10000},
      {"lureBreakDistance", "유인 / 스티치가 부수는 거리 cm (LureBreakDist)", 130.0f, .001f, 10000},
      {"lureSmashStrike", "유인 / 내려치기 시작에서 부서지기까지 초", 0.7f, .001f, 5},
      {"smashLoopRest", "라디오 / 계속 내려치기 사이에 쉬는 초", 0.8f, 0.f, 10},
      {"cardDoorWaitSeconds", "적 / 카드키 문 앞 대기 후 순찰 복귀 초", 3.0f, .001f, 600},
      {"cardDoorWaitRadius", "적 / 카드키 문 앞 대기 판정 거리 cm", 250.0f, .001f, 10000},
      {"beltDownSpeed", "벨트 / 하행 벨트가 미는 속도 cm/s", 260.0f, .001f, 10000},
      {"beltUpstreamAllowance", "벨트 / 하행 중 거슬러 걸어 상쇄하는 최대 속도 (미는 속도 이하면 오르지 못함)", 260.0f, 0, 10000},
      {"beltWidth", "벨트 / 하행 벨트 폭 cm (옆으로 움직이는 범위)", 240.0f, 1, 2000},
      {"beltStepOffSeconds", "벨트 / 옆으로 내려서는 데 걸리는 초", 0.7f, .1f, 5},
      {"beltShredderMargin", "벨트 / 벨트 끝(파쇄기) 몇 cm 앞에서 사망", 40.0f, 0, 2000},
      {"beltUpSpeed", "벨트 / 상행 속도", 190.0f, .001f, 10000},
      {"monsterBeltSpeed", "벨트 / 적 이동 속도", 300.0f, .001f, 10000},
      {"monsterBeltGap", "벨트 / 상행 중 적이 플레이어 뒤에 두는 최소 거리 cm", 600.0f, 0, 10000},
      {"beltLandGraceSeconds", "벨트 / 플레이어가 내린 뒤 적이 벨트에서 내리기까지 초", 5.0f, 0, 600},
      {"beltAlarmInterval", "벨트 / 경보 간격 초", 1.15f, .001f, 10000},
      {"shutterBreakSeconds", "셔터 / 일반 경보 파괴 초", 3.2f, .001f, 10000},
      {"normalDoorBreakCount", "문 / 일반 문 파괴 두드림 횟수 (NormalDoorBreakCount)", 2.0f, 1, 1000},
      {"reinforcedDoorBreakCount", "문 / 강화문·연 카드키 문 파괴 두드림 횟수 (ReinforcedDoorBreakCount)", 10.0f, 1, 1000},
      {"doorKnockInterval", "문 / 두드리기 간격 초 (DoorKnockInterval)", 1.0f, .01f, 60},
      {"knockGiveUpSeconds", "문 / 두드릴 자리에 다가가지 못하면 포기하는 초", 4.0f, .1f, 60},
      {"doorOpenTimePatrol", "문 / 정찰 중 문 여는 시간 초 (DoorOpenTimePatrol, 기획 확인 필요)", 1.5f, .05f, 60},
      {"assistDeaths", "도움 / 사망 횟수 기준", 5.0f, .001f, 10000},
      {"cameraDistance", "카메라 / 기본 거리", 430.0f, .001f, 10000},
      {"cameraShoulder", "카메라 / 어깨 오프셋", 35.0f, .001f, 10000},
      {"runningCameraDistance", "카메라 / 달리기 거리", 560.0f, .001f, 10000},
      {"radioApproachSpeed", "연출 / 라디오 접근 속도", 400.0f, .001f, 10000},
      {"spaceScale1", "가져오기 / 1층 기준 배율", 1.35f, .001f, 10000},
      {"interactionFacingAngle", "상호작용 / 허용 각도", 45.0f, .001f, 180},
      {"crawlZoneAngle", "상호작용 / 통로 진입: 가려는 방향과 시선의 허용 각도 (범위는 통로 트리거 박스)", 55.0f, 5, 89},
      {"interactShowRadius", "상호작용 / 회색 안내 표시 반경 cm (v5 InteractShowRadius)", 400.0f, .001f, 10000},
      {"radioTypeSpeed", "UI / 라디오 자막 초당 글자 수 (v5 RadioTypeSpeed)", 15.0f, .001f, 1000},
      {"radioTextMaxLines", "UI / 라디오 자막 최대 줄 수 (v5 RadioTextMaxLines)", 3.0f, 1, 20},
      {"tutorialDelay", "UI / 초반 조작 안내: 새 게임 시작 후 뜨기까지 초 (조작 잠금이 풀린 뒤에만 뜸. 시작 자막 4초 뒤)", 4.5f, 0, 60},
      {"tutorialHalfSteps", "UI / 초반 조작 안내: 반투명이 되는 걸음 수 (UI v2 TutorialFadeSteps)", 4.0f, 0, 100},
      {"tutorialHideSteps", "UI / 초반 조작 안내: 사라지는 걸음 수 (UI v2 TutorialFadeSteps)", 8.0f, 1, 100},
      {"hudHideCut", "UI / 연출 중 HUD 숨김: 컷(시나리오 카메라) 동안 HUD·라디오 자막·소음 링·CCTV·상호작용 안내 숨김, 컷 자막은 보임 (1 = 켬, UI v2 29장)", 1.0f, 0, 1},
      {"hudHideIntro", "UI / 연출 중 HUD 숨김: 시작 연출(새 게임·이어하기) 동안 숨기고 조작 잠금이 풀리면 나타남 (1 = 켬, UI v2 29장 IntroHudHideTime 7초 대신)", 1.0f, 0, 1},
      {"hudIntroDelay", "UI / 연출 중 HUD 숨김: 조작 잠금이 풀린 뒤 더 숨겨 둘 초", 0.0f, 0, 60},
      {"footPressSeconds", "UI / 발 차례 버튼: 맞게 눌렀을 때 눌린 그림을 보이는 초 (UI v2 13장 0.1초)", 0.1f, 0, 2},
      {"footCorrectFlashSeconds", "UI / 발 차례 버튼: 맞게 눌렀을 때 흰 테두리를 보이는 초 (UI v2 31장 CorrectFlashTime 0.15초, 제안)", 0.15f, 0, 2},
      {"footMistakeFlashSeconds", "UI / 발 차례 버튼: 틀렸을 때 빨간 테두리·흔들림을 보이는 초 (기획서에 없어 아트 시안 0.26초)", 0.26f, 0, 2},
      {"footMistakeShake", "UI / 발 차례 버튼: 틀렸을 때 좌우로 흔들리는 폭 px (UI v2 13장, 0이면 안 흔들림)", 6.0f, 0, 50},
      {"respawnWaitForKey", "재시작 / 죽은 뒤 아무 키 대기 (1 = 켬)", 1.0f, 0, 1},
      {"wakeInputLock", "재시작 / Wake_Up 동안 입력 잠금 (1 = 켬)", 1.0f, 0, 1},
      {"hidePushOutDistance", "숨기 / 테이블 파괴 시 숨은 자리에서 굴러 나오는 거리 cm (출구보다 가까우면 출구까지)", 260.0f, .001f, 1000},
      {"hidePushOutCatchGrace", "숨기 / 테이블 파괴 후 굴러 나온 뒤 잡히지 않는 초", 1.0f, 0, 10},
      {"interactPopTime", "상호작용 / 활성 시 커졌다 돌아오는 초 (v5 InteractPopTime), 누를 때도 같은 초로 커진다 (UI v2 15장)", .1f, .001f, 5},
      {"interactPressSeconds", "상호작용 / 누른 순간 그 안내를 눌린 키캡으로 붙잡아 보이는 초 (UI v2 15장 0.1초, 0이면 끔)", .1f, 0, 2},
      {"interactPromptBox", "상호작용 / 안내 모양 0 = A안 입체 키(상자 없음), 1 = B안 사각 상자 (UI v2 14장)", 0.0f, 0, 1},
      {"catchDistance2", "적 지하 / 포획 거리 cm", 130.0f, .001f, 10000},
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

auto ContentAuthoring::Self(std::string text, const std::string &id) -> std::string {
  for (size_t pos = 0; (pos = text.find("$self", pos)) != std::string::npos;
       pos += id.size())
    text.replace(pos, 5, id);
  return text;
}

GameRulesComponent::GameRulesComponent() {
    for (auto &r : ContentAuthoring::Rules())
      values[r.key] = r.value;
  }

ContentMapComponent::ContentMapComponent() { SetRulesVersion(6); }

HidingContentComponent::HidingContentComponent() {
    item.behavior = ContentBehavior::Hiding;
    item.collision = true;
  }

auto HidingContentComponent::OnRegister() -> void {
    if (!GetGameObject()->GetComponent<PrototypeHidingAuthoringComponent>())
      GetGameObject()->AddComponent(
          std::make_unique<PrototypeHidingAuthoringComponent>());
  }

DoorContentComponent::DoorContentComponent() {
    item.behavior = ContentBehavior::Door;
    item.role = "door";
    item.collision = true;
  }

ShutterContentComponent::ShutterContentComponent() {
    item.role = "shutter";
    item.initiallyLocked = false;
  }

PickupContentComponent::PickupContentComponent() {
    item.behavior = ContentBehavior::Key;
    item.role = "pickup";
  }

PassageContentComponent::PassageContentComponent() {
    item.behavior = ContentBehavior::Passage;
    item.role = "passage";
    item.collision = true;
  }

LureContentComponent::LureContentComponent() {
    item.behavior = ContentBehavior::Lure;
    item.role = "doll";
  }

GeneratorPuzzleComponent::GeneratorPuzzleComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "generator";
    item.reusableDevice = true;
    item.completionFlag = "$self.done";
    item.successSignal = "$self.done";
  }

WiringPuzzleComponent::WiringPuzzleComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "convpanel";
    item.reusableDevice = true;
    item.completionFlag = "$self.done";
    item.successSignal = "$self.done";
    item.failureSignal = "$self.alarm";
  }

TriggerContentComponent::TriggerContentComponent() {
    item.role = "trigger";
    item.triggerEvent = "enter";
    item.collision = false;
  }

auto TriggerContentComponent::OnRegister() -> void {
    if (!GetGameObject()->GetComponent<PrototypeTriggerVolumeComponent>())
      GetGameObject()->AddComponent(
          std::make_unique<PrototypeTriggerVolumeComponent>());
  }

SwitchContentComponent::SwitchContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "switch";
    item.triggerEvent = "interact";
    item.triggerTarget = "$self";
    item.triggerOnce = false;
  }

ReadableContentComponent::ReadableContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "sign";
  }

PlayerStartContentComponent::PlayerStartContentComponent() {
    item.kind = ContentKind::PlayerStart;
    item.role = "start";
  }

EnemyStartContentComponent::EnemyStartContentComponent() {
    item.kind = ContentKind::MonsterStart;
    item.role = "enemyStart";
  }

PatrolContentComponent::PatrolContentComponent() {
    item.kind = ContentKind::Patrol;
    item.role = "patrol";
  }

GlassContentComponent::GlassContentComponent() {
    item.behavior = ContentBehavior::GlassTile;
    item.role = "glass";
  }

BreakableContentComponent::BreakableContentComponent() {
    item.behavior = ContentBehavior::BreakablePot;
    item.collision = true;
    item.breakable = true;
  }

NoisePropContentComponent::NoisePropContentComponent() { item.behavior = ContentBehavior::CymbalToy; }

SecurityPanelContentComponent::SecurityPanelContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "secpanel";
  }

ConveyorContentComponent::ConveyorContentComponent() {
    item.behavior = ContentBehavior::Mechanism;
    item.role = "conveyor";
    item.successSignal = "$self.done";
  }

AreaContentComponent::AreaContentComponent() { item.role = "room"; }

GroundContentComponent::GroundContentComponent() {
    item.kind = ContentKind::Ground;
    item.role = "floor";
    item.halfExtents = {500, 1, 500};
  }

CollisionContentComponent::CollisionContentComponent() {
    item.kind = ContentKind::Box;
    item.collision = true;
  }

MarkerContentComponent::MarkerContentComponent() {
    item.kind = ContentKind::Box;
    item.role = "marker";
  }

TitleCameraContentComponent::TitleCameraContentComponent() {
    item.kind = ContentKind::Box;
    item.role = "titleCamera";
    item.collision = false;
    item.halfExtents = {20, 20, 20};
  }

void TitleCameraContentComponent::BeginPlay() {
    PrototypePlacementComponent::BeginPlay();
    // The camera-shaped meshes only help aiming in the editor.
    std::vector<GameObject *> nodes{GetGameObject()};
    for (std::size_t n = 0; n < nodes.size(); ++n) {
      if (auto *mesh = nodes[n]->GetComponent<StaticMeshComponent>())
        mesh->SetStaticMesh(nullptr);
      for (auto *child : nodes[n]->GetChildren())
        nodes.push_back(child);
    }
  }

CheckpointContentComponent::CheckpointContentComponent() {
    item.kind = ContentKind::Checkpoint;
    item.role = "marker";
  }

SoundEmitterContentComponent::SoundEmitterContentComponent() {
    item.kind = ContentKind::Sound;
    item.role = "sound";
    item.looping = true;
  }

auto TriggerActionComponent::TargetReference() const -> const PrototypePlacementComponent * {
    if (!GetGameObject() || !targetObject.IsValid())
      return nullptr;
    auto *object = GetGameObject()->GetWorld().FindGameObject(targetObject);
    return object && !object->IsPendingDestroy()
               ? object->GetComponent<PrototypePlacementComponent>()
               : nullptr;
  }

auto TriggerActionComponent::SetTargetReference(const PrototypePlacementComponent *p) -> void {
    targetObject = p && p->GetGameObject() ? p->GetGameObject()->GetObjectID()
                                           : ObjectID{};
  }

auto TriggerActionComponent::Names() -> const std::vector<std::string> & {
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
                                               "직접 명령 (호환)",
                                               "다른 맵으로 이동 (레벨 전환)"};
    return n;
  }

auto TriggerActionComponent::Line() const -> std::string {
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
    case 26: // text: map path, target: arrival designID, value: fade seconds
      return "level|" + text + "|" + target + "|" + number(value);
    }
    return {};
  }

auto ContentAuthoring::IsArtOnly(const GameObject &node) -> bool {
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

auto ContentAuthoring::ReplaceArt(PrototypePlacementComponent &p, std::string path) -> bool {
  auto *root = p.GetGameObject();
  if (path.empty() || !root || !root->GetWorld().IsEditorWorld())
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
  if (auto *mesh = root->GetComponent<StaticMeshComponent>())
    mesh->SetStaticMesh(nullptr);
  if (!visual->SetParent(root))
    return false;
  visual->GetComponent<TransformComponent>()->SetTransform(Transform{});
  p.item.visualAsset.clear(); // the art is now placed; nothing to build at Play
  return true;
}

auto ContentAuthoring::InstanceRootOf(GameObject *o) -> GameObject * {
  for (; o; o = o->GetParent())
    if (o->GetComponent<PrefabInstanceComponent>())
      return o;
  return nullptr;
}

auto ContentAuthoring::ArtFromPrefab(GameObject &root) -> int {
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
  auto &registry = TypeRegistry<Component>::Get();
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
        const auto *field = TypeRegistry<Component>::FindField(*type, name);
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

auto ContentAuthoring::ArtFromPrefabAction(PrototypePlacementComponent &p, bool run, bool everyInstance) -> bool {
  auto *root = p.GetGameObject() ? InstanceRootOf(p.GetGameObject()) : nullptr;
  if (!run || !root || !root->GetWorld().IsEditorWorld())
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

auto ContentAuthoring::SceneryArtToCollisionPreview(World &world) -> int {
  if (!world.IsEditorWorld())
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
    (void)box->SetMaterial(0, material);
    const bool ground = item.kind == ContentKind::Ground;
    Transform t;
    t.position = ground ? Vector3{} : item.collisionOffset;
    t.scale = {2 * item.halfExtents.x, ground ? 2.f : 2 * item.halfExtents.y, 2 * item.halfExtents.z};
    preview->GetComponent<TransformComponent>()->SetTransform(t);
    ++count;
  }
  return count;
}

auto ContentAuthoring::FitVisualBounds(PrototypePlacementComponent &p, bool fit) -> bool {
  auto *root = p.GetGameObject();
  if (!fit || !root || !root->GetWorld().IsEditorWorld())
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
          mesh && mesh->GetStaticMesh())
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

auto ContentAuthoring::Steps(const GameObject *root) -> std::vector<const TriggerActionComponent *> {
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

auto ContentAuthoring::Compile(const PrototypePlacementComponent &p) -> std::string {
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

auto ContentAuthoring::Parse(const std::string &line) -> std::unique_ptr<TriggerActionComponent> {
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
  if (op == "level") {
    s->action = 26;
    s->text = arg(1);
    s->target = arg(2);
    s->value = number(3, 1);
  }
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
  // checkpoint|yaw (SpawnFacing) and other argument forms the step editor has
  // no field for stay as a raw line so saving never drops the argument.
  if (op == "checkpoint" && !arg(1).empty())
    s->action = 25;
  if (s->action == 25)
    s->text = line;
  return s;
}

auto ContentAuthoring::AddStep(PrototypePlacementComponent &p, bool create) -> bool {
  if (!create || !p.GetGameObject() ||
      !p.GetGameObject()->GetWorld().IsEditorWorld())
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

auto ContentAuthoring::RegisterViews(TypeRegistry<Component> &r) -> bool {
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
  MODULE(TitleCameraContentComponent,
         "타이틀 화면 카메라 · 이 위치에서 앞(+Z, 렌즈 쪽)을 찍음 / "
         "카메라 모양 메시는 Play에서 숨김",
         PrototypePlacementComponent);
  MODULE(SoundEmitterContentComponent, "음원 · asset WAV / 반복·거리·볼륨",
         PrototypePlacementComponent);
#undef MODULE
  return ok;
}

auto ContentAuthoring::Register(TypeRegistry<Component> &r) -> bool {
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
    const bool integral = key == "normalDoorBreakCount" ||
                          key == "reinforcedDoorBreakCount" || key == "assistDeaths";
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
  SF(target, "대상 ID / 상태 이름 ($self 가능) / 맵 이동: 도착 지점 ID");
  SF(text, "문구 / 자막 / 소음 효과음 ID / 맵 이동: 맵 경로");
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
            .visibility = FieldVisibility::ReadOnly},
           true) &&
       ok;
  ok =
      r.AddField<S>("targetObject", &S::TargetReference, &S::SetTargetReference,
                    {.displayName = "대상 오브젝트 (선택하면 ID보다 우선)"}) &&
      ok;
  return ok;
}
