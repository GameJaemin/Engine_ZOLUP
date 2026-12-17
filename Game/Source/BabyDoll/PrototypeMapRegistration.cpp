#include "PrototypeMapComponent.h"
#include "ContentFieldViews.h"
#include "ContentAuthoring.h"
#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "InteractionVolumes.h"
#include "InteractionTrigger.h"
#include "Component/BoxColliderComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace
{
// The box the game would use if this placement had no authored box, in
// placement-local cm (the placed transform's scale affects the padding).
InteractionVolumes::Box AutomaticInteractionBox(const PrototypePlacementComponent& c, bool ignoreAuthored = false)
{
	// Hiding spots read their points from the anchor children.
	auto item = HidingAuthoring::SnapshotItem(c);
	item.interactionBoxCenter = c.item.interactionBoxCenter;
	item.interactionBoxHalf = c.item.interactionBoxHalf;
	if (const auto* object = c.GetGameObject())
		if (const auto* transform = object->GetComponent<TransformComponent>())
			item.transform = transform->GetWorldTransform();
	if (ignoreAuthored || !InteractionVolumes::IsExplicit(item))
		item.interactionBoxHalf = {};
	const auto boxes = InteractionVolumes::Boxes(item);
	if (boxes.empty()) return {{}, {50, 50, 50}};
	auto low = boxes.front().center - boxes.front().half, high = boxes.front().center + boxes.front().half;
	for (const auto& box : boxes)
	{
		const auto a = box.center - box.half, b = box.center + box.half;
		low = {(std::min)(low.x, a.x), (std::min)(low.y, a.y), (std::min)(low.z, a.z)};
		high = {(std::max)(high.x, b.x), (std::max)(high.y, b.y), (std::max)(high.z, b.z)};
	}
	return {(low + high) * .5f, (high - low) * .5f};
}

// The scripted table smash (TRG01_08 in the special exhibition: break|<table>).
// The trigger Inspector shows the hiding table it names as an object field, so
// a designer picks the table instead of typing its ID.
const PrototypePlacementComponent* FindPlacedContent(const World& world, const std::string& id)
{
	for (const auto& object : world.GetGameObjects())
		if (auto* p = object->GetComponent<PrototypePlacementComponent>(); p && !object->IsPendingDestroy() && p->DesignID() == id)
			return p;
	return nullptr;
}
bool IsHidingTable(const PrototypePlacementComponent* p) { return p && p->item.behavior == ContentBehavior::Hiding; }
const PrototypePlacementComponent* SmashedTable(const PrototypePlacementComponent& c)
{
	if (!c.GetGameObject()) return nullptr;
	for (const auto& line : LevelDesign::Split(ContentAuthoring::Compile(c), '\n'))
	{
		const auto parts = LevelDesign::Split(line);
		if (parts.size() > 1 && parts[0] == "break")
			if (const auto* table = FindPlacedContent(c.GetGameObject()->GetWorld(), parts[1]); IsHidingTable(table)) return table;
	}
	return nullptr;
}
// Points the scene at another table: the break| line and the shot|/attack|/move|
// lines aimed at the old table follow it. A trigger without one gets break|<table>.
bool SetSmashedTable(PrototypePlacementComponent& c, const PrototypePlacementComponent* table)
{
	if (!IsHidingTable(table) || c.useStructuredSteps) return false;
	const auto* old = SmashedTable(c);
	const std::string from = old ? old->DesignID() : std::string{}, to = table->DesignID();
	auto lines = TriggerAuthoring::Lines(c.item.triggerActions, '\n');
	if (from.empty()) lines.push_back("break|" + to);
	else
		for (auto& line : lines)
		{
			auto parts = LevelDesign::Split(line);
			if (parts.size() > 1 && parts[1] == from && (parts[0] == "break" || parts[0] == "shot" || parts[0] == "attack" || parts[0] == "move"))
			{
				parts[1] = to;
				line = TriggerAuthoring::Join(parts, '|');
			}
		}
	return c.SetActions(TriggerAuthoring::Join(lines, '\n'));
}
}

bool RegisterPrototypeMapComponents(TypeRegistry<Component> &registry)
{
	if(!registry.Register<PrototypeEditorPreviewComponent,Component>("PrototypeEditorPreviewComponent",{.description="Graybox authoring lights; disable only in the Play World"}) ||
		!registry.AddField<PrototypeEditorPreviewComponent>("disableInPlay",[](const PrototypeEditorPreviewComponent& c){return c.disableInPlay;},[](PrototypeEditorPreviewComponent& c,bool value){c.disableInPlay=value;}))return false;
	using C = PrototypePlacementComponent;
	// The saved fields live on an internal base. Older maps load as the full
	// "PrototypePlacementComponent" view; content components show their own.
	if (!registry.Register<C, Component>("ContentPlacementData", {.isInternal = true, .description = "Saved data of every content component"}) ||
		!registry.Register<LegacyPlacementComponent, C>("PrototypePlacementComponent", {.description = "BabyDoll prototype gameplay placement (all fields); edit pose with Transform"}) ||
		!ContentAuthoring::RegisterViews(registry) ||
		!registry.Register<PrototypeMapComponent, Component>("PrototypeMapComponent"))
	{
		return false;
	}
	bool ok = TriggerAuthoring::Register(registry) && HidingAuthoring::Register(registry);
	ok = registry.AddField<PrototypeMapComponent>("rulesVersion", &PrototypeMapComponent::GetRulesVersion, &PrototypeMapComponent::SetRulesVersion) && ok;
	ok = registry.AddField<PrototypeMapComponent>("nextLevel", [](const PrototypeMapComponent& c) { return c.nextLevel; }, [](PrototypeMapComponent& c, const std::string& value) { c.nextLevel = value; }, {.displayName = "다음 층 맵 (chapter|2에서 불러옴)"}) && ok;
	ok = registry.AddField<PrototypeMapComponent>("firstLevel", [](const PrototypeMapComponent& c) { return c.firstLevel; }, [](PrototypeMapComponent& c, const std::string& value) { c.firstLevel = value; }, {.displayName = "새 게임 시작 맵 (게임 실행기)"}) && ok;
	ok = registry.AddField<PrototypeMapComponent>("startChapter", [](const PrototypeMapComponent& c) { return c.startChapter; }, [](PrototypeMapComponent& c, int value) { if (value < 1 || value > 2) { return false; } c.startChapter = value; return true; }, {.displayName = "시작 챕터 (1: 1층, 2: 지하 1층)"}) && ok;
	ok = registry.AddField<PrototypeMapComponent>("soloControls", &PrototypeMapComponent::GetSoloControls, &PrototypeMapComponent::SetSoloControls) && ok;
	ok = registry.AddField<PrototypeMapComponent>("sceneryArtToCollisionPreview", [](const PrototypeMapComponent&) { return false; }, [](PrototypeMapComponent& c, bool run) { return run && c.GetGameObject() && ContentAuthoring::SceneryArtToCollisionPreview(c.GetGameObject()->GetWorld()) > 0; }, {.displayName = "배경 교체: 벽·바닥 아트 지우고 충돌 영역 표시"}, true) && ok;
#define FIELD(name) ok = ContentFieldViews::Expose(registry, #name, [](const C &c) { return c.item.name; }, [](C &c, decltype(ContentItem::name) value) { c.item.name = value; }) && ok
	FIELD(source);
	FIELD(templateSource);
	FIELD(asset);
	FIELD(visualAsset);
	FIELD(doorOpenWav);
	FIELD(doorCloseWav);
	FIELD(visualTransform);
	FIELD(collisionOffset);
	// Editing either value of an automatic box (half all 0) starts from the
	// automatic box itself, so a placed prefab's trigger can be resized in place.
	ok = ContentFieldViews::Expose(registry,"interactionBoxCenter",[](const C& c){return c.item.interactionBoxCenter;},[](C& c,Vector3 v){
		if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
		if(!InteractionVolumes::IsExplicit(c.item))c.item.interactionBoxHalf=AutomaticInteractionBox(c).half;
		c.item.interactionBoxCenter=v;return true;},{.displayName="상호작용 박스 / 로컬 중심 cm"}) && ok;
	ok = ContentFieldViews::Expose(registry,"interactionBoxHalf",[](const C& c){return c.item.interactionBoxHalf;},[](C& c,Vector3 v){
		if(!(v.x>=0&&v.y>=0&&v.z>=0)||!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;
		if(v.x==0&&v.y==0&&v.z==0){c.item.interactionBoxHalf={};return true;}
		if(!InteractionVolumes::IsExplicit(c.item))
		{
			const auto automatic=AutomaticInteractionBox(c);
			if(v.x==0)v.x=automatic.half.x; if(v.y==0)v.y=automatic.half.y; if(v.z==0)v.z=automatic.half.z;
			c.item.interactionBoxCenter=automatic.center;
		}
		if(!InteractionVolumes::Valid(v))return false;
		c.item.interactionBoxHalf=v;return true;},{.displayName="상호작용 박스 / 반크기 cm (모두 0=자동)"}) && ok;
	// Sizes the engine trigger (BoxColliderComponent on this object,
	// added as a Pawn-only sensor if missing) to the automatic reach (passage:
	// both mouths + body + 30cm; hiding spot: its entry side).
	ok = ContentFieldViews::Expose(registry,"fitInteractionTrigger",[](const C&){return false;},[](C& c,bool run){
		auto* object=c.GetGameObject();
		if(!run||!object||!object->GetWorld().IsEditorWorld())return run?false:true;
		auto* trigger=InteractionTrigger::Find(*object);
		if(!trigger)
		{
			trigger=static_cast<BoxColliderComponent*>(object->AddComponent(std::make_unique<BoxColliderComponent>()));
			if(!trigger)return false;
			InteractionTrigger::Configure(*trigger);
		}
		const auto automatic=AutomaticInteractionBox(c,true);
		return trigger->SetLocalBox(automatic.center,automatic.half);},
		{.displayName="트리거(BoxCollider)를 자동 크기로 맞추기 · 크기는 BoxColliderComponent에서 수정"},true) && ok;
	ok=ContentFieldViews::Expose(registry, "replaceArt",[](const C&){return std::string();},ContentAuthoring::ReplaceArt,{.displayName="아트 교체 (glTF/프리팹 경로 입력 · 기능은 유지)"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "artFromPrefab",[](const C&){return false;},[](C& c,bool run){return ContentAuthoring::ArtFromPrefabAction(c,run,false);},{.displayName="아트를 프리팹 원본으로 (이 인스턴스)"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "artFromPrefabAll",[](const C&){return false;},[](C& c,bool run){return ContentAuthoring::ArtFromPrefabAction(c,run,true);},{.displayName="아트를 프리팹 원본으로 (같은 프리팹 전체)"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "fitVisualBounds",[](const C&){return false;},ContentAuthoring::FitVisualBounds,{.displayName="현재 아트 메시 크기로 충돌 범위 맞추기"},true)&&ok;
	for(int k=0;k<3;++k)ok=ContentFieldViews::Expose(registry, k==0?"entryPoint":k==1?"hidePoint":"exitPoint",
		[k](const C& c){return HidingAuthoring::Point(c,k);},
		[k](C& c,Vector3 v){return HidingAuthoring::SetPoint(c,k,v);})&&ok;
	FIELD(openOffset);
	FIELD(interactionRadius);
	FIELD(openSeconds);
	FIELD(openYaw);
	FIELD(leafOpenYaw);
	FIELD(keyID);
	FIELD(requiredKeyID);
	FIELD(hidingUses);
	FIELD(hidingExitMask);
	FIELD(hidingEntrySideOnly);
	FIELD(hidingEntryMask);
	{
		struct CameraField{const char* key;const char* label;float ContentItem::*member;float minimum,maximum;};
		for(const auto& f:std::vector<CameraField>{
			{"hidingCameraHeight","은신 카메라 / 높이 cm (숨는 위치 기준)",&ContentItem::hidingCameraHeight,0,1000},
			{"hidingAimHeight","은신 카메라 / 바라보는 높이 cm",&ContentItem::hidingAimHeight,0,1000},
			{"hidingCameraDistance","은신 카메라 / 뒤로 떨어진 거리 cm",&ContentItem::hidingCameraDistance,10,2000},
			{"hidingCameraFov","은신 카메라 / 시야각 도",&ContentItem::hidingCameraFov,10,120}})
			ok=ContentFieldViews::Expose(registry,f.key,[m=f.member](const C& c){return c.item.*m;},[f](C& c,float v){if(!std::isfinite(v)||v<f.minimum||v>f.maximum)return false;c.item.*f.member=v;return true;},{.displayName=f.label,.dragSpeed=1,.minValue=f.minimum,.maxValue=f.maximum})&&ok;
	}
	FIELD(passageKind);
	ok=ContentFieldViews::Expose(registry,"passageFixedCamera",[](const C& c){return c.item.passageFixedCamera;},[](C& c,bool v){c.item.passageFixedCamera=v;},{.displayName="통로 / 배치 고정 카메라 사용"})&&ok;
	ok=ContentFieldViews::Expose(registry,"passageFixedPosition",[](const C& c){return c.item.passageFixedPosition;},[](C& c,Vector3 v){c.item.passageFixedPosition=v;},{.displayName="통로 고정 카메라 / 위치 (로컬 cm)"})&&ok;
	ok=ContentFieldViews::Expose(registry,"passageFixedTarget",[](const C& c){return c.item.passageFixedTarget;},[](C& c,Vector3 v){c.item.passageFixedTarget=v;},{.displayName="통로 고정 카메라 / 바라보는 지점 (로컬 cm)"})&&ok;
	ok=ContentFieldViews::Expose(registry,"passageFixedFov",[](const C& c){return c.item.passageFixedFov;},[](C& c,float v){if(!std::isfinite(v)||v<10||v>120)return false;c.item.passageFixedFov=v;return true;},{.displayName="통로 고정 카메라 / 화각 도",.minValue=10,.maxValue=120})&&ok;
	FIELD(initiallyLocked);
	FIELD(breakable);
	FIELD(color);
 ok = ContentFieldViews::Expose(registry, "halfExtents",[](const C&c){return c.item.halfExtents;},[](C&c,Vector3 v){
  if(c.item.role=="trigger"&&c.GetGameObject()&&c.GetGameObject()->GetComponent<PrototypeTriggerVolumeComponent>()) {
   if((v-Vector3{50,50,50}).Length()>.001f)return false;
  }
  c.item.halfExtents=v;return true;
 }) && ok;
	FIELD(respawnOffset);
	FIELD(groundRise);
	FIELD(intensity);
	FIELD(range);
	FIELD(cone);
	FIELD(volume);
	FIELD(minDistance);
	FIELD(maxDistance);
	FIELD(darkRadius);
	FIELD(flickerTime);
	FIELD(order);
	FIELD(enabled);
	FIELD(collision);
	FIELD(soundPassThrough);
	ok=ContentFieldViews::Expose(registry, "monsterBlocked",[](const C& c){return c.item.monsterBlocked;},[](C& c,bool v){c.item.monsterBlocked=v;},{.displayName="방 / 스티치 진입 금지 (플레이어만 들어감)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "spawnFacing",[](const C& c){return c.item.spawnFacing;},[](C& c,float v){c.item.spawnFacing=v;},{.displayName="체크포인트 / 시작 방향 yaw 도 (-1 = 오브젝트 회전)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "monsterCannotOpen",[](const C& c){return c.item.monsterCannotOpen;},[](C& c,bool v){c.item.monsterCannotOpen=v;},{.displayName="문 / 스티치가 절대 열거나 부수지 못함 (구 규칙, 카드키 문은 문 종류 keycard 사용)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "doorType",[](const C& c){return c.item.doorType;},[](C& c,std::string v){c.item.doorType=std::move(v);},{.displayName="문 / 종류 (normal 일반 2회, reinforced 강화 10회, keycard 카드키: 연 뒤 10회)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "breakKnockCount",[](const C& c){return c.item.breakKnockCount;},[](C& c,int v){if(v<0||v>1000)return false;c.item.breakKnockCount=v;return true;},{.displayName="문 / 두드림 파괴 횟수 (0 = 문 종류 기본: 일반 2, 강화 10)",.minValue=0,.maxValue=1000})&&ok;
	ok=ContentFieldViews::Expose(registry, "knockInterval",[](const C& c){return c.item.knockInterval;},[](C& c,float v){if(!std::isfinite(v)||v<0||v>60)return false;c.item.knockInterval=v;return true;},{.displayName="문 / 두드림 간격 초 (0 = 게임 설정 기본)",.dragSpeed=.05f,.minValue=0,.maxValue=60})&&ok;
	ok=ContentFieldViews::Expose(registry, "boardOnEnter",[](const C& c){return c.item.boardOnEnter;},[](C& c,bool v){c.item.boardOnEnter=v;},{.displayName="벨트 / 걸어 들어가면 탑승 (끄면 [타기]로만)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "consumeOnUse",[](const C& c){return c.item.consumeOnUse;},[](C& c,bool v){c.item.consumeOnUse=v;},{.displayName="카드 / 리더기에 쓰면 카드 칸에서 사라짐"})&&ok;
	ok=ContentFieldViews::Expose(registry, "inventoryIcon",[](const C& c){return c.item.inventoryIcon;},[](C& c,std::string v){c.item.inventoryIcon=std::move(v);},{.displayName="인벤토리 / 들고 있을 때 이미지 (png, 예: Game/Content/BabyDoll/UI/Key.png)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "designID",[](const C& c){return c.item.designID;},[](C& c,std::string id){c.item.designID=id;if(c.GetGameObject())c.identityOwner=c.GetGameObject()->GetObjectID().ToString();},{.displayName="식별 ID (비우면 자동 / 복제 시 새 ID)"})&&ok;
	ok = ContentFieldViews::Expose(registry, "devTeleportLabel",
		[](const C& c) { return c.item.devTeleportLabel; },
		[](C& c, std::string label) { c.item.devTeleportLabel = std::move(label); },
		{.displayName = "이동 목록 표시 이름"}) && ok;
	ok=ContentFieldViews::Expose(registry, "identityOwner",[](const C& c){return c.identityOwner.empty()&&c.GetGameObject()?c.GetGameObject()->GetObjectID().ToString():c.identityOwner;},[](C& c,std::string id){c.identityOwner=id;},{.visibility=FieldVisibility::Hidden})&&ok;
	FIELD(role); FIELD(triggerEvent); FIELD(triggerTarget);
	const std::vector<std::string> eventCodes={"","enter","start","interact","pickup","hide","exit","open","close","signal","readClose","restart","mistake"};
	ok=ContentFieldViews::Expose(registry, "eventType",[eventCodes](const C& c){auto it=std::find(eventCodes.begin(),eventCodes.end(),c.item.triggerEvent);return it==eventCodes.end()?int(eventCodes.size()):int(it-eventCodes.begin());},[eventCodes](C& c,int v){if(v<0||v>int(eventCodes.size()))return false;if(v==int(eventCodes.size()))return true;c.item.triggerEvent=eventCodes[v];if(v>2&&c.item.triggerTarget.empty())c.item.triggerTarget="$self";return true;},{.displayName="트리거 / 발동 이벤트",.enumNames={"이벤트 없음","영역 진입","시작","상호작용","습득","은신 진입","은신 탈출","문 열기","문 닫기","신호 수신","읽기 종료","체크포인트 재시작","영역 안 발실수","직접 입력 코드"}},true)&&ok;
	FIELD(triggerCondition); FIELD(triggerOnce);
	ok=ContentFieldViews::Expose(registry, "triggerActions",[](const C& c){return ContentAuthoring::Compile(c);},[](C& c,std::string s){return c.SetActions(std::move(s));},{.displayName="직접 실행 코드 (구조화 단계 사용 시 읽기 전용)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "useStructuredSteps",[](const C& c){return c.useStructuredSteps;},[](C& c,bool v){c.useStructuredSteps=v;},{.displayName="자식 컴포넌트의 순차 실행 단계 사용"})&&ok;
	ok=ContentFieldViews::Expose(registry, "smashTableObject",[](const C& c){return SmashedTable(c);},[](C& c,const C* table){return SetSmashedTable(c,table);},{.displayName="연출 / 스티치가 부술 숨기 책상 (break| 대상, 숨기 책상만 선택)"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "addActionStep",[](const C&){return false;},ContentAuthoring::AddStep,{.displayName="실행 단계 하나 추가"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "resolvedID",[](const C& c){return c.Export().designID;},[](C&,std::string){},{.displayName="실제 참조 ID (비우면 자동 생성)",.visibility=FieldVisibility::ReadOnly},true)&&ok;
	FIELD(reusableDevice);FIELD(activationCondition);FIELD(completionFlag);FIELD(successSignal);FIELD(failureSignal);
	ok=ContentFieldViews::Expose(registry, "unlockCondition",[](const C& c){return c.item.unlockCondition;},[](C& c,std::string v){c.item.unlockCondition=std::move(v);},{.displayName="문 / 해제 조건 (비우면 기존 잠금 규칙, 예: fired:TRG01_04)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "openedBy",[](const C& c){return c.item.openedBy;},[](C& c,std::string v){c.item.openedBy=std::move(v);},{.displayName="문 / 이 장치로만 열림 (카드리더기 식별 ID, 있으면 문은 상호작용 안 됨)"})&&ok;
	FIELD(ownerRoom);FIELD(monitoredShutter);
	ok=ContentFieldViews::Expose(registry, "requiredKeyObject",[](const C& c){return c.LinkedContent(c.requiredKeyObject);},[](C& c,const C* p){c.requiredKeyObject=p&&p->GetGameObject()?p->GetGameObject()->GetObjectID():ObjectID{};},{.displayName="문 / 여는 열쇠 오브젝트 (지정하면 키 번호 자동)"})&&ok;
	for(bool monitor:{false,true})ok=ContentFieldViews::Expose(registry, monitor?"monitoredShutterObject":"ownerRoomObject",[monitor](const C& c){return c.LinkedContent(monitor?c.monitoredShutterObject:c.ownerRoomObject);},[monitor](C& c,const C* p){(monitor?c.monitoredShutterObject:c.ownerRoomObject)=p&&p->GetGameObject()?p->GetGameObject()->GetObjectID():ObjectID{};},{.displayName=monitor?"퍼즐 / 감시할 셔터 오브젝트":"셔터 / 소속 방 오브젝트"})&&ok;
	for(bool generator:{false,true})ok=ContentFieldViews::Expose(registry, generator?"generatorShutterBreakSeconds":"shutterBreakSeconds",[generator](const C& c){return generator?c.item.generatorShutterBreakSeconds:c.item.shutterBreakSeconds;},[generator](C& c,float v){if(!std::isfinite(v)||v<0||v>10000)return false;(generator?c.item.generatorShutterBreakSeconds:c.item.shutterBreakSeconds)=v;return true;},{.displayName=generator?"셔터 / 발전기 파괴 초 (0=맵 공통)":"셔터 / 일반 파괴 초 (0=맵 공통)",.dragSpeed=.1f,.minValue=0,.maxValue=10000})&&ok;
	for(bool mistakes:{false,true})ok=ContentFieldViews::Expose(registry, mistakes?"puzzleMistakes":"puzzleCount",[mistakes](const C& c){return mistakes?c.item.puzzleMistakes:c.item.puzzleCount;},[mistakes](C& c,int v){if(v<1||v>(mistakes?9:16))return false;(mistakes?c.item.puzzleMistakes:c.item.puzzleCount)=v;return true;},{.displayName=mistakes?"퍼즐 / 경보까지 실수 한도 (1~9)":"퍼즐 / 성공 횟수·입력 칸 (1~16)"})&&ok;
	struct DeviceField{const char* key;const char* label;float ContentItem::*member;float minimum,maximum;};
	for(const auto& f:std::vector<DeviceField>{{"puzzleMarkerSpeed","퍼즐 / 타이밍 표시 속도",&ContentItem::puzzleMarkerSpeed,.001f,100},{"puzzleTrackRadius","퍼즐 / 마우스 추적 허용 반경",&ContentItem::puzzleTrackRadius,.001f,1},{"puzzleTrackGain","퍼즐 / 추적 게이지 증가 속도",&ContentItem::puzzleTrackGain,.001f,100},{"puzzleTrackLoss","퍼즐 / 추적 게이지 감소 속도",&ContentItem::puzzleTrackLoss,0,100},{"puzzleWindow","퍼즐 / 기본 타이밍 판정 폭",&ContentItem::puzzleWindow,.001f,1},{"puzzleWindowBonus","퍼즐 / 추적 보너스 판정 폭",&ContentItem::puzzleWindowBonus,0,1},{"puzzleBallX","퍼즐 / 공 가로 속도",&ContentItem::puzzleBallX,.001f,10},{"puzzleBallY","퍼즐 / 공 세로 속도",&ContentItem::puzzleBallY,.001f,10},{"alarmSeconds","장치 / 소음 경보 유지 초 (0=없음)",&ContentItem::alarmSeconds,0,600}}){auto member=f.member;float lo=f.minimum,hi=f.maximum;ok=ContentFieldViews::Expose(registry, f.key,[member](const C& c){return c.item.*member;},[member,lo,hi](C& c,float v){if(!std::isfinite(v)||v<lo||v>hi)return false;c.item.*member=v;return true;},{.displayName=f.label,.dragSpeed=.01f,.minValue=lo,.maxValue=hi})&&ok;}
	FIELD(mechanismSeconds); FIELD(mechanismRadius);
	{
		struct LureField{const char* key;const char* label;float ContentItem::*member;float minimum,maximum,speed;};
		for(const auto& f:std::vector<LureField>{
			{"lureSoundStart","오리·라디오 / 소리 시작 초 (내려놓은 뒤)",&ContentItem::lureSoundStart,0,600,.1f},
			{"lureSoundEnd","오리·라디오 / 소리 끝 초 (내려놓은 뒤, -1 = 맵 공통: 오리 lureDuration, 라디오 지직+방송)",&ContentItem::lureSoundEnd,-1,600,.1f},
			{"lureTravelDistance","오리 / 이동 거리 cm (-1 = 맵 공통 lureDistance)",&ContentItem::lureTravelDistance,-1,10000,5},
			{"lureNoiseRadius","오리·라디오 / 소음 범위 cm (-1 = 맵 공통 lureRadius)",&ContentItem::lureNoiseRadius,-1,10000,10},
			{"lureMoveSpeed","오리 / 이동 속도 cm/초 (-1 = 맵 공통 lureSpeed)",&ContentItem::lureMoveSpeed,-1,2000,1},
			{"lureSoundInterval","오리 / 소리 재생 간격 초 (Sound Wav가 있으면 그 파일, 없으면 lure_tick)",&ContentItem::lureSoundInterval,.05f,60,.05f},
			{"lureWallStopAngle","오리 / 벽 정면 판정 각도 도 (이 안이면 벽 앞에서 멈춤, 밖이면 벽을 따라 미끄러짐)",&ContentItem::lureWallStopAngle,0,89,.5f}})
		{
			auto member=f.member;const float lo=f.minimum,hi=f.maximum;
			ok=ContentFieldViews::Expose(registry,f.key,[member](const C& c){return c.item.*member;},[member,lo,hi](C& c,float v){if(!std::isfinite(v)||v<lo||v>hi)return false;c.item.*member=v;return true;},{.displayName=f.label,.dragSpeed=f.speed,.minValue=lo,.maxValue=hi})&&ok;
		}
	}
	FIELD(looping);
	FIELD(proximity);
#undef FIELD
	ok = ContentFieldViews::Expose(registry, "kind", [](const C &c)
			 { return static_cast<int>(c.item.kind); }, [](C &c, int value)
			 { if (value < 0 || value > 13) return false; c.item.kind = static_cast<ContentKind>(value); return true; }, {.enumNames = {"Existing", "Box", "Model", "Point light", "Spot light", "Player start", "Monster start", "Patrol", "Checkpoint", "Sound", "Obstacle", "Ground", "Traversal", "Exit"}}) &&
		ok;
	ok = ContentFieldViews::Expose(registry, "behavior", [](const C &c)
			 { return static_cast<int>(c.item.behavior); }, [](C &c, int value)
			 { if (value < 0 || value > 10) return false; c.item.behavior = static_cast<ContentBehavior>(value); return true; }, {.enumNames = {"None", "Hiding", "Key", "Door", "Passage", "Evacuation map", "Glass tile", "Breakable pot", "Cymbal toy", "Lure", "Mechanism"}}) &&
		ok;
	ok = ContentFieldViews::Expose(registry, "soundRadius", [](const C &c)
			 { return c.item.sound.hearingRadius.value_or(-1.0f); }, [](C &c, float v)
			 { c.item.sound.hearingRadius = v < 0 ? std::nullopt : std::optional<float>{v}; }) &&
		ok;
	ok = ContentFieldViews::Expose(registry, "soundWav", [](const C &c)
			 { return c.item.sound.wav; }, [](C &c, std::string v)
			 { c.item.sound.wav = std::move(v); }) &&
		ok;
	ok = ContentFieldViews::Expose(registry, "soundVolume", [](const C &c)
			 { return c.item.sound.volume; }, [](C &c, float v)
			 { c.item.sound.volume = v; }) &&
		ok;
	return ContentAuthoring::Register(registry)&&ok;
}
