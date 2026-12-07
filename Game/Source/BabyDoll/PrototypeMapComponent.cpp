#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "PrototypeMapComponent.h"
#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
#include "BabyDollAudio.h"
#include "Component/CameraComponent.h"
#include "Component/LightComponent.h"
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

PrototypeMapComponent::PrototypeMapComponent() = default;
PrototypeMapComponent::~PrototypeMapComponent() = default;

void PrototypeEditorPreviewComponent::BeginPlay()
{
	Component::BeginPlay();
	if(!disableInPlay)return;
	for(const auto& component:GetGameObject()->GetComponents())
		if(auto* light=dynamic_cast<LightComponent*>(component.get()))light->SetEnabled(false);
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
	ready = attempted = false;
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
	auto &world = GetGameObject()->GetWorld();
	const auto authoredSnapshot = CaptureWorld(world);
	auto candidate = std::make_unique<BabyDollApplication>();
	candidate->config.v4Rules = rulesVersion >= 4;
	candidate->levelScenarioEnabled = rulesVersion >= 5;
	candidate->nativeScene = std::make_unique<ContentSceneState>();
	candidate->contentScene = candidate->nativeScene.get();
	auto &state = *candidate->contentScene;
	state.testing = true;
	state.absolutePlacements = true;
	state.document.independent = rulesVersion >= 5;
	std::vector<ObjectID> authored;
	std::map<std::string, SceneSnapshot> appearance;
	std::set<std::string> sources;
	for (const auto &object : world.GetGameObjects())
		if (auto *placement = object->GetComponent<PrototypePlacementComponent>())
		{
			auto item = HidingAuthoring::SnapshotItem(*placement);
			item.id = "map:" + object->GetObjectID().ToString();
			item.name = object->GetName();
			item.transform = object->GetComponent<TransformComponent>()->GetWorldTransform();
			if (!item.source.empty() && !sources.insert(item.source).second)
			{
				item.templateSource = item.source;
				item.source.clear();
			}
			state.document.items.push_back(item);
			CaptureVisual(*object, appearance[item.id]);
			authored.push_back(object->GetObjectID());
		}
	std::string error;
	if (!ValidateContentDocument(state.document, error, rulesVersion >= 4))
	{
		Log::Write(LogLevel::Error, "MapPrototype", error);
		return;
	}
	// Work on the stock editor's disposable Play copy. Its edit World and saved
	// map remain untouched; there is no second hidden game World or legacy editor.
	for (auto id : authored)
	{
		if (auto *object = world.FindGameObject(id))
		{
			world.DestroyGameObject(object);
		}
	}
	world.DestroyPendingGameObjects();
	candidate->world.Borrow(&world);
	if (!candidate->OnInitialize(*PrototypeMap::host))
	{
		candidate->OnShutdown();
		Log::Write(LogLevel::Error, "MapPrototype", "Prototype Play initialization failed");
		return;
	}
	for (const auto &[id, visual] : appearance)
		if (const auto found = state.runtimeRoots.find(id); found != state.runtimeRoots.end())
			if (auto *object = world.FindGameObject(found->second))
			{
				const auto data=std::find_if(state.document.items.begin(),state.document.items.end(),[&](const auto&item){return item.id==id;});
				if(data==state.document.items.end()||data->visualAsset.empty())
				{
					if(candidate->levelScenarioEnabled&&data!=state.document.items.end()&&(data->kind==ContentKind::Box||data->kind==ContentKind::Ground||data->kind==ContentKind::Model||data->kind==ContentKind::Obstacle))ClearPlaceholderMeshes(*object);
					CopyAppearance(visual, *object);
				}
				// Replacement art is already instantiated by ContentVisual; do not re-add placeholder children.

				if (rulesVersion >= 4 && std::none_of(visual.objects.front().components.begin(), visual.objects.front().components.end(), [](const auto& row) { return row.typeName == "StaticMeshComponent"; }))
				{
					if (auto* mesh = object->GetComponent<StaticMeshComponent>()) { mesh->SetStaticMesh(nullptr); }
				}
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
 if (!ready) { return; }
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
	if (!registry.Register<C, Component>("PrototypePlacementComponent", {.description = "BabyDoll prototype gameplay placement; edit pose with Transform"}) ||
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
#define FIELD(name) ok = registry.AddField<C>(#name, [](const C &c) { return c.item.name; }, [](C &c, decltype(ContentItem::name) value) { c.item.name = value; }) && ok
	FIELD(source);
	FIELD(templateSource);
	FIELD(asset);
	FIELD(visualAsset);
	FIELD(doorOpenWav);
	FIELD(doorCloseWav);
	FIELD(visualTransform);
	FIELD(collisionOffset);
	for(int k=0;k<3;++k)ok=registry.AddField<C>(k==0?"entryPoint":k==1?"hidePoint":"exitPoint",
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
	FIELD(passageKind);
	FIELD(initiallyLocked);
	FIELD(breakable);
	FIELD(color);
 ok = registry.AddField<C>("halfExtents",[](const C&c){return c.item.halfExtents;},[](C&c,Vector3 v){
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
	FIELD(designID); FIELD(role); FIELD(triggerEvent); FIELD(triggerTarget);
	FIELD(triggerCondition); FIELD(triggerActions); FIELD(triggerOnce);
	FIELD(mechanismSeconds); FIELD(mechanismRadius);
	FIELD(looping);
	FIELD(proximity);
#undef FIELD
	ok = registry.AddField<C>("kind", [](const C &c)
			 { return static_cast<int>(c.item.kind); }, [](C &c, int value)
			 { if (value < 0 || value > 13) return false; c.item.kind = static_cast<ContentKind>(value); return true; }, {.enumNames = {"Existing", "Box", "Model", "Point light", "Spot light", "Player start", "Monster start", "Patrol", "Checkpoint", "Sound", "Obstacle", "Ground", "Traversal", "Exit"}}) &&
		ok;
	ok = registry.AddField<C>("behavior", [](const C &c)
			 { return static_cast<int>(c.item.behavior); }, [](C &c, int value)
			 { if (value < 0 || value > 10) return false; c.item.behavior = static_cast<ContentBehavior>(value); return true; }, {.enumNames = {"None", "Hiding", "Key", "Door", "Passage", "Evacuation map", "Glass tile", "Breakable pot", "Cymbal toy", "Lure", "Mechanism"}}) &&
		ok;
	ok = registry.AddField<C>("soundRadius", [](const C &c)
			 { return c.item.sound.hearingRadius.value_or(-1.0f); }, [](C &c, float v)
			 { c.item.sound.hearingRadius = v < 0 ? std::nullopt : std::optional<float>{v}; }) &&
		ok;
	ok = registry.AddField<C>("soundWav", [](const C &c)
			 { return c.item.sound.wav; }, [](C &c, std::string v)
			 { c.item.sound.wav = std::move(v); }) &&
		ok;
	ok = registry.AddField<C>("soundVolume", [](const C &c)
			 { return c.item.sound.volume; }, [](C &c, float v)
			 { c.item.sound.volume = v; }) &&
		ok;
	return ok;
}
