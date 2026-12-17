#include "PrototypeMapComponent.h"
#include "InteractionTrigger.h"
#include "InteractionVolumes.h"
#include "Component/BoxColliderComponent.h"
#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "ContentAuthoring.h"
#include "StoryIDs.h"
#include "GameRig.h"
#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "BabyDollAudio.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/LightComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "GameObject.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "Scene/SceneSnapshot.h"
#include "Scene/SnapshotJson.h"
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>
#include "World.h"
#include <algorithm>
#include <functional>
#include <cmath>
#include <imgui.h>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

const PrototypePlacementComponent* PrototypePlacementComponent::LinkedContent(ObjectID id) const
{
	if(!GetGameObject()||!id.IsValid())return nullptr;
	auto* root=GetGameObject()->GetWorld().FindGameObject(id);return root&&!root->IsPendingDestroy()?root->GetComponent<PrototypePlacementComponent>():nullptr;
}
std::string PrototypePlacementComponent::DesignID() const
{
	if(!GetGameObject())return item.designID;
	const auto current=GetGameObject()->GetObjectID().ToString();
	return item.designID.empty()||(!identityOwner.empty()&&identityOwner!=current)?"content."+current:item.designID;
}
ContentItem PrototypePlacementComponent::Export() const
{
	auto result=item;
	result.designID=DesignID();
	// A placement with an engine trigger collider: gameplay data mirrors its box.
	if(InteractionVolumes::IsTarget(result)&&GetGameObject())
		if(const auto* trigger=InteractionTrigger::Find(*GetGameObject()))
		{
			result.interactionBoxCenter=trigger->GetLocalCenter();
			result.interactionBoxHalf=trigger->GetLocalHalfExtents();
		}
	result.triggerActions=ContentAuthoring::Compile(*this);
	if(auto* room=LinkedContent(ownerRoomObject))result.ownerRoom=room->DesignID();
	else if(ownerRoomObject.IsValid())result.ownerRoom="missing:"+ownerRoomObject.ToString();
	if(auto* shutter=LinkedContent(monitoredShutterObject))result.monitoredShutter=shutter->DesignID();
	else if(monitoredShutterObject.IsValid())result.monitoredShutter="missing:"+monitoredShutterObject.ToString();
	for(auto* value:{&result.triggerTarget,&result.triggerCondition,&result.triggerActions,&result.activationCondition,&result.unlockCondition,&result.completionFlag,&result.successSignal,&result.failureSignal})*value=ContentAuthoring::Self(*value,result.designID);
	return result;
}
bool PrototypePlacementComponent::SetActions(std::string value)
{
	if(useStructuredSteps)return false;
	item.triggerActions=std::move(value);return true;
}
std::optional<float> FindMapRule(const World& world,std::string_view key)
{
	for(const auto& object:world.GetGameObjects())if(auto* rules=object->GetComponent<GameRulesComponent>()) {
		auto it=rules->values.find(std::string(key));if(it!=rules->values.end())return it->second;
	}
	return std::nullopt;
}

namespace
{
ComponentSnapshot CaptureComponent(const Component &component)
{
	const auto *type = TypeRegistry<Component>::Get().Find(component);
	ComponentSnapshot result{.typeName = type->name};
	TypeRegistry<Component>::ForEachField(*type, [&](const FieldInfo<Component> &field)
		{
   if (!field.isTransient)
   {
    auto value = field.get(component);
    if (!value) { throw std::runtime_error("Could not capture " + type->name + "." + field.name); }
    result.fields.emplace_back(field.name, std::move(*value));
   } });
	return result;
}

// Convert only authored appearance. Runtime physics, AI and session components
// are attached by the shared game code when the editor starts its Play copy.
void CaptureVisual(GameObject &object, SceneSnapshot &result)
{
	GameObjectSnapshot node{.objectID = object.GetObjectID(), .name = object.GetName()};
	for (auto *child : object.GetChildren())
		if (!child->IsPendingDestroy() && !child->GetComponent<PrototypePlacementComponent>())
		{
			node.childObjectIDs.push_back(child->GetObjectID());
		}
	for (const auto &component : object.GetComponents())
	{
		if(dynamic_cast<const PrototypePlacementComponent*>(component.get())||dynamic_cast<const TriggerActionComponent*>(component.get()))continue;
		const auto *type = TypeRegistry<Component>::Get().Find(*component);
		if (!type || !TypeRegistry<Component>::HasSavedField(*type))
		{
			continue;
		}
		if (type->name == "BoxColliderComponent" || type->name == "RigidBodyComponent" || type->name == "VoxelDollComponent" ||
			type->name == "ProximityLightComponent" || type->name == "PrefabInstanceComponent" || type->name == "PrototypePlacementComponent")
		{
			continue;
		}
		node.components.push_back(CaptureComponent(*component));
	}
	result.objects.push_back(std::move(node));
	for (auto *child : object.GetChildren())
		if (!child->IsPendingDestroy() && !child->GetComponent<PrototypePlacementComponent>())
		{
			CaptureVisual(*child, result);
		}
}

void CopyAppearance(const SceneSnapshot &saved, GameObject &target)
{
	if (saved.objects.empty())
	{
		return;
	}
	target.SetName(saved.objects.front().name);
	std::unordered_map<ObjectID, const GameObjectSnapshot *> nodes;
	for (const auto &node : saved.objects)
	{
		nodes[node.objectID] = &node;
	}
	std::function<void(const GameObjectSnapshot &, GameObject &, bool)> apply;
	apply = [&](const GameObjectSnapshot &source, GameObject &object, bool root)
	{
		for (const auto &data : source.components)
		{
			// Pose of the placement root is already part of the game document. Child
			// poses and mesh/material/light edits come directly from the native map.
			if (root && data.typeName == "TransformComponent")
			{
				continue;
			}
			const auto *type = TypeRegistry<Component>::Get().FindByName(data.typeName);
			if (!type)
			{
				continue;
			}
			Component *destination = nullptr;
			for (const auto &component : object.GetComponents())
				if (TypeRegistry<Component>::Get().Find(*component) == type)
				{
					destination = component.get();
					break;
				}
			if (!destination && type->create)
			{
				destination = object.AddComponent(type->create());
			}
			if (destination)
				for (const auto &[name, value] : data.fields)
					if (const auto *field = TypeRegistry<Component>::FindField(*type, name))
						if (!TypeRegistry<Component>::IsReferenceField(*field) && !field->set(*destination, value))
						{
							throw std::runtime_error("Could not apply authored " + data.typeName + "." + name);
						}
		}
		std::map<std::string, std::size_t> ordinal;
		for (auto id : source.childObjectIDs)
		{
			const auto &child = *nodes.at(id);
			const auto index = ordinal[child.name]++;
			std::size_t found = 0;
			GameObject *matched = nullptr;
			for (auto *destination : object.GetChildren())
				if (destination->GetName() == child.name && found++ == index)
				{
					matched = destination;
					break;
				}
			if (!matched)
			{
				matched = object.GetWorld().CreateGameObject(child.name, {});
				if (!matched || !matched->SetParent(&object))
				{
					throw std::runtime_error("Authored visual child");
				}
			}
			apply(child, *matched, false);
		}
	};
	apply(saved.objects.front(), target, true);
}

void ClearPlaceholderMeshes(GameObject& object)
{
	if(auto* mesh=object.GetComponent<StaticMeshComponent>())mesh->SetStaticMesh(nullptr);
	for(auto* child:object.GetChildren())ClearPlaceholderMeshes(*child);
}

} // namespace

PrototypeMapComponent::PrototypeMapComponent()
{
	primaryTick.canEverTick = true;
	// The session reads final physics positions, as it did when it ran after World::Update.
	primaryTick.tickGroup = TickGroup::PostPhysics;
}
PrototypeMapComponent::~PrototypeMapComponent() = default;

void PrototypeEditorPreviewComponent::BeginPlay()
{
	Component::BeginPlay();
	if(!disableInPlay)return;
	for(const auto& component:GetGameObject()->GetComponents())
	{
		if(auto* light=dynamic_cast<LightComponent*>(component.get()))light->SetEnabled(false);
		// SkyLightComponent는 LightComponent가 아니므로 따로 끈다.
		if(auto* skyLight=dynamic_cast<SkyLightComponent*>(component.get()))skyLight->SetEnabled(false);
	}
}

PrototypeMapComponent *PrototypeMap::Find(World &world)
{
	for (const auto &object : world.GetGameObjects())
	{
		if (object->IsPendingDestroy()) continue;
		if (auto *runner = object->GetComponent<PrototypeMapComponent>()) return runner;
	}
	return nullptr;
}

void PrototypeMapComponent::BeginPlay()
{
	Component::BeginPlay();
	// The engine draws it after the host's UI, also while paused. A second runner
	// in the map is reported by Prepare's runner count.
	guiSubscription = GetGameObject()->GetWorld().SubscribeGui([this] { DrawGui(); });
}

void PrototypeMapComponent::EndPlay()
{
	if (session)
	{
		session->Shutdown();
		session.reset();
	}
	GetGameObject()->GetWorld().UnsubscribeGui(std::exchange(guiSubscription, 0));
	ready = attempted = false;startupError.clear();
	Component::EndPlay();
}

void PrototypeMapComponent::Prepare()
{
	if (attempted || !HasBegunPlay())
	{
		return;
	}
	attempted = true;
	// A real game run (not editor Play): start at the title and never use the
	// editor test state.
	const bool standaloneGame = !GetGameObject()->GetWorld().IsPlayInEditor();
	// A map opened by the session's floor change (World::OpenLevel) continues
	// the run: no title, and options is the designID to arrive at (empty: the
	// map's start). Editor Play and the first map have no request.
	const LevelOpenRequest *openRequest = GetGameObject()->GetWorld().GetOpenRequest();
	// "타이틀로" (BabyDollApplication::OpenAtTitle) opens the map like a fresh launch.
	const bool continueRun = openRequest != nullptr && openRequest->options != BabyDollApplication::OpenAtTitle;
	// In the editor the story scenario supplies the title menu; generic content
	// maps keep their existing editor Play behavior. The game launcher always
	// starts at its own title (standaloneGame).
	startAtTitle = !standaloneGame && rulesVersion == 5;
	std::unique_ptr<BabyDollApplication> candidate;
	try {
	auto &world = GetGameObject()->GetWorld();
	// 규칙 버전 4 이하의 옛 경로(BabyDollV4)는 지웠다. 그런 맵은 실행하지 않고 오류로 알린다.
	if(rulesVersion<5)throw std::runtime_error("지원하지 않는 규칙 버전입니다 (rulesVersion "+std::to_string(rulesVersion)+"). 5 이상으로 설정하세요.");
	int drivers=0;for(const auto& object:world.GetGameObjects())for(const auto& c:object->GetComponents())if(dynamic_cast<PrototypeMapComponent*>(c.get()))++drivers;
	if(drivers!=1)throw std::runtime_error("맵 실행 컴포넌트는 하나만 배치하세요 (PrototypeMapComponent 또는 ContentMapComponent).");
	// Kit prefabs stand a piece on the floor through a plain root (Transform only).
	// Play places pieces by their world pose, so lift them out of such plain
	// parents first, keeping where they are. Parents with a job (a patrol route,
	// another piece) keep their children.
	{
		std::vector<GameObject*> lifted;
		for(const auto& object:world.GetGameObjects())
		{
			GameObject* parent=object->GetParent();
			if(!parent||object->IsPendingDestroy()||!object->GetComponent<PrototypePlacementComponent>())continue;
			bool plain=true;
			for(const auto& c:parent->GetComponents())
				if(!dynamic_cast<TransformComponent*>(c.get())&&!dynamic_cast<PrefabInstanceComponent*>(c.get()))plain=false;
			if(plain)lifted.push_back(object.get());
		}
		for(auto* object:lifted)
		{
			// A prefab's inner piece keeps the prefab's name ("Door · 기능"); the
			// name given in the map is on the instance root. Play shows that one.
			GameObject* parent=object->GetParent();
			if(parent->GetComponent<PrefabInstanceComponent>())object->SetName(parent->GetName());
			const Transform pose=object->GetComponent<TransformComponent>()->GetWorldTransform();
			if(object->SetParent(nullptr))
			{
				object->GetComponent<TransformComponent>()->SetTransform(pose);
				// 실행 중 폴더로 켜고 끄는 코드가 떨어져 나온 조각도 찾도록 부모 폴더를 물려준다.
				if(object->GetFolderPath().empty())object->SetFolderPath(parent->GetFolderPath());
			}
		}
	}
	const auto authoredSnapshot = CaptureWorld(world);
	candidate = std::make_unique<BabyDollApplication>();
	candidate->genericContentMode = rulesVersion >= 6;
	candidate->mapStartChapter = startChapter;
	candidate->mapNextLevel = nextLevel;
	candidate->mapFirstLevel = firstLevel;
	candidate->arrivalPending = continueRun;
	candidate->arrivalID = continueRun ? openRequest->options : std::string{};
	candidate->nativeScene = std::make_unique<ContentSceneState>();
	candidate->contentScene = candidate->nativeScene.get();
	auto &state = *candidate->contentScene;
	if (continueRun) startAtTitle = false;
	state.testing = !(standaloneGame || startAtTitle);
	state.absolutePlacements = true;
	for(const auto& object:world.GetGameObjects())if(auto* rules=object->GetComponent<GameRulesComponent>()) {
		if(!candidate->nativeRuleOverrides.empty())throw std::runtime_error("맵에는 GameRulesComponent를 하나만 배치하세요.");
		candidate->nativeRuleOverrides=rules->values;
	}
	std::set<std::string> sources;
	for (const auto &object : world.GetGameObjects())
		if (auto *placement = object->GetComponent<PrototypePlacementComponent>())
		{
			int count=0;for(const auto& c:object->GetComponents())if(dynamic_cast<PrototypePlacementComponent*>(c.get()))++count;
			if(count!=1)throw std::runtime_error(object->GetName()+": 콘텐츠 기능 컴포넌트는 하나만 부착하세요. 트리거 단계는 자식에 추가하세요.");
			auto item = HidingAuthoring::SnapshotItem(*placement);
			item.id = "map:" + object->GetObjectID().ToString();
			item.name = object->GetName();
			item.transform = object->GetComponent<TransformComponent>()->GetWorldTransform();
			if (!item.source.empty() && !sources.insert(item.source).second)
			{
				item.templateSource = item.source;
				item.source.clear();
			}
			state.placedRoots[item.id] = object->GetObjectID();
			state.document.items.push_back(item);
		}
	// A door linked to its key object gets a key number no other key or door
	// uses, shared with that key. Copies of a door-and-key set never mix up.
	{
		auto itemOf=[&](const GameObject* o)->ContentItem*{
			const auto id="map:"+o->GetObjectID().ToString();
			for(auto& i:state.document.items)if(i.id==id)return &i;
			return nullptr;
		};
		std::set<int> used;
		std::vector<std::pair<ContentItem*,ContentItem*>> links;
		for(const auto& object:world.GetGameObjects())
		{
			const auto* placement=object->GetComponent<PrototypePlacementComponent>();
			if(!placement||object->IsPendingDestroy())continue;
			ContentItem* door=itemOf(object.get());
			const auto* key=placement->requiredKeyObject.IsValid()?placement->LinkedContent(placement->requiredKeyObject):nullptr;
			if(placement->requiredKeyObject.IsValid())
			{
				if(!key||key->item.behavior!=ContentBehavior::Key||door->behavior!=ContentBehavior::Door)
					throw std::runtime_error(object->GetName()+": 여는 열쇠 오브젝트는 같은 맵의 줍는 물건(Pickup)이어야 합니다.");
				links.emplace_back(door,itemOf(key->GetGameObject()));
			}
			else if(door->behavior==ContentBehavior::Door)used.insert(door->requiredKeyID);
		}
		std::set<ContentItem*> linkedKeys;
		for(auto& [door,key]:links)linkedKeys.insert(key);
		for(const auto& i:state.document.items)
			if(i.behavior==ContentBehavior::Key&&!linkedKeys.contains(const_cast<ContentItem*>(&i)))used.insert(i.keyID);
		std::map<ContentItem*,int> numbers;
		int next=1000;
		for(auto& [door,key]:links)
		{
			if(!numbers.contains(key))
			{
				while(used.contains(next))++next;
				used.insert(next);
				numbers[key]=next;
				key->keyID=next;
			}
			door->requiredKeyID=numbers[key];
		}
	}
	std::string error;
	if (!ValidateContentDocument(state.document, error))
	{
		Log::Write(LogLevel::Error, "MapPrototype", error);
		return;
	}
	state.contentRevision = ContentFingerprint(state.document);
	// Story maps: name every ID the 1F/B1F code needs but the map no longer has.
	if (!candidate->genericContentMode)
		if (const auto missing = StoryIDs::Missing(state.document, candidate->MapHasChapter(1), candidate->MapHasChapter(2)); !missing.empty())
		{
			std::string list;
			for (const auto& id : missing) list += (list.empty() ? "" : ", ") + id;
			Log::Write(LogLevel::Warning, "MapPrototype", "스토리 진행에 필요한 designID가 맵에 없습니다 (이름 변경/삭제 확인): " + list);
		}
	// Game actors may arrive grouped under one prefab ("BabyDoll Game"). Game
	// code moves each actor in world space, so in the Play copy every actor is
	// detached to the top level, keeping where it was placed.
	{
		std::vector<GameObject*> nested;
		for (const auto& object : world.GetGameObjects())
			if (object->GetComponent<GameRigComponent>() && object->GetParent() && !object->IsPendingDestroy())
				nested.push_back(object.get());
		for (auto* rig : nested)
		{
			const Transform placed = rig->GetComponent<TransformComponent>()->GetWorldTransform();
			if (rig->SetParent(nullptr)) rig->GetComponent<TransformComponent>()->SetTransform(placed);
		}
	}
	// The stock editor's Play copy is used as it is: placed objects keep their
	// own children, meshes and lights. Game code binds to them (placedRoots).
	candidate->world.Borrow(&world);
	if (!candidate->Initialize())
	{
		candidate->Shutdown();
		startupError="콘텐츠 설정을 확인하세요. 자세한 원인은 에디터 로그에 표시됩니다.";
		Log::Write(LogLevel::Error, "MapPrototype", "Prototype Play initialization failed");
		return;
	}
	candidate->CacheScenarioVisuals();
	if (authoredSnapshot)
	{
		rapidjson::Document json; rapidjson::Value objects;
		if (!WriteGameObjects(authoredSnapshot->objects, AssetManager::Get(), json.GetAllocator(), objects, "native LAN identity")) { candidate->Shutdown(); return; }
		rapidjson::StringBuffer buffer; rapidjson::Writer<rapidjson::StringBuffer> writer(buffer); objects.Accept(writer);
		candidate->nativeNetworkIdentity.assign(buffer.GetString(), buffer.GetSize());
	}
	if (PrototypeMap::onlineLaunch) { candidate->ConfigureOnlineLaunch(*PrototypeMap::onlineLaunch); }
	candidate->soloControls = soloControls;
	candidate->paused = (standaloneGame || startAtTitle) && !continueRun;
	candidate->inspect = false;
	candidate->SetCaptured(false);
	candidate->ApplyConfiguredOnlineLaunch();
	session = std::move(candidate);
	ready = true;
	Log::Write(LogLevel::Info, "MapPrototype", "Native map Play ready (chapter " + std::to_string(startChapter) + (nextLevel.empty() ? "" : ", next " + nextLevel) + ")");
	} catch(const std::exception& error) {
		if(candidate)candidate->Shutdown();startupError=error.what();ready=false;
		Log::Write(LogLevel::Error,"MapPrototype",startupError);
	}
}

void PrototypeMapComponent::Tick(float dt)
{
	// The first Tick runs after every object began play, so Prepare may move,
	// create and destroy objects (World defers destruction to the end of Update).
	if (!attempted) { Prepare(); }
	if (!ready) { return; }
	const InputState& input = GetGameObject()->GetWorld().GetInput();
	// A click in the game view takes the mouse (the editor gives input only to the focused Game panel).
	const auto& events = input.GetFrameEvents();
	const bool clicked = std::any_of(events.begin(), events.end(), [](const KeyEvent& e)
		{ return e.type == KeyEventType::Pressed && e.key == Key::MouseLeft; });
	if (clicked && session->CanCaptureOnClick())
	{
		session->paused = false;
		session->SetCaptured(true);
	}
	session->Update(input, dt);
	session->UpdateScenarioWidgets();
	session->ApplyCameraEffects();
}

void PrototypeMapComponent::DrawGui()
{
	if (!startupError.empty())
	{
		ImGui::Begin("콘텐츠 설정 오류");
		ImGui::TextWrapped("%s", startupError.c_str());
		ImGui::TextWrapped("Play를 멈춘 뒤 대상 연결과 수치를 수정하세요.");
		ImGui::End();
	}
	if (ready) { session->DrawDeveloperGui(); }
}
