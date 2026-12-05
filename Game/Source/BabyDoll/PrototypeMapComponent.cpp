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
#include "Renderer/Material.h"
#include "Scene/LevelFile.h"
#include "Scene/SceneSnapshot.h"
#include "Scene/SnapshotJson.h"
#include <rapidjson/writer.h>
#include <rapidjson/stringbuffer.h>
#include "World.h"
#include <fstream>
#include <functional>
#include <imgui.h>
#include <map>
#include <set>
#include <sstream>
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

void PersistMaterials(World &world)
{
	std::map<std::string, std::shared_ptr<const Material>> converted;
	int ordinal = 0;
	for (const auto &object : world.GetGameObjects())
		if (auto *mesh = object->GetComponent<StaticMeshComponent>())
			if (const auto material = mesh->GetActiveMaterial(); material && material->GetPath().empty())
			{
				const auto &params = material->parameters;
				std::ostringstream key;
				key << params.baseColor.x << "," << params.baseColor.y << "," << params.baseColor.z << "," << params.roughness << "," << params.metallic;
				auto &persistent = converted[key.str()];
				if (!persistent)
				{
					const std::string path = "Game/Content/BabyDoll/Materials/Map_Prototype/Surface_" + std::to_string(ordinal++) + ".material.json";
					std::filesystem::path absolute;
					if (!Paths::GetAbsolutePath(path, absolute))
					{
						throw std::runtime_error("Material path");
					}
					std::filesystem::create_directories(absolute.parent_path());
					const auto &p = material->parameters;
					std::ofstream out(absolute);
					out << "{\n  \"baseColor\": [" << p.baseColor.x << ", " << p.baseColor.y << ", " << p.baseColor.z
						<< "],\n  \"roughness\": " << p.roughness << ",\n  \"metallic\": " << p.metallic << "\n}\n";
					out.close();
					persistent = AssetManager::Get().LoadMaterial(path);
					if (!persistent)
					{
						throw std::runtime_error("Material export: " + path);
					}
				}
				if (!mesh->SetMaterial(persistent))
				{
					throw std::runtime_error("Material assignment");
				}
			}
}
} // namespace

PrototypeMapComponent::PrototypeMapComponent() = default;
PrototypeMapComponent::~PrototypeMapComponent() = default;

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
	candidate->nativeMap = true;
	candidate->config.v4Rules = rulesVersion >= 4;
	candidate->nativeScene = std::make_unique<ContentSceneState>();
	candidate->contentScene = candidate->nativeScene.get();
	auto &state = *candidate->contentScene;
	state.testing = true;
	state.absolutePlacements = true;
	state.saved = "native-map";
	state.path = "Map_Prototype.level.json";
	std::vector<ObjectID> authored;
	std::map<std::string, SceneSnapshot> appearance;
	std::set<std::string> sources;
	for (const auto &object : world.GetGameObjects())
		if (auto *placement = object->GetComponent<PrototypePlacementComponent>())
		{
			auto item = placement->item;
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
				CopyAppearance(visual, *object);
				if (rulesVersion >= 4 && std::none_of(visual.objects.front().components.begin(), visual.objects.front().components.end(), [](const auto& row) { return row.typeName == "StaticMeshComponent"; }))
				{
					if (auto* mesh = object->GetComponent<StaticMeshComponent>()) { mesh->SetStaticMesh(nullptr); }
				}
			}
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
	if (ready && (focused || session->captured || session->evacuationMapOpen) && (!ImGui::GetCurrentContext() || !ImGui::GetIO().WantTextInput))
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
 if (wasCaptured && !session->captured && !session->evacuationMapOpen) { showControls = true; }
 if (session->captured) { showControls = false; }
 ImGui::SetNextWindowSize({1000, 680}, ImGuiCond_FirstUseEver);
 const bool visible = ImGui::Begin("Map_Prototype Play");
 bool gameVisible = false;
 if (visible)
 {
  focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  if (ImGui::Button("Game")) { showControls = false; }
  ImGui::SameLine();
  if (ImGui::Button("Controls / Settings")) { showControls = true; session->paused = true; session->SetCaptured(false); }
  ImGui::SameLine();
  ImGui::TextUnformatted(running ? "Esc: menu | Editor toolbar: Pause / Stop" : "Paused - resume with the editor toolbar");
  if (showControls)
  {
   ImGui::BeginChild("Prototype controls", {0, 0}, ImGuiChildFlags_Borders);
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
    const auto origin = ImGui::GetCursorScreenPos();
    session->nativeUiRect = {origin.x, origin.y, size.x, size.y};
    ImGui::Image(static_cast<ImTextureID>(texture), size);
    gameVisible = true;
    if (running && ImGui::IsItemClicked(ImGuiMouseButton_Left))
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
	using C = PrototypePlacementComponent;
	if (!registry.Register<C, Component>("PrototypePlacementComponent", {.description = "BabyDoll prototype gameplay placement; edit pose with Transform"}) ||
		!registry.Register<PrototypeMapComponent, SceneCapture2DComponent>("PrototypeMapComponent"))
	{
		return false;
	}
	bool ok = registry.AddField<PrototypeMapComponent>("rulesVersion", &PrototypeMapComponent::GetRulesVersion, &PrototypeMapComponent::SetRulesVersion);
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
	FIELD(entryPoint);
	FIELD(hidePoint);
	FIELD(exitPoint);
	FIELD(openOffset);
	FIELD(interactionRadius);
	FIELD(openSeconds);
	FIELD(openYaw);
	FIELD(keyID);
	FIELD(requiredKeyID);
	FIELD(hidingUses);
	FIELD(passageKind);
	FIELD(initiallyLocked);
	FIELD(breakable);
	FIELD(color);
	FIELD(halfExtents);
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
	FIELD(looping);
	FIELD(proximity);
#undef FIELD
	ok = registry.AddField<C>("kind", [](const C &c)
			 { return static_cast<int>(c.item.kind); }, [](C &c, int value)
			 { if (value < 0 || value > 13) return false; c.item.kind = static_cast<ContentKind>(value); return true; }, {.enumNames = {"Existing", "Box", "Model", "Point light", "Spot light", "Player start", "Monster start", "Patrol", "Checkpoint", "Sound", "Obstacle", "Ground", "Traversal", "Exit"}}) &&
		ok;
	ok = registry.AddField<C>("behavior", [](const C &c)
			 { return static_cast<int>(c.item.behavior); }, [](C &c, int value)
			 { if (value < 0 || value > 9) return false; c.item.behavior = static_cast<ContentBehavior>(value); return true; }, {.enumNames = {"None", "Hiding", "Key", "Door", "Passage", "Evacuation map", "Glass tile", "Breakable pot", "Cymbal toy", "Lure"}}) &&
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

bool PrototypeMapTools::Export(Engine &engine)
{
	BabyDollApplication app;
	app.exportingMap = true;
	if (!app.OnInitialize(engine))
	{
		app.OnShutdown();
		return false;
	}
	PersistMaterials(*app.world);
	SceneSnapshot snapshot;
	std::unordered_set<ObjectID> included;
	std::map<std::string, std::size_t> sourceNodes;
	std::map<std::string, Transform> sourceTransforms;
	for (const auto &item : app.contentScene->document.items)
	{
		GameObject *object = nullptr;
		if (const auto found = app.contentScene->runtimeRoots.find(item.id); found != app.contentScene->runtimeRoots.end())
		{
			object = app.world->FindGameObject(found->second);
		}
		if (!object)
		{
			object = app.world->CreateGameObject(item.name, item.transform);
			if (!object)
			{
				app.OnShutdown();
				return false;
			}
			if (item.kind == ContentKind::PlayerStart)
			{
				(void)app.playerVisual->SetParent(object);
			}
			if (item.kind == ContentKind::MonsterStart)
			{
				(void)app.stitchVisualObject->SetParent(object);
			}
		}
		if (!included.insert(object->GetObjectID()).second)
		{
			continue;
		}
		const auto first = snapshot.objects.size();
		if (!item.source.empty())
		{
			sourceNodes[item.source] = first;
			sourceTransforms[item.source] = ContentWorldTransform(*app.contentScene, item);
		}
		CaptureVisual(*object, snapshot);
		for (auto& component : snapshot.objects[first].components)
		{
			if (component.typeName != "TransformComponent") { continue; }
			const auto pose = ContentWorldTransform(*app.contentScene, item);
			for (auto& [name, value] : component.fields)
			{
				if (name == "position") { value = pose.position; }
				if (name == "rotationQuaternion") { value = pose.rotation; }
				if (name == "scale") { value = pose.scale; }
			}
		}
		PrototypePlacementComponent placement;
		placement.item = item;
		snapshot.objects[first].components.push_back(CaptureComponent(placement));
		const int kind = static_cast<int>(item.kind);
		auto &folder = snapshot.objects[first].folderPath;
		if (item.name.find("ceiling") != std::string::npos || item.name == "Upper floor around ladder opening" || (item.name == "Research room shell" && item.transform.scale.y < 1))
		{
			folder = "00 Environment/Roofs and upper slabs";
		}
		else if (kind == 5 || kind == 6)
		{
			folder = "02 Characters";
		}
		else if (kind == 7)
		{
			folder = "03 Patrol";
		}
		else if (kind >= 8)
		{
			folder = "04 Gameplay";
		}
		else if (kind == 3 || kind == 4)
		{
			folder = "01 Lighting";
		}
		else
		{
			folder = "00 Environment";
		}
	}
	// Native parent links keep traversal visuals and ground slabs attached to their
	// editable gameplay marker. World-space placement is preserved on conversion.
	for (const auto &[source, index] : sourceNodes)
	{
		const auto binding = app.contentScene->bases.find(source);
		if (binding == app.contentScene->bases.end())
		{
			continue;
		}
		const auto parent = sourceNodes.find(binding->second.driverSource);
		if (parent == sourceNodes.end())
		{
			continue;
		}
		Matrix4x4 inverse;
		if (!sourceTransforms.at(parent->first).ToMatrix().GetAffineInverse(inverse))
		{
			continue;
		}
		const auto local = Transform::CreateFromMatrix(sourceTransforms.at(source).ToMatrix() * inverse);
		auto &child = snapshot.objects[index];
		snapshot.objects[parent->second].childObjectIDs.push_back(child.objectID);
		child.folderPath.clear();
		for (auto &component : child.components)
			if (component.typeName == "TransformComponent")
				for (auto &[name, value] : component.fields)
				{
					if (name == "position")
					{
						value = local.position;
					}
					if (name == "rotationQuaternion")
					{
						value = local.rotation;
					}
					if (name == "scale")
					{
						value = local.scale;
					}
				}
	}
	Transform pose;
	pose.position = {-2900, 4100, -3200};
	pose.rotation = Quaternion::CreateFromEulerAngles({46, 42, 0});
	auto *controller = app.world->CreateGameObject(std::string("Map_Prototype session"), pose);
	auto camera = std::make_unique<CameraComponent>();
	(void)camera->SetClipDistances(5, 30000);
	controller->AddComponent(std::move(camera));
	auto session = std::make_unique<PrototypeMapComponent>();
	(void)session->SetWidth(1280);
	(void)session->SetHeight(720);
	controller->AddComponent(std::move(session));
	const auto first = snapshot.objects.size();
	CaptureVisual(*controller, snapshot);
	snapshot.objects[first].folderPath = "05 Session";
	snapshot.activeCameraObjectID = controller->GetObjectID();
	std::filesystem::path path;
	const bool saved = Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", path) && SaveLevelFile(path, snapshot, AssetManager::Get());
	app.OnShutdown();
	return saved;
}
