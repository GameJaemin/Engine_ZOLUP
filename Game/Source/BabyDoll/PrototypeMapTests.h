#pragma once
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
#include "CheckpointIO.h"
#include "CheckpointWriter.h"
#include "AssetManager.h"
#include "Component/CameraComponent.h"
#include "Component/PointLightComponent.h"
#include "Prefab/Prefab.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "EditorSelection.h"
#include "EditorWorldSession.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "OrbitCameraComponent.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "EditorViewport.h"
#include "EditorVisibility.h"
#include "ProximityLightComponent.h"
#include "SoundAuthoring.h"
#include "RearCameraComponent.h"
#include "Scene/LevelLoader.h"
#include "Scene/SceneSnapshot.h"
#include "Viewport.h"
#include "WorldContext.h"
#include <cstdio>
#include <fstream>
#include <stdexcept>

// Integration checks use the stock editor's actual clone/Pause/Stop operations.
struct PrototypeMapTests final : IApplication
{
	PrototypeMapTests() = default;
	explicit PrototypeMapTests(const BabyDollOnlineLaunch& value, bool scenario = false) : networkLaunch(value), networkMode(true), levelScenarioMode(scenario) {}
	bool UsesGui() const noexcept override { return true; }
	static StaticMeshComponent *FirstMesh(GameObject &object)
	{
		if (auto *mesh = object.GetComponent<StaticMeshComponent>())
		{
			return mesh;
		}
		for (auto *child : object.GetChildren())
		{
			if (auto *mesh = FirstMesh(*child))
			{
				return mesh;
			}
		}
		return nullptr;
	}
	static void Check(bool value, const char *message)
	{
		std::printf("[%s] %s\n", value ? "PASS" : "FAIL", message);
		std::fflush(stdout);
		if (!value)
		{
			throw std::runtime_error(message);
		}
	}
	// Editor sound display: icon + rings on Map_Prototype and the sound kits,
	// built in an edit World; saving and reloading keeps the map valid.
	static void CheckSoundDisplay()
	{
		std::filesystem::path mapPath, savedPath;
		Check(Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", mapPath)
			&& Paths::GetAbsolutePath("Intermediate/SoundDisplayTest.level.json", savedPath), "sound display paths");
		World edit;
		Check(LoadLevel(mapPath, edit).has_value(), "Map_Prototype loads in an edit World");
		const auto ambientPrefab = AssetManager::Get().LoadPrefab("Game/Content/Prefabs/Kit/Ambient Sound.prefab.json");
		const auto breakablePrefab = AssetManager::Get().LoadPrefab("Game/Content/Prefabs/Kit/Breakable.prefab.json");
		Check(ambientPrefab && breakablePrefab, "sound kits load");
		GameObject* ambient = InstantiatePrefab(edit, *ambientPrefab, {});
		GameObject* breakable = InstantiatePrefab(edit, *breakablePrefab, {});
		Check(ambient && breakable, "sound kits placed");
		SoundAuthoring::RefreshAll();
		auto rowObject = [&](const char* sfx) -> GameObject*
		{
			for (const auto& o : edit.GetGameObjects())
				if (const auto* row = o->GetComponent<ObjectSoundEventComponent>(); row && row->sfxID == sfx) { return o.get(); }
			return nullptr;
		};
		GameObject* radio = rowObject("radio_static");
		Check(radio && radio->GetComponent<SoundIconMarkerComponent>(), "radio sound row gets the editor speaker icon");
		const auto* radioBlue = radio ? radio->GetComponent<SoundAudibleRingComponent>() : nullptr;
		Check(radioBlue && radioBlue->GetStaticMesh() && std::abs(radioBlue->shownRadius - 2200.0f) < 1.0f, "radio shows its 22 m audible ring");
		const auto* radioRed = radio ? radio->GetComponent<SoundHearingRingComponent>() : nullptr;
		Check(!radioRed || !radioRed->GetStaticMesh(), "radio (Stitch: Ignore) has no hearing ring");
		GameObject* pot = rowObject("pot_break");
		const SoundHearingRingComponent* potRed = pot ? pot->GetComponent<SoundHearingRingComponent>() : nullptr;
		Check(potRed && potRed->GetStaticMesh() && std::abs(potRed->shownRadius - 1100.0f) < 1.0f, "breakable shows the 11 m Stitch hearing ring");
		const auto* ambientBlue = ambient->GetComponent<SoundAudibleRingComponent>();
		Check(ambient->GetComponent<SoundIconMarkerComponent>() && ambientBlue && ambientBlue->GetStaticMesh(), "Ambient Sound shows icon and audible ring");
		auto* row = pot ? pot->GetComponent<ObjectSoundEventComponent>() : nullptr;
		if (row) { row->radius = 600.0f; }
		SoundAuthoring::RefreshAll();
		potRed = pot ? pot->GetComponent<SoundHearingRingComponent>() : nullptr;
		Check(potRed && std::abs(potRed->shownRadius - 600.0f) < 1.0f, "ring follows an edited radius");
		if (auto* icon = pot ? pot->GetComponent<SoundIconMarkerComponent>() : nullptr) { icon->showRings = false; }
		SoundAuthoring::RefreshAll();
		Check(pot && !pot->GetComponent<SoundHearingRingComponent>(), "per-object ring toggle hides the rings");
		SoundAuthoring::HideRings();
		Check(SoundAuthoring::rings.empty() && radio && !radio->GetComponent<SoundAudibleRingComponent>(), "rings are gone before anything saves");
		Check(SaveLevel(savedPath, edit), "map with sound display saves");
		World reloaded;
		Check(LoadLevel(savedPath, reloaded).has_value(), "map with sound display reloads");
		std::size_t icons = 0;
		for (const auto& o : reloaded.GetGameObjects()) { if (o->GetComponent<SoundIconMarkerComponent>()) { ++icons; } }
		Check(icons >= 4, "icons survive save and reload");
		std::error_code ignored;
		std::filesystem::remove(savedPath, ignored);
	}
	bool OnInitialize(Engine &e) override
	{
		engine = &e;
		PrototypeMap::host = &e;
		edit = &e.CreateWorldContext();
		play = &e.CreateWorldContext();
		editor = std::make_unique<EditorWorldSession>(*edit, *play);
		auto hidden = std::make_unique<EditorViewport>(selection, visibility, 0);
		hidden->SetWorldContext(play);
		e.AddViewport(std::move(hidden));
		Check(pumpTarget.Initialize(L"MapPrototype.HiddenViewportTest", 1, 1), "fallback render target");
		auto viewport = std::make_unique<PrototypeMapViewport>();
		viewport->SetRenderTarget(&pumpTarget);
		e.AddViewport(std::move(viewport));
		std::filesystem::path path;
		Check(Paths::GetAbsolutePath(levelScenarioMode ? "Game/Content/Maps/Map_Prototype.level.json" : "Game/Content/BabyDoll/Tests/LegacyPrototype.level.json", path), "map path");
		Check(editor->OpenLevel(path, selection), "stock editor opens native Map_Prototype");
		if (networkMode)
		{
			if (networkLaunch.mismatch)
			{
				for (const auto& object : edit->GetWorld()->GetGameObjects()) { if (auto* settings = object->GetComponent<PrototypeMapComponent>()) { settings->assistIgnoreCount = 11; } }
			}
			PrototypeMap::onlineLaunch = networkLaunch;
			Check(editor->StartPlay(selection), "native LAN test uses actual editor Play clone");
			return true;
		}
		auto snapshot = CaptureWorld(*edit->GetWorld());
		Check(snapshot.has_value(), "all map components support stock snapshot serialization");
		original = snapshot->objects.size();
		for (const auto& object : edit->GetWorld()->GetGameObjects())
		{
			if (auto* settings = object->GetComponent<PrototypeMapComponent>()) { settings->assistWrongSoundScale = .4f; }
		}
		for (const auto &object : edit->GetWorld()->GetGameObjects())
			if (auto *p = object->GetComponent<PrototypePlacementComponent>())
			{
				++placements;
				if (p->item.source == "Storage brass key#0") { Check(std::abs(object->GetComponent<TransformComponent>()->GetWorldPosition().y - 100) < .001f, "authored key height preserved"); }
				if (p->item.kind == ContentKind::PlayerStart)
				{
					playerID = object->GetObjectID();
					object->GetComponent<TransformComponent>()->SetPosition({50, 0, -1100});
				}
				if (p->item.source == "Room partition#0")
				{
					wallID = object->GetObjectID();
					object->SetName("Renamed native wall");
					auto *mesh = FirstMesh(*object);
					Check(mesh != nullptr, "native wall has editable mesh");
					mesh->SetMaterial(AssetManager::Get().LoadMaterial("Game/Content/BabyDoll/Materials/LampOff.material.json"));
				}
			}
		Check(placements >= 140, "all saved placements and new gameplay defaults migrated");
		Check(Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/Map_Prototype_Roundtrip.level.json", path), "roundtrip path");
		std::filesystem::create_directories(path.parent_path());
		Check(::SaveLevel(path, *edit->GetWorld()), "save native transform and material edits");
		Check(editor->OpenLevel(path, selection), "reopen saved map with renamed object");
		Check(editor->StartPlay(selection), "stock toolbar Play clones edited map");
		return true;
	}
	void OnUpdate(const InputState &, float) override
	{
		++frame;
		if (PrototypeMap::active)
		{
			PrototypeMap::active->Prepare();
		}
		if (networkMode)
		{
			if (PrototypeMap::active && PrototypeMap::active->IsReady())
			{
				auto& session = *PrototypeMap::active->GetSession();
				if (session.online && session.online->started && networkLaunch.host && networkLaunch.v4Scenario)
				{
					const double elapsed = session.online->now - session.online->autoStartedAt;
					if (elapsed >= 12 && !networkPauseStarted) { Check(editor->SetPaused(true), "LAN host editor Pause"); networkPauseStarted = true; }
					if (elapsed >= 12.35 && networkPauseStarted && !networkPauseEnded) { Check(editor->SetPaused(false), "LAN host editor Resume"); session.paused = false; networkPauseEnded = true; }
				}
			}
			if (frame > 120000) { throw std::runtime_error("native LAN test timed out"); }
			return;
		}
		if (frame == 3)
		{
			auto *component = PrototypeMap::active;
			Check(component && component->IsReady(), "native session starts in stock editor Play World");
			auto &app = *component->GetSession();
			Check(app.world.IsBorrowed(), "no legacy editor or hidden game World created");
			Check(app.world.get() == play->GetWorld(), "simulation uses editor-owned Play World");
			Check((app.player->GetPosition() - Vector3{50, 0, -1100}).Length() < .01f, "saved native player Transform controls spawn");
			Check(app.tables.size() == 2 && app.lamps.size() >= 10 && app.physicsProps.GetCount() == 3, "hiding tables proximity lamps and Jolt props");
			{
				std::size_t roomed = 0;
				for (const ProximityLightComponent* lamp : app.lamps) { if (lamp && lamp->GetRoom() >= 0) { ++roomed; } }
				std::printf("[lamps] %zu lamps, %zu Room Areas, %zu lamps inside a room\n", app.lamps.size(), app.lampRooms.size(), roomed);
				// Kit/Lamp prefab: a light, the dimmer and a replaceable art mesh.
				if (const auto lampPrefab = AssetManager::Get().LoadPrefab("Game/Content/Prefabs/Kit/Lamp.prefab.json"))
				{
					World lampWorld;
					GameObject* placed = InstantiatePrefab(lampWorld, *lampPrefab, {});
					ProximityLightComponent* kitLamp = placed ? placed->GetComponent<ProximityLightComponent>() : nullptr;
					Check(kitLamp && placed->GetComponent<PointLightComponent>() && kitLamp->GetOffMaterial() && kitLamp->GetSwitchArt(),
						"Kit/Lamp root has a point light and the dimmer with an Off Material");
					Check(kitLamp && kitLamp->BindArtVisual() == 1, "Kit/Lamp art mesh is bound");
				}
				else { Check(false, "Kit/Lamp prefab loads"); }
				CheckSoundDisplay();
			}
			Check(std::abs(app.layout.keyPosition.y) < .001f, "runtime key interaction height matches native placement");
			Check(app.traversal->links.size() == (app.config.v4Rules ? 1 : 3), "ladder crawl and hanging routes");
			Check(app.contentScene->gameplay.size() >= 6, "evacuation maps and sound object behaviors");
			bool material = false;
			for (const auto &object : play->GetWorld()->GetGameObjects())
				if (object->GetName() == "Renamed native wall")
					if (auto *m = FirstMesh(*object))
						material |= m->GetMaterial() && m->GetMaterial()->GetPath() == "Game/Content/BabyDoll/Materials/LampOff.material.json";
			Check(material, "saved native material edit reaches runtime geometry");
			if (app.v4) { RunV4Checks(app); }
			else
			{
			app.aiEnabled = false;
			for (int i = 0; i < 3; ++i)
			{
				app.TeleportForTest(app.traversal->links[i].start);
				Check(app.traversal->Begin(i, *app.player, app.config, &app.space), "authored traversal starts");
				if (app.traversal->links[i].kind == TraversalKind::Bar)
				{
					app.traversal->Step({}, app.config.hangDuration + .1f, app.config, app.space, *app.player);
					Check(!app.traversal->IsActive() && app.player->GetMode() == PlayerMode::Fallen, "hanging stamina expires and safely drops player");
				}
				else
				{
					for (int step = 0; step < 100 && app.traversal->IsActive(); ++step)
					{
						PrototypeCommand feet;
						feet.feet = {step % 2};
						app.traversal->Step(feet, .2f, app.config, app.space, *app.player);
					}
					Check(!app.traversal->IsActive() && app.player->GetMode() == PlayerMode::Moving, "ladder or crawl reaches safe exit");
					Check((app.player->GetPosition() - (app.traversal->links[i].end + app.traversal->links[i].exitOffset)).Length() < .1f, "authored traversal exit position matches map");
				}
			}
			app.TeleportForTest(app.tables[0]->center + Vector3{0, 0, -230});
			app.Interact();
			Check(app.player->GetMode() == PlayerMode::Hidden, "native table accepts hiding interaction");
			app.LeaveTable(false);
			app.Simulate({}, app.config.hideExitTime + .1f);
			Check(app.player->GetMode() == PlayerMode::Moving, "native table returns player to safe standing exit");
			for (auto& binding : app.contentScene->gameplay)
			{
				const auto behavior = binding.item.behavior;
				if (behavior != ContentBehavior::GlassTile && behavior != ContentBehavior::BreakablePot && behavior != ContentBehavior::CymbalToy) { continue; }
				app.TeleportForTest(binding.item.transform.position);
				app.objectSounds->Reset();
				PrototypeCommand moving;
				moving.forward = 1;
				app.player->Step(moving, 0, .01f, app.config, app.space, true);
				binding.playerTouching = false;
				app.StepContentGameplay(.01f);
				Check(!app.objectSounds->DrainAudioEvents().empty(), "native sound object emits configured audio event on touch");
				if (behavior == ContentBehavior::BreakablePot) { Check(binding.acquired, "pot break state persists"); }
			}
			app.TeleportForTest({0, 0, -1100});
			PrototypeCommand command;
			command.feet.push_back(0);
			app.Simulate(command, .1f);
			command.feet = {1};
			app.Simulate(command, .1f);
			Check(app.player->GetSpeed() > 0, "cooperative alternating feet drive simulation");
			app.TeleportForTest({1300, 640, 700});
			app.CheckContentCheckpoints();
			Check(!app.checkpoint.checkpointID.empty(), "authored upper checkpoint triggers");
			const auto checkpoint = app.checkpoint.playerPosition;
			app.TeleportForTest({0, 0, -1100});
			app.RestoreCheckpoint();
			Check((app.player->GetPosition() - checkpoint).Length() < .01f, "checkpoint restores gameplay position");
			Check(app.rearView->Step(false, true, app.player->GetPosition(), app.brain->GetPosition(), app.brain->GetYaw(), .016f, app.config, app.space), "CCTV creates native SceneCapture2D");
			Check(app.rearView->GetCapture() != nullptr, "CCTV capture available");
			app.TeleportForTest(app.layout.keyPosition);
			app.orbit->Reset(app.layout.keyPosition + Vector3{0, 160, 0}, 0, app.config);
			app.UseHand(1);
			Check(app.inventory->Contains(1), "brass quest key pickup");
			app.TeleportForTest(app.layout.doorPosition + Vector3{-150, 0, 0});
			app.orbit->Reset(app.player->GetPosition() + Vector3{0, 160, 0}, 90, app.config);
			app.UseHand(1);
			Check(!app.exitDoor->state.locked, "quest key unlocks gate");
			app.TeleportForTest(app.exitGoalTransform.position);
			app.Simulate({}, .016f);
			Check(app.progress.stage == EscapeStage::Cleared, "authored elevator goal clears chapter");
			}
			Check(editor->SetPaused(true), "stock toolbar Pause");
			frozen = app.gameTime;
		}
		if (frame == 6)
		{
			Check(PrototypeMap::active->GetSession()->gameTime == frozen, "Pause freezes shared simulation");
			editor->StopPlay(selection);
			Check(!PrototypeMap::active && !play->GetWorld(), "Stop destroys only Play state");
			Check(edit->GetWorld()->GetGameObjects().size() == original, "edit hierarchy survives Play and Stop");
			Check((edit->GetWorld()->FindGameObject(playerID)->GetComponent<TransformComponent>()->GetPosition() - Vector3{50, 0, -1100}).Length() < .01f, "edit spawn stays unchanged by gameplay");
			Check(editor->StartPlay(selection), "second Play from same native map");
		}
		if (frame == 9)
		{
			Check(PrototypeMap::active && PrototypeMap::active->IsReady(), "repeated Play initializes cleanly");
			Check(editor->SetPaused(true) && editor->SetPaused(false), "stock toolbar Pause and Resume");
		}
		if (frame == 15)
		{
			Hakko::DataHub::RTB_ReadbackTexture request{}; request.texId = PrototypeMap::active->GetRenderTarget().FindTextureID(); Hakko::DataHub::SendRTB(request);
		}
		if (frame > 15 && frame < 25)
		{
			for (const auto& result : Hakko::DataHub::ReadbackResultList)
				if (result.texId == PrototypeMap::active->GetRenderTarget().FindTextureID()) { firstImage = HashImage(result.rawData.data(), result.rawData.size()); }
		}
		if (frame == 25)
		{
			Check(firstImage != 0, "main capture renders while stock Viewport is hidden");
			auto& app = *PrototypeMap::active->GetSession(); app.TeleportForTest(app.v4 ? Vector3{1500, -640, -1150} : app.traversal->links[0].start); if (app.v4) { app.StepV4(.016f); } app.SetCaptured(false); app.previewRear = true;
		}
		if (frame == 45)
		{
			Hakko::DataHub::RTB_ReadbackTexture request{};
			request.texId = PrototypeMap::active->GetRenderTarget().FindTextureID();
			Hakko::DataHub::SendRTB(request);
			request.texId = PrototypeMap::active->GetSession()->rearView->GetCapture()->GetRenderTarget().FindTextureID();
			Hakko::DataHub::SendRTB(request);
		}
		if (frame > 45)
			for (const auto &result : Hakko::DataHub::ReadbackResultList)
				if (!mainReadback && result.texId == PrototypeMap::active->GetRenderTarget().FindTextureID())
				{
					Check(HashImage(result.rawData.data(), result.rawData.size()) != firstImage, "main capture keeps updating after teleport with stock Viewport hidden");
					Check(result.width == 1280 && result.height == 720 && result.rawData.size() == 1280 * 720 * 4, "native Play camera rendered to standard SceneCapture2D");
					unsigned low = 255, high = 0;
					for (std::size_t i = 0; i < result.rawData.size(); i += 4)
					{
						low = (std::min)(low, static_cast<unsigned>(result.rawData[i]));
						high = (std::max)(high, static_cast<unsigned>(result.rawData[i]));
					}
					Check(high > low + 25, "rendered Play image contains visible scene detail");
					std::filesystem::path image;
					Check(Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/Map_Prototype_Play.rgba", image), "render output path");
					std::ofstream stream(image, std::ios::binary);
					stream.write(reinterpret_cast<const char *>(result.rawData.data()), result.rawData.size());
					stream.close();
					mainReadback = true;
				}
		if (frame > 45)
		{
			const auto* capture = PrototypeMap::active->GetSession()->rearView->GetCapture();
			for (const auto& result : Hakko::DataHub::ReadbackResultList)
				if (capture && result.texId == capture->GetRenderTarget().FindTextureID())
				{
					unsigned lo = 255, hi = 0;
					for (std::size_t i = 0; i < result.rawData.size(); i += 4) { lo = (std::min)(lo, unsigned(result.rawData[i])); hi = (std::max)(hi, unsigned(result.rawData[i])); }
					Check(hi > lo + 20, "CCTV renders scene detail while stock Viewport is hidden");
					rearReadback = true;
				}
		}
		if (mainReadback && rearReadback)
		{
			editor->StopPlay(selection);
			std::puts("Map_Prototype integration: PASS");
			engine->RequestExit(); return;
		}
		if (frame > 600)
		{
			throw std::runtime_error("Map_Prototype render readback timed out");
		}
	}

	static void RunV4Checks(BabyDollApplication& app)
	{
		Check(app.v4->monsters[0] && app.v4->monsters[1] && app.config.floorHeights == std::vector<float>{-640, 0}, "v4 has independent 1F and B1F creatures");
		Check(std::abs(app.v4->assistWrongSoundScale - .4f) < .001f, "native editor saves and clones assist tuning");
		Check(app.v4->assistMode == 1 && app.v4->assistDeathCount == 5, "editor map defaults to A assist after five deaths");
		Check(app.traversal->links.size() == 1 && app.traversal->links[0].kind == TraversalKind::Crawl, "v4 removes ladder and hanging interactions");
		app.aiEnabled = false;
		app.TeleportForTest(app.traversal->links[0].start);
		Check(app.traversal->Begin(0, *app.player, app.config, &app.space), "v4 crawl entry");
		for (int step = 0; step < 100 && app.traversal->IsActive(); ++step)
		{
			PrototypeCommand feet; feet.feet = {step % 2};
			app.traversal->Step(feet, .2f, app.config, app.space, *app.player);
		}
		Check(!app.traversal->IsActive(), "v4 crawl completes");
		GameplaySpace soundSpace;
		soundSpace.obstacles.push_back({{-10, 0, -100}, {10, 300, 100}});
		HearingComponent hearing;
		hearing.SetV4Space(&soundSpace);
		hearing.Emit({-200, 0, 0}, 1000, SoundKind::Foot, true, 1);
		Check(!hearing.Hear({200, 0, 0}, 1), "v4 solid wall blocks AI hearing");
		soundSpace.obstacles[0].blocksSound = false;
		Check(hearing.Hear({200, 0, 0}, 1).has_value(), "v4 partition passes sound but still blocks movement");
		soundSpace.obstacles[0].blocksSound = true;
		hearing.Emit({-200, 0, 0}, 4500, SoundKind::Lure, false, 1, false, false, 1000, StitchState::Suspicious);
		Check(hearing.Hear({200, 0, 0}, 1)->kind == SoundKind::Lure, "v4 lure bypasses walls and outranks player");
		Check(!hearing.Hear({200, -640, 0}, 0), "v4 sound remains floor-local");
		StitchBrainComponent creature;
		creature.Reset({40, 0, 0});
		StitchObservation observation; observation.playerPosition = {-40, 0, 0}; observation.playerFloor = 1;
		creature.Step(observation, .01f, app.config, soundSpace);
		Check(!creature.HasCaughtPlayer(), "v4 creature cannot catch through a closed barrier");
		soundSpace.obstacles[0].enabled = false;
		creature.Step(observation, .01f, app.config, soundSpace);
		Check(creature.HasCaughtPlayer(), "v4 open barrier permits normal catch distance");
		creature.Reset({200, 0, 0}); creature.ChangeState(StitchState::Chase);
		observation.playerPosition = {200, 0, 1200}; observation.sound = hearing.Hear({200, 0, 0}, 1);
		creature.Step(observation, .01f, app.config, soundSpace);
		Check(creature.GetState() == StitchState::Suspicious && creature.GetDestination().x < 0, "v4 lure diverts an already chasing creature");
		StitchBrainComponent* brain = app.brain;
		brain->ChangeState(StitchState::Chase);
		DoorComponent door;
		app.UseV4Door(door, 9.99f);
		Check(!door.state.targetOpen, "v4 chase door stays closed before tenth knock");
		app.UseV4Door(door, .02f);
		Check(door.state.targetOpen && !door.state.locked, "v4 tenth knock opens even locked door");
		app.v4->doorTimers.clear(); app.v4->doorKnocks.clear();
		brain->Reset(app.v4->starts[1]);
		std::size_t keyIndex = 0, lureIndex = 0, mapIndex = 0;
		for (std::size_t i = 0; i < app.contentScene->gameplay.size(); ++i)
		{
			const auto& item = app.contentScene->gameplay[i].item;
			if (item.behavior == ContentBehavior::Key && item.keyID == 1) { keyIndex = i; }
			if (item.behavior == ContentBehavior::Lure) { lureIndex = i; }
			if (item.behavior == ContentBehavior::EvacuationMap) { mapIndex = i; }
		}
		auto& key = app.contentScene->gameplay[keyIndex];
		auto& lure = app.contentScene->gameplay[lureIndex];
		app.TeleportForTest(key.item.transform.position - Vector3{0, 100, 80});
		app.Present(1);
		Check(app.SelectInteraction().kind == BabyDollApplication::InteractionKind::Authored, "v4 camera crosshair selects nearby authored key");
		app.UseHand(1);
		Check(app.inventory->Contains(1), "v4 real interaction picks key");
		Check(app.DropV4Item({-1650, 0, 1050}, false) && !key.acquired && !app.inventory->Contains(1), "v4 key drops to world and can be picked up again");
		const Vector3 savedKey = key.item.transform.position;
		app.SaveCheckpoint(false);
		key.item.transform.position = {0, 20, 0};
		app.RestoreCheckpoint();
		Check((key.item.transform.position - savedKey).Length() < .01f, "v4 checkpoint restores dropped item position");
		app.inventory->Take(lure.item.keyID, 1); lure.acquired = true;
		app.TeleportForTest(app.tables[0]->center + Vector3{0, 0, -230});
		app.Interact(0);
		Check(app.player->GetMode() == PlayerMode::Hidden && !lure.acquired && lure.lureRemaining == 0 && !app.inventory->Get(1), "v4 hiding drops held lure silently at table entrance");
		app.LeaveTable(false); app.Simulate({}, app.config.hideExitTime + .1f);
		app.TeleportForTest({0, 0, -1100});
		app.inventory->Take(lure.item.keyID, 1); lure.acquired = true;
		Check(app.DropV4Item({0, 0, -1050}, true) && lure.lureRemaining == 10, "v4 deliberate lure drop activates ten seconds");
		app.StepContentGameplay(10.1f);
		Check(!lure.acquired && lure.lureRemaining == 0, "v4 expired lure is reusable at its final world position");
		app.deaths = 5; app.StepV4(.01f);
		Check(app.v4->assistEnabled, "v4 five deaths automatically enable assist");
		PrototypeCommand mistake; mistake.pulse = true;
		for (int i = 0; i < 11; ++i) { app.Simulate(mistake, .01f); }
		Check(app.v4->ignoredMistakes == 10, "v4 A assist ignores exactly ten mistake stimuli");
		app.v4->assistEnabled = false; app.v4->assistAuto = false;
		app.UseContentGameplay(1, static_cast<int>(mapIndex));
		Check(app.evacuationMapOpen && app.paused, "v4 map defaults to pause");
		app.evacuationMapOpen = app.paused = false;
		app.v4MapViewPause = false; app.UseContentGameplay(1, static_cast<int>(mapIndex));
		Check(app.evacuationMapOpen && !app.paused, "v4 map pause can be disabled");
		app.evacuationMapOpen = false; app.v4MapViewPause = true;
		app.SaveCheckpoint(false);
		lure.acquired = true; lure.lureRemaining = 10; lure.lurePosition = app.brain->GetPosition() + Vector3{50, 0, 0};
		app.aiEnabled = true; app.StepV4(.01f);
		Check(lure.destroyed && lure.lureRemaining == 0, "v4 creature destroys a lure inside 130cm");
		app.aiEnabled = false; app.RestoreCheckpoint();
		Check(!lure.destroyed, "v4 checkpoint restores lure destruction state");
		// Walk down actual staircase geometry, no teleporter or direct B1F jump.
		app.TeleportForTest({1500, 0, 420});
		PrototypeCommand walking; walking.forward = 1;
		for (int step = 0; step < 180; ++step)
		{
			app.player->Step(walking, 180, .05f, app.config, app.space, true);
			app.StepV4(.05f);
		}
		Check(app.player->GetPosition().y < -630 && app.v4->shutterClosed && !app.v4->monsters[1], "v4 actual stair descent closes shutter and removes 1F creature");
		Check(app.space.obstacles[app.v4->shutterObstacle].enabled && app.v4->activeFloor == 0, "v4 return route blocked and B1F creature selected");
		app.SaveCheckpoint(false);
		std::filesystem::path path;
		Check(Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/V4Checkpoint.json", path) && WritePrototypeCheckpoint(path, app.checkpoint), "v4 checkpoint writes to disk");
		PrototypeCheckpoint saved;
		Check(ReadPrototypeCheckpoint(path, saved) && saved.v4State == app.checkpoint.v4State, "v4 disk roundtrip preserves floor creatures shutter and assist counters");
		app.checkpoint = saved; app.RestoreCheckpoint();
		Check(app.v4->shutterClosed && app.brain == app.v4->monsters[0], "v4 checkpoint restores B1F state");
		app.TeleportForTest(app.exitGoalTransform.position); app.Simulate({}, .016f);
		Check(app.progress.stage == EscapeStage::Cleared, "v4 B1F elevator ends chapter");
	}

	void OnGui() override
	{
		if (PrototypeMap::active)
		{
			PrototypeMap::active->Advance();
			if (networkMode) { PrototypeMap::active->DrawPanel(); }
		}
	}
	void OnShutdown() noexcept override
	{
		if (editor)
		{
			editor->StopPlay(selection);
			editor.reset();
		}
		pumpTarget.Shutdown();
		selection.SetWorld(nullptr);
		PrototypeMap::host = nullptr;
		PrototypeMap::onlineLaunch.reset();
	}
	static std::uint64_t HashImage(const std::byte* data, std::size_t size)
	{
		std::uint64_t hash = 1469598103934665603ull; for (std::size_t i = 0; i < size; ++i) { hash = (hash ^ static_cast<unsigned char>(data[i])) * 1099511628211ull; } return hash;
	}
	BabyDollOnlineLaunch networkLaunch;
	bool networkMode = false, levelScenarioMode = false;
	bool networkPauseStarted = false, networkPauseEnded = false;
	EditorVisibility visibility;
	TextureRenderTarget2D pumpTarget;
	std::uint64_t firstImage = 0;
	bool mainReadback = false, rearReadback = false;
	Engine *engine = nullptr;
	WorldContext *edit = nullptr;
	WorldContext *play = nullptr;
	std::unique_ptr<EditorWorldSession> editor;
	EditorSelection selection;
	ObjectID playerID, wallID;
	int frame = 0, placements = 0;
	std::size_t original = 0;
	float frozen = 0;
};
