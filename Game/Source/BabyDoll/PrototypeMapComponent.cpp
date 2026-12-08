#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "ContentAuthoring.h"
#include "ContentFieldViews.h"
#include "PrototypeMapComponent.h"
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
	const auto *type = ComponentTypeRegistry::Get().Find(component);
	ComponentSnapshot result{.typeName = type->name};
	ComponentTypeRegistry::ForEachField(*type, [&](const ComponentFieldInfo &field)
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
		const auto *type = ComponentTypeRegistry::Get().Find(*component);
		if (!type || !ComponentTypeRegistry::HasSavedField(*type))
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
			const auto *type = ComponentTypeRegistry::Get().FindByName(data.typeName);
			if (!type)
			{
				continue;
			}
			Component *destination = nullptr;
			for (const auto &component : object.GetComponents())
				if (ComponentTypeRegistry::Get().Find(*component) == type)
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
					if (const auto *field = ComponentTypeRegistry::FindField(*type, name))
						if (!ComponentTypeRegistry::IsReferenceField(*field) && !field->set(*destination, value))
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
	candidate->nativeScene = std::make_unique<ContentSceneState>();
	candidate->contentScene = candidate->nativeScene.get();
	auto &state = *candidate->contentScene;
	state.testing = true;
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
		if (const auto missing = StoryIDs::Missing(state.document); !missing.empty())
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
	candidate->paused = false;
	candidate->inspect = false;
	candidate->SetCaptured(false);
	candidate->ApplyConfiguredOnlineLaunch();
	session = std::move(candidate);
	ready = true;
	Log::Write(LogLevel::Info, "MapPrototype", "Native Map_Prototype Play ready");
	} catch(const std::exception& error) {
		if(candidate)candidate->OnShutdown();startupError=error.what();ready=false;
		Log::Write(LogLevel::Error,"MapPrototype",startupError);
	}
}

void PrototypeMapComponent::RouteInput(const InputState &raw)
{
	input = {};
	if (ready && (focused || session->captured || session->evacuationMapOpen || (session->levelScenario && !session->levelScenario->readID.empty())) && (!ImGui::GetCurrentContext() || !ImGui::GetIO().WantTextInput))
	{
		input = raw;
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
		(void)camera->SetClipDistances(5, 10000);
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
   if (size.x < 320 || size.y < 180)
   {
    ImGui::TextWrapped("Enlarge the Game view to at least 320 x 180. Controls remain available in Controls / Settings.");
    session->SetCaptured(false);
   }
   else if (const auto texture = GetRenderTarget().FindTextureID())
   {
    const auto available = ImGui::GetContentRegionAvail();
    ImGui::SetCursorPos({ImGui::GetCursorPosX()+(available.x-size.x)*.5f,ImGui::GetCursorPosY()+(available.y-size.y)*.5f});
    const auto origin = ImGui::GetCursorScreenPos();
    session->nativeUiRect = {origin.x, origin.y, size.x, size.y};
    ImGui::Image(static_cast<ImTextureID>(texture), size);
    gameVisible = true;
    if (running && ImGui::IsItemClicked(ImGuiMouseButton_Left) &&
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

bool RegisterPrototypeMapComponents(ComponentTypeRegistry &registry)
{
	if(!registry.Register<PrototypeEditorPreviewComponent,Component>("PrototypeEditorPreviewComponent",{.description="Graybox authoring lights; disable only in the Play World"}) ||
		!registry.AddField<PrototypeEditorPreviewComponent>("disableInPlay",[](const PrototypeEditorPreviewComponent& c){return c.disableInPlay;},[](PrototypeEditorPreviewComponent& c,bool value){c.disableInPlay=value;}))return false;
	using C = PrototypePlacementComponent;
	// The saved fields live on an internal base. Older maps load as the full
	// "PrototypePlacementComponent" view; content components show their own.
	if (!registry.Register<C, Component>("ContentPlacementData", {.isInternal = true, .description = "Saved data of every content component"}) ||
		!registry.Register<LegacyPlacementComponent, C>("PrototypePlacementComponent", {.description = "BabyDoll prototype gameplay placement (all fields); edit pose with Transform"}) ||
		!ContentAuthoring::RegisterViews(registry) ||
		!registry.Register<PrototypeMapComponent, SceneCapture2DComponent>("PrototypeMapComponent"))
	{
		return false;
	}
	bool ok = TriggerAuthoring::Register(registry) && HidingAuthoring::Register(registry);
	ok = registry.AddField<PrototypeMapComponent>("rulesVersion", &PrototypeMapComponent::GetRulesVersion, &PrototypeMapComponent::SetRulesVersion) && ok;
	ok = registry.AddField<PrototypeMapComponent>("soloControls", &PrototypeMapComponent::GetSoloControls, &PrototypeMapComponent::SetSoloControls) && ok;
ok = registry.AddField<PrototypeMapComponent>("assistMode", [](const PrototypeMapComponent& c) { return c.assistMode; }, [](PrototypeMapComponent& c, int value) { if (value < 0 || value > 2) { return false; } c.assistMode = value; return true; }, {.enumNames = {"A - Ignore mistakes", "B - Interaction sounds only", "C - Reduce mistake radius"}}) && ok;
	ok = registry.AddField<PrototypeMapComponent>("assistDeathCount", [](const PrototypeMapComponent& c) { return c.assistDeathCount; }, [](PrototypeMapComponent& c, float value) { c.assistDeathCount = value; }) && ok;
	ok = registry.AddField<PrototypeMapComponent>("assistIgnoreCount", [](const PrototypeMapComponent& c) { return c.assistIgnoreCount; }, [](PrototypeMapComponent& c, float value) { c.assistIgnoreCount = value; }) && ok;
	ok = registry.AddField<PrototypeMapComponent>("assistWrongSoundScale", [](const PrototypeMapComponent& c) { return c.assistWrongSoundScale; }, [](PrototypeMapComponent& c, float value) { c.assistWrongSoundScale = value; }) && ok;
	ok = registry.AddField<PrototypeMapComponent>("mapViewPause", [](const PrototypeMapComponent& c) { return c.mapViewPause; }, [](PrototypeMapComponent& c, bool value) { c.mapViewPause = value; }) && ok;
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
	ok=ContentFieldViews::Expose(registry, "inventoryIcon",[](const C& c){return c.item.inventoryIcon;},[](C& c,std::string v){c.item.inventoryIcon=std::move(v);},{.displayName="인벤토리 / 들고 있을 때 이미지 (png, 예: Game/Content/BabyDoll/UI/Key.png)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "designID",[](const C& c){return c.item.designID;},[](C& c,std::string id){c.item.designID=id;if(c.GetGameObject())c.identityOwner=c.GetGameObject()->GetObjectID().ToString();},{.displayName="식별 ID (비우면 자동 / 복제 시 새 ID)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "identityOwner",[](const C& c){return c.identityOwner.empty()&&c.GetGameObject()?c.GetGameObject()->GetObjectID().ToString():c.identityOwner;},[](C& c,std::string id){c.identityOwner=id;},{.visibility=ComponentFieldVisibility::Hidden})&&ok;
	FIELD(role); FIELD(triggerEvent); FIELD(triggerTarget);
	const std::vector<std::string> eventCodes={"","enter","start","interact","pickup","hide","exit","open","close","signal","readClose"};
	ok=ContentFieldViews::Expose(registry, "eventType",[eventCodes](const C& c){auto it=std::find(eventCodes.begin(),eventCodes.end(),c.item.triggerEvent);return it==eventCodes.end()?int(eventCodes.size()):int(it-eventCodes.begin());},[eventCodes](C& c,int v){if(v<0||v>int(eventCodes.size()))return false;if(v==int(eventCodes.size()))return true;c.item.triggerEvent=eventCodes[v];if(v>2&&c.item.triggerTarget.empty())c.item.triggerTarget="$self";return true;},{.displayName="트리거 / 발동 이벤트",.enumNames={"이벤트 없음","영역 진입","시작","상호작용","습득","은신 진입","은신 탈출","문 열기","문 닫기","신호 수신","읽기 종료","직접 입력 코드"}},true)&&ok;
	FIELD(triggerCondition); FIELD(triggerOnce);
	ok=ContentFieldViews::Expose(registry, "triggerActions",[](const C& c){return ContentAuthoring::Compile(c);},[](C& c,std::string s){return c.SetActions(std::move(s));},{.displayName="직접 실행 코드 (구조화 단계 사용 시 읽기 전용)"})&&ok;
	ok=ContentFieldViews::Expose(registry, "useStructuredSteps",[](const C& c){return c.useStructuredSteps;},[](C& c,bool v){c.useStructuredSteps=v;},{.displayName="자식 컴포넌트의 순차 실행 단계 사용"})&&ok;
	ok=ContentFieldViews::Expose(registry, "addActionStep",[](const C&){return false;},ContentAuthoring::AddStep,{.displayName="실행 단계 하나 추가"},true)&&ok;
	ok=ContentFieldViews::Expose(registry, "resolvedID",[](const C& c){return c.Export().designID;},[](C&,std::string){},{.displayName="실제 참조 ID (비우면 자동 생성)",.visibility=ComponentFieldVisibility::ReadOnly},true)&&ok;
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
