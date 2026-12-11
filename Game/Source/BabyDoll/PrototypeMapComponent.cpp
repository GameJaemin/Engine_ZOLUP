#include "PrototypeMapComponent.h"
#include "InteractionTrigger.h"
#include "InteractionVolumes.h"
#include "Component/BoxColliderComponent.h"
#include "GameKeyboardInput.h"
#include "PlayerUi.h"
#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "ContentAuthoring.h"
#include "StoryIDs.h"
#include "GameRig.h"
#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
#include "BabyDollAudio.h"
#include "Component/CameraComponent.h"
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
#include <functional>
#include <cmath>
#include <imgui.h>
#include <map>
#include <set>
#include <stdexcept>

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

void PrototypeMapComponent::BeginPlay()
{
	SceneCapture2DComponent::BeginPlay();
	if (PrototypeMap::active && PrototypeMap::active != this)
	{
		Log::Write(LogLevel::Error, "MapPrototype", "Only one prototype session may play");
		return;
	}
	PrototypeMap::active = this;
}

void PrototypeMapComponent::EndPlay()
{
	keyboard.reset();
	if (session)
	{
		session->OnShutdown();
		session.reset();
	}
	if (PrototypeMap::active == this)
	{
		PrototypeMap::active = nullptr;
	}
	ready = attempted = false;startupError.clear();
 showControls = true; wasCaptured = false; pendingDelta = 0;
	SceneCapture2DComponent::EndPlay();
}

void PrototypeMapComponent::PrepareForEditorPlay()
{
	// The story scenario supplies the title menu; generic content maps and
	// older rule sets keep their existing editor Play behavior.
	startAtTitle = rulesVersion == 5;
	Prepare();
}

void PrototypeMapComponent::Prepare()
{
	if (attempted || !HasBegunPlay() || !PrototypeMap::host)
	{
		return;
	}
	attempted = true;
	std::unique_ptr<BabyDollApplication> candidate;
	try {
	auto &world = GetGameObject()->GetWorld();
	int drivers=0;for(const auto& object:world.GetGameObjects())for(const auto& c:object->GetComponents())if(dynamic_cast<PrototypeMapComponent*>(c.get()))++drivers;
	if(drivers!=1)throw std::runtime_error("맵 실행 컴포넌트는 하나만 배치하세요 (PrototypeMapComponent 또는 ContentMapComponent).");
	// The game view is drawn through the camera on the runner's own object.
	if(!GetGameObject()->GetComponent<CameraComponent>())throw std::runtime_error("맵 실행기(ContentMapComponent)와 같은 오브젝트에 CameraComponent를 붙이세요. 게임 화면을 이 카메라로 그립니다.");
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
			if(object->GetParent()->GetComponent<PrefabInstanceComponent>())object->SetName(object->GetParent()->GetName());
			const Transform pose=object->GetComponent<TransformComponent>()->GetWorldTransform();
			if(object->SetParent(nullptr))object->GetComponent<TransformComponent>()->SetTransform(pose);
		}
	}
	const auto authoredSnapshot = CaptureWorld(world);
	candidate = std::make_unique<BabyDollApplication>();
	candidate->config.v4Rules = rulesVersion >= 4;
	candidate->levelScenarioEnabled = rulesVersion >= 5;
	candidate->genericContentMode = rulesVersion >= 6;
	candidate->mapStartChapter = startChapter;
	candidate->mapNextLevel = nextLevel;
	candidate->mapFirstLevel = firstLevel;
	candidate->mapStandalone = standaloneGame;
	candidate->arrivalPending = continueRun;
	candidate->arrivalID = continueRun ? arrivalID : std::string{};
	candidate->nativeScene = std::make_unique<ContentSceneState>();
	candidate->contentScene = candidate->nativeScene.get();
	auto &state = *candidate->contentScene;
	if (continueRun) startAtTitle = false;
	state.testing = !(standaloneGame || startAtTitle);
	state.absolutePlacements = true;
	state.document.independent = rulesVersion >= 5;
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
	if (!ValidateContentDocument(state.document, error, rulesVersion >= 4))
	{
		Log::Write(LogLevel::Error, "MapPrototype", error);
		return;
	}
	// Story maps: name every ID the 1F/B1F code needs but the map no longer has.
	if (candidate->levelScenarioEnabled && !candidate->genericContentMode)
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
	if (!candidate->OnInitialize(*PrototypeMap::host))
	{
		candidate->OnShutdown();
		startupError="콘텐츠 설정을 확인하세요. 자세한 원인은 에디터 로그에 표시됩니다.";
		Log::Write(LogLevel::Error, "MapPrototype", "Prototype Play initialization failed");
		return;
	}
	if (candidate->levelScenarioEnabled) candidate->CacheScenarioVisuals();
	if (candidate->v4)
	{
		candidate->v4->assistMode = std::clamp(assistMode, 0, 2) + 1;
		candidate->v4->assistDeathCount = std::clamp(assistDeathCount, 1.0f, 100.0f);
		candidate->v4->assistIgnoreCount = std::clamp(assistIgnoreCount, 1.0f, 100.0f);
		candidate->v4->assistWrongSoundScale = std::clamp(assistWrongSoundScale, 0.0f, 1.0f);
		candidate->v4MapViewPause = mapViewPause;
	}
	if (authoredSnapshot)
	{
		rapidjson::Document json; rapidjson::Value objects;
		if (!WriteGameObjects(authoredSnapshot->objects, AssetManager::Get(), json.GetAllocator(), objects, "native LAN identity")) { candidate->OnShutdown(); return; }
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
		if(candidate)candidate->OnShutdown();startupError=error.what();ready=false;
		Log::Write(LogLevel::Error,"MapPrototype",startupError);
	}
}

PrototypeMapComponent::LevelRequest PrototypeMapComponent::TakeRequestedLevel()
{
	if (!ready || !session || session->requestedLevel.empty()) return {};
	return {std::exchange(session->requestedLevel, {}), std::exchange(session->requestedArrival, {})};
}

void PrototypeMapComponent::RouteInput(const InputState &raw, bool physicalKeyboard)
{
	InputState game = raw;
	if (physicalKeyboard && ready && ImGui::GetCurrentContext())
	{
		if (!keyboard) keyboard = std::make_unique<GameKeyboardInput>();
		auto *viewport = ImGui::GetMainViewport();
		if (!keyboard->Attach(viewport->PlatformHandleRaw ? viewport->PlatformHandleRaw : viewport->PlatformHandle))
			throw std::runtime_error("게임 키보드 원시 입력을 등록하지 못했습니다.");
		game = keyboard->Read(raw);
	}
	input = {};
	if (ready && (standaloneGame || focused || session->captured || session->evacuationMapOpen || (session->levelScenario && !session->levelScenario->readID.empty())) && (!ImGui::GetCurrentContext() || !ImGui::GetIO().WantTextInput))
	{
		input = game;
	}
}

void PrototypeMapComponent::Tick(float dt)
{
	if (!ready)
	{
		return;
	}
	if (ImGui::GetCurrentContext())
	{
		lastTickFrame = ImGui::GetFrameCount();
	}
	pendingDelta += dt;
}

void PrototypeMapComponent::Advance()
{
	// Run after World::Update finishes. CCTV/lure/capture effects can create or
	// destroy objects, which must never invalidate World's component Tick loop.
	if (!ready || pendingDelta <= 0)
	{
		return;
	}
	const float dt = std::exchange(pendingDelta, 0.0f);
	session->OnUpdate(input, dt);
	if (auto *camera = GetGameObject()->GetComponent<CameraComponent>())
	{
		// The runner follows the game camera every frame. Under a parent (the
		// BabyDoll Game prefab) that would offset the view, so detach it in Play.
		if (GetGameObject()->GetParent()) { (void)GetGameObject()->SetParent(nullptr); }
		GetGameObject()->GetComponent<TransformComponent>()->SetTransform(session->camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform());
		(void)camera->SetVerticalFovDegrees(session->camera->GetVerticalFovDegrees());
		(void)camera->SetClipDistances(session->camera->GetNearClipDistance(), session->camera->GetFarClipDistance());
		if (const auto request = session->GetRenderRequest())
		{
			(void)camera->SetSaturation(request->saturation);
			const auto &passes = request->postProcessPasses;
			(void)camera->SetPostProcessShaderPath(passes.empty() ? "" : passes.front().shaderPath);
			(void)camera->SetPostProcessParameters(passes.empty() ? std::vector<float>{} : passes.front().parameters);
		}
	}
}

void PrototypeMapComponent::DrawPanel()
{
 if (!ready) { if(!startupError.empty()){ImGui::Begin("콘텐츠 설정 오류");ImGui::TextWrapped("%s",startupError.c_str());ImGui::TextWrapped("Play를 멈춘 뒤 대상 연결과 수치를 수정하세요.");ImGui::End();}return; }
 const bool running = lastTickFrame == ImGui::GetFrameCount();
 if (!running)
 {
  session->audio.StopAll(); session->SetCaptured(false);
  if (session->OnlineActive())
  {
   if (!networkEditorSuspended && session->OnlineGuest() && session->online->started && !session->paused)
   {
    NetWriter request; request.U8(static_cast<std::uint8_t>(OnlineMessage::PauseRequest)); session->online->net.Send(request.bytes);
   }
   networkEditorSuspended = true; session->paused = true; session->OnUpdate({}, 1.0f / 60.0f);
  }
 }
 if (running) { networkEditorSuspended = false; }
 if (wasCaptured && !session->captured && !session->evacuationMapOpen && !(session->levelScenario && !session->levelScenario->readID.empty())) { showControls = true; }
 if (session->captured) { showControls = false; }
 if (!session->paused && session->levelScenario && !session->levelScenario->readID.empty()) showControls=false;
 if (session->levelScenario) showControls=false;
 ImGuiWindowFlags playFlags = 0;
 if (fullscreenPlay) {
  const auto *vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->Pos,ImGuiCond_Always);
  ImGui::SetNextWindowSize(vp->Size,ImGuiCond_Always);
  playFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;
#ifdef IMGUI_HAS_DOCK
  ImGui::SetNextWindowDockID(0,ImGuiCond_Always);
  playFlags |= ImGuiWindowFlags_NoDocking;
#endif
 } else if(resetPlayLayout) {
  const auto *vp=ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->WorkPos.x+30,vp->WorkPos.y+30},ImGuiCond_Always);
  ImGui::SetNextWindowSize({(std::min)(1000.f,vp->WorkSize.x-60),(std::min)(680.f,vp->WorkSize.y-60)},ImGuiCond_Always);
 }
 resetPlayLayout=false;
 const bool visible = ImGui::Begin("Map_Prototype Play",nullptr,playFlags);
 bool gameVisible = false;
 if (visible)
 {
  focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  if (ImGui::Button("Game")) { showControls = false; }
  ImGui::SameLine();
  if (ImGui::Button("Controls / Settings")) { showControls = true; session->paused = true; session->SetCaptured(false); }
  ImGui::SameLine();
  if (ImGui::Button(fullscreenPlay ? "Editor view" : "Fill game view")) {
    fullscreenPlay=!fullscreenPlay;resetPlayLayout=true;
    session->paused=true;session->SetCaptured(false);showControls=true;
  }
  ImGui::SameLine();
  ImGui::TextUnformatted(running ? "Esc: menu | Editor toolbar: Pause / Stop" : "Paused - resume with the editor toolbar");
  if (showControls)
  {
   const float guideWidth=(std::min)(760.f,ImGui::GetContentRegionAvail().x);
   if(fullscreenPlay)ImGui::SetCursorPosX(ImGui::GetCursorPosX()+(ImGui::GetContentRegionAvail().x-guideWidth)*.5f);
   ImGui::BeginChild("Prototype controls", {fullscreenPlay?guideWidth:0.f, 0}, ImGuiChildFlags_Borders);
   ImGui::PushItemWidth((std::max)(80.0f, ImGui::GetContentRegionAvail().x - 180.0f));
   if (session->onlineMode) { session->DrawOnlinePanelContents(); }
   else { session->DrawPanelContents(); }
   if (session->showDebug) { ImGui::SeparatorText("Component diagnostics"); session->DrawDiagnosticsContents(); }
   ImGui::PopItemWidth();
   ImGui::EndChild();
  }
  else
  {
   auto size = ImGui::GetContentRegionAvail();
   size.y = (std::max)(1.0f, (std::min)(size.y, size.x * 9.0f / 16.0f));
   size.x = size.y * 16.0f / 9.0f;
   const auto framebuffer = ImGui::GetIO().DisplayFramebufferScale;
   const Vector2 pixelScale{(std::max)(1.f,framebuffer.x),(std::max)(1.f,framebuffer.y)};
   if (session->playerUi && session->playerUi->resolution > 0)
   {
    const auto resolution=PlayerUi::Resolutions[session->playerUi->resolution];
    const float fit=(std::min)({1.f,size.x*pixelScale.x/resolution[0],size.y*pixelScale.y/resolution[1]});
    size={resolution[0]*fit/pixelScale.x,resolution[1]*fit/pixelScale.y};
   }
   // Rasterize text and icons at their displayed pixel size, rather than
   // stretching the map's saved 1280x720 capture across the Game view.
   size.x = std::floor(size.x*pixelScale.x)/pixelScale.x;
   size.y = std::floor(size.y*pixelScale.y)/pixelScale.y;
   if (size.x >= 320 && size.y >= 180)
   {
    const float pixelsX=size.x*pixelScale.x,pixelsY=size.y*pixelScale.y;
    const float limit=(std::min)(1.f,float(MaxResolution)/(std::max)(pixelsX,pixelsY));
    const auto width=static_cast<std::uint32_t>((std::max)(1.f,std::round(pixelsX*limit)));
    const auto height=static_cast<std::uint32_t>((std::max)(1.f,std::round(pixelsY*limit)));
    if ((GetWidth()!=width && !SetWidth(width)) || (GetHeight()!=height && !SetHeight(height)))
     throw std::runtime_error("게임 화면의 표시 해상도를 적용하지 못했습니다.");
   }
   if (size.x < 320 || size.y < 180)
   {
    ImGui::TextWrapped("Enlarge the Game view to at least 320 x 180. Controls remain available in Controls / Settings.");
    session->SetCaptured(false);
   }
   else if (const auto texture = GetRenderTarget().FindTextureID())
   {
    const auto available = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPos({ImGui::GetCursorPosX()+(available.x-size.x)*.5f,ImGui::GetCursorPosY()+(available.y-size.y)*.5f});
    const auto cursor=ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({std::round(cursor.x*pixelScale.x)/pixelScale.x,std::round(cursor.y*pixelScale.y)/pixelScale.y});
    const auto origin = ImGui::GetCursorScreenPos();
    session->nativeUiRect = {origin.x, origin.y, size.x, size.y};
    ImGui::Image(static_cast<ImTextureID>(texture), size);
    gameVisible = true;
    if (running && ImGui::IsItemClicked(ImGuiMouseButton_Left) &&
        !(session->levelScenario && (session->StartScreenOpen() || session->scenarioEscMenu)) &&
        !(session->levelScenario && !session->levelScenario->readID.empty()) && !session->evacuationMapOpen)
    {
     session->paused = false;
     session->SetCaptured(true);
    }
   }
  }
 }
 else { focused = false; session->SetCaptured(false); }
 ImGui::End();
 if (running && gameVisible)
 {
  const ImGuiStyle style = ImGui::GetStyle();
  auto* draw = ImGui::GetForegroundDrawList();
  const auto& r = session->nativeUiRect;
  draw->PushClipRect({r[0], r[1]}, {r[0] + r[2], r[1] + r[3]}, true);
  session->OnGui();
  draw->PopClipRect();
  ImGui::GetStyle() = style;
 }
 wasCaptured = session->captured;
}
