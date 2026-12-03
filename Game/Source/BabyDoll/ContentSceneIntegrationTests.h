#pragma once
#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "CheckpointWriter.h"
#include "Component/BoxColliderComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "Component/StaticMeshComponent.h"
#include "ContentSceneEditor.h"
#include "Engine.h"
#include "GameObject.h"
#include "HandInventoryComponent.h"
#include "Input/InputState.h"
#include "OrbitCameraComponent.h"
#include "ObjectSoundComponent.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "ProximityLightComponent.h"
#include "PoseAnimatorComponent.h"
#include "World.h"
#include <Windows.h>
#include <shlobj_core.h>
#include <cstdio>

// GPU-backed integration checks intentionally execute against the real prototype assembler.
struct ContentSceneIntegrationTests final : IApplication
{
	explicit ContentSceneIntegrationTests(bool exportedGallery = false) : prototype(!exportedGallery), exportedGallery(exportedGallery) {}
	BabyDollApplication prototype;
	bool exportedGallery;
	int failures = 0;
	int frame = 0;
	int editorGuiFrames = 0;
	Engine* activeEngine = nullptr;
	std::string authoredDocument;
	bool UsesGui() const noexcept override { return true; }
	void Check(bool value, const char* name)
	{
		std::printf("%s %s\n", value ? "PASS" : "FAIL", name);
		if (!value)
		{
			++failures;
		}
	}

	void CheckNativeCharacterEditor()
	{
		auto& editor = *prototype.contentEditor;
		std::filesystem::path root;
		Check(Paths::GetRootDirectory(root), "find content editor repository root");
		const auto temp = root / "Intermediate/BabyDoll/Tests/NativeCharacters";
		std::filesystem::create_directories(temp / "Game/Content");
		const auto box = root / "Game/Content/BabyDoll/Geometry/Box.gltf";
		std::string error;
		const auto imported = ImportBabyDollModel(temp, box, error);
		Check(!imported.empty() && std::filesystem::exists(temp / imported) &&
			std::filesystem::exists((temp / imported).parent_path() / "Box.bin"),
			"external glTF import copies the model and its BIN dependency");
		editor.EnableModelDrop();
		Check(editor.dropWindow != nullptr, "native editor accepts File Explorer drops");
		if (const auto window = static_cast<HWND>(editor.dropWindow))
		{
			editor.modelDropArea = {0, 0, 100, 100};
			const auto path = box.wstring();
			const auto bytes = sizeof(DROPFILES) + (path.size() + 2) * sizeof(wchar_t);
			const auto handle = GlobalAlloc(GHND, bytes);
			if (auto* header = static_cast<DROPFILES*>(GlobalLock(handle)))
			{
				header->pFiles = sizeof(DROPFILES);
				header->pt = {10, 10};
				header->fWide = TRUE;
				auto* names = reinterpret_cast<wchar_t*>(header + 1);
				std::copy(path.begin(), path.end(), names);
				GlobalUnlock(handle);
				SendMessageW(window, WM_DROPFILES, reinterpret_cast<WPARAM>(handle), 0);
				Check(editor.pendingModels.size() == 1 && editor.pendingModels.front() == box,
					"Windows model drop reaches the content-browser import queue");
			}
			else { Check(false, "allocate a model drop fixture"); }
		}
		editor.DisableModelDrop();

		BabyDollCharacters draft;
		draft.player = {"Game/Content/Characters/XBot/XBot.gltf", {{"idle", "Idle"}, {"walk", "Run"}, {"run", "Walk"}},
			"mixamorig:RightHand", 123, 10, 1};
		draft.stitch = {"Game/Content/BabyDoll/Scissorman/Scissorman.gltf",
			{{"idle", "Scissorman_Idle"}, {"walk", "Scissorman_Walk"}, {"run", "Scissorman_Run"},
			 {"roar", "Scissorman_ChargeAttack"}, {"catch", "Scissorman_SimplesAttack2"}},
			"Head2", 275, 90, 0};
		const auto config = temp / "Characters.json";
		Check(SaveBabyDollCharacters(config, draft, error), "native character editor saves both actors");
		auto invalid = draft;
		invalid.player.clips["walk"] = "Missing clip";
		Check(!SaveBabyDollCharacters(config, invalid, error), "invalid clip cannot overwrite character settings");
		BabyDollCharacters reopened;
		if (!LoadBabyDollCharacters(config, reopened) || !reopened.player.IsCustom() || !reopened.stitch.IsCustom())
		{
			Check(false, "saved character settings reopen");
			return;
		}
		Check(reopened.player.Clip("walk") == "Run" && reopened.stitch.Clip("roar") == "Scissorman_ChargeAttack",
			"native character settings preserve remapped clips after reloading");
		editor.document = editor.original;
		const std::string wav = "Game/Content/BabyDoll/Audio/Horror/gate_close_1.wav";
		for (auto& item : editor.document.items)
		{
			if (item.behavior == ContentBehavior::GlassTile) { item.sound = {1400.0f, wav, 0.4f}; }
			if (item.behavior == ContentBehavior::BreakablePot) { item.sound = {3000.0f, {}, 0.0f}; }
		}
		const auto scene = temp / "SoundGimmicks.scene.json";
		ContentDocument savedScene;
		if (!SaveContentDocument(scene, editor.document, error) || !LoadContentDocument(scene, savedScene, error))
		{
			Check(false, "sound gimmick settings survive saving and reopening");
			return;
		}
		Check(EncodeContentDocument(savedScene) == EncodeContentDocument(editor.document),
			"sound gimmick settings survive saving and reopening");
		editor.document = std::move(savedScene);
		editor.characterDraft = reopened;
		if (!prototype.RequestContentPlay())
		{
			Check(false, "Play scene accepts the saved character settings");
			return;
		}
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.testing && !editor.editing && !prototype.paused && prototype.playerAnimator && prototype.animator &&
			prototype.playerCharacter.modelPath == reopened.player.modelPath && prototype.stitchCharacter.modelPath == reopened.stitch.modelPath,
			"Play scene rebuilds both characters using their authored models");
		if (!prototype.playerAnimator || !prototype.animator || !prototype.brain) { return; }
		prototype.PresentPlayerCharacter(0.1f, 170.0f);
		Check(prototype.playerAnimator->GetClipName() == "Run", "player movement plays the remapped Walk clip");
		auto stitch = prototype.brain->Capture();
		stitch.action = StitchAction::Roaring;
		prototype.brain->Restore(stitch);
		prototype.Present(0.1f);
		Check(prototype.animator->GetClipName() == "Scissorman_ChargeAttack", "Stitch roar plays the selected clip");
		CheckSoundGimmickPlay(wav);
		editor.rebuild = true;
		editor.beginTest = false;
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.editing && editor.characterDraft && editor.characterDraft->player.Clip("walk") == "Run",
			"returning from Play scene preserves character edits");
	}
	void CheckSoundGimmickPlay(const std::string& wav)
	{
		prototype.aiEnabled = false;
		prototype.freeMove = true;
		const auto& bindings = prototype.contentEditor->gameplay;
		const auto walkOnto = [&](ContentBehavior behavior)
		{
			const auto item = std::find_if(bindings.begin(), bindings.end(), [&](const auto& binding)
				{ return binding.item.behavior == behavior; });
			if (item == bindings.end()) { return false; }
			prototype.player->Teleport(item->item.transform.position);
			PrototypeCommand command;
			command.forward = 1;
			prototype.Simulate(command, 0.016f);
			return true;
		};
		if (walkOnto(ContentBehavior::GlassTile))
		{
			const auto position = prototype.player->GetPosition();
			const auto heard = prototype.hearing->Hear(position + Vector3{1100, 0, 0});
			Check(heard && heard->kind == SoundKind::Object && heard->radius == 1400.0f &&
				!prototype.hearing->Hear(position + Vector3{1450, 0, 0}),
				"Play scene glass tile uses the saved AI hearing radius");
			const auto& voices = prototype.audio.playing;
			const auto voice = std::find_if(voices.begin(), voices.end(), [](const auto& item) { return item.cueID == "glass_step"; });
			Check(voice != voices.end() && voice->baseVolume >= 0.27f * 0.4f && voice->baseVolume <= 0.34f * 0.4f &&
				prototype.gameAudio.IsSoundPlaying(voice->id),
				"Play scene starts the glass cue at the saved playback level");
			ObjectSoundComponent events;
			events.rules = prototype.objectSounds->rules;
			const ContentSoundSettings settings{1400.0f, wav, 0.4f};
			events.Trigger("fixture:glass", "glass", "Step", position, 100, &settings);
			const auto queued = events.DrainAudioEvents();
			Check(queued.size() == 1 && queued.front().wav == wav && queued.front().volumeScale == 0.4f,
				"glass event carries its replacement WAV to the audio player");
		}
		else { Check(false, "Play scene loads the edited glass tile"); }
		prototype.objectSounds->Reset();
		if (walkOnto(ContentBehavior::BreakablePot))
		{
			const auto heard = prototype.hearing->Hear(prototype.player->GetPosition() + Vector3{2500, 0, 0});
			const auto& voices = prototype.audio.playing;
			Check(heard && heard->kind == SoundKind::Object && heard->radius == 3000.0f &&
				std::none_of(voices.begin(), voices.end(), [](const auto& item) { return item.cueID == "pot_break"; }),
				"muted pot still triggers the authored AI hearing radius");
		}
		else { Check(false, "Play scene loads the edited breakable pot"); }
	}
	void CheckIndependentSample()
	{
		auto& editor = *prototype.contentEditor;
		const auto gallery = editor.path;
		const auto galleryCheckpointPath = prototype.CheckpointPath();
		if (!prototype.OpenContentMap(gallery.parent_path() / "IndependentSample.scene.json"))
		{
			Check(false, "editor opens the independent sample map");
			return;
		}
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.editing && editor.document.independent && editor.bases.empty() &&
			prototype.authoringRoots.empty() && !prototype.doorVisual && prototype.tables.empty() &&
			editor.proxies.contains("sample:start"),
			"independent scene preview assembles no Gallery objects");
		if (!prototype.RequestContentPlay())
		{
			std::printf("DETAIL %s\n", editor.status.c_str());
			Check(false, "independent sample passes Play scene validation");
			return;
		}
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.testing && !editor.editing && prototype.exitGoalEnabled &&
			(prototype.player->GetPosition() - Vector3{0, 0, -590}).Length() < 0.01f &&
			prototype.space.GroundHeight({0, 0, 0}, 0) &&
			!prototype.space.GroundHeight({1800, 0, 1400}, 0) &&
			prototype.CheckpointPath() != galleryCheckpointPath && prototype.CheckpointPath().find("IndependentSample") != std::string::npos,
			"Play scene spawns at the sample start with independent ground and save path");
		if (editor.editing || !editor.testing) { return; }
		prototype.freeMove = true;
		PrototypeCommand move;
		move.forward = 1;
		for (int tick = 0; tick < 1200 && prototype.checkpoint.checkpointID.empty(); ++tick)
		{
			prototype.Simulate(move, 1.0f / 120.0f);
		}
		Check(prototype.checkpoint.checkpointID == "sample:checkpoint" && prototype.progress.stage != EscapeStage::Cleared,
			"walking into the middle checkpoint records a respawn without clearing the chapter");
		prototype.RestoreCheckpoint();
		Check((prototype.player->GetPosition() - Vector3{0, 0, 70}).Length() < 0.01f,
			"independent checkpoint restores the authored respawn offset");
		for (int tick = 0; tick < 1200 && prototype.progress.stage != EscapeStage::Cleared; ++tick)
		{
			prototype.Simulate(move, 1.0f / 120.0f);
		}
		Check(prototype.progress.stage == EscapeStage::Cleared && prototype.paused,
			"walking into the sample exit clears the chapter");
		editor.rebuild = true;
		editor.beginTest = false;
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.editing && editor.document.independent && editor.proxies.contains("sample:exit"),
			"Stop returns to the independent scene");
		if (!prototype.OpenContentMap(gallery))
		{
			Check(false, "Gallery can be reopened after playing the sample");
			return;
		}
		prototype.OnUpdate(InputState{}, 0.016f);
		Check(editor.editing && !editor.document.independent && !editor.bases.empty() &&
			prototype.doorVisual && !editor.proxies.contains("sample:exit"),
			"switching back to Gallery restores its own layout");
	}
	void CheckGameplayRegressions()
	{
		auto& e = *prototype.contentEditor;
		const auto document = e.document;
		ContentItem item;
		item.id = "regression:gameplay";
		item.name = "Gameplay regression";
		item.kind = ContentKind::Box;
		item.collision = false;
		std::string error;
		for (const auto behavior : {ContentBehavior::Door, ContentBehavior::Hiding})
		{
			item.behavior = behavior;
			e.document = document;
			e.document.items.push_back(item);
			Check(!prototype.ValidateContentPlay(error) && error.find("requires Gameplay collision") != std::string::npos,
				  behavior == ContentBehavior::Door ? "authored door rejects a missing gameplay collider" : "authored hiding space rejects a missing gameplay collider");
		}
		e.document = document;

		auto* table = prototype.tables.front();
		const bool authored = table->authored;
		const auto interactionPosition = table->interactionPosition;
		table->authored = true;
		table->interactionPosition = prototype.player->GetPosition();
		Check(prototype.FindInteraction() == 0, "standing exactly on an authored hiding entry still permits interaction");
		table->authored = authored;
		table->interactionPosition = interactionPosition;

		const auto playerPosition = prototype.player->GetPosition();
		auto gameplay = std::move(e.gameplay);
		auto* root = prototype.world->CreateGameObject("Door regression", {});
		Check(root != nullptr, "door collision regression object initializes");
		if (root)
		{
			auto component = std::make_unique<DoorComponent>();
			auto* door = component.get();
			root->AddComponent(std::move(component));
			door->useDuration = 2.0f;
			door->Restore({false, false, 0.0f});
			Check(door->Use(0), "unlocked authored door accepts interaction");
			door->Step(0.5f, false);
			Check(std::abs(door->state.opening - 0.25f) < 0.001f, "door interaction respects the authored opening duration");
			door->useDuration = 0.5f;
			ContentGameplayBinding binding;
			binding.item = item;
			binding.item.behavior = ContentBehavior::Door;
			binding.item.transform.position = {10050, 0, 10050};
			binding.item.interactionRadius = 1000;
			binding.root = root->GetObjectID();
			binding.door = door;
			binding.obstacle = prototype.space.obstacles.size();
			prototype.space.obstacles.push_back({{10000, 0, 10000}, {10100, 200, 10100}});
			e.gameplay = {binding};
			const auto checkClosing = [&](const Vector3& position, bool reopens, const char* name)
			{
				prototype.player->Teleport(position);
				door->Restore({false, false, 1.0f});
				prototype.StepContentGameplay(0.01f);
				Check(door->state.targetOpen == reopens, name);
			};
			checkClosing({10100 + prototype.config.playerRadius + 20, 0, 10050}, false,
						 "nearby player outside the door collider does not prevent closing");
			checkClosing({10050, 0, 10050}, true,
						 "door reopens when the player overlaps its collision volume");
			checkClosing({10050, 201, 10050}, false,
						 "player above the door collider does not prevent closing");
			prototype.space.obstacles.pop_back();
			(void)prototype.world->DestroyGameObject(root);
			prototype.world->DestroyPendingGameObjects();
		}
		e.gameplay = std::move(gameplay);
		prototype.player->Teleport(playerPosition);
	}
	bool OnInitialize(Engine& engine) override
	{
		std::setvbuf(stdout, nullptr, _IONBF, 0);
		activeEngine = &engine;
		if (!prototype.OnInitialize(engine))
		{
			return false;
		}
		if (exportedGallery)
		{
			const auto& editor = *prototype.contentEditor;
			const auto gate = std::find_if(editor.document.items.begin(), editor.document.items.end(), IsContentDoor);
			Check(!editor.editing && gate != editor.document.items.end() && gate->enabled, "exported Gallery starts in gameplay with its enabled gate");
			if (gate == editor.document.items.end() || editor.editing) { return true; }
			const auto& placed = prototype.doorVisual->GetComponent<TransformComponent>()->GetTransform();
			const float yaw = gate->transform.rotation.ToEulerAngles().yaw;
			Check((placed.position - gate->transform.position).Length() < 0.01f &&
				std::abs(placed.rotation.ToEulerAngles().yaw - yaw) < 0.01f &&
				std::abs(prototype.layout.doorYaw - yaw) < 0.01f &&
				(prototype.exitDoor->position + Vector3{0, 215, 0} - placed.position).Length() < 0.01f,
				"exported gate translation and yaw drive the visual and interaction");
			const auto& collision = prototype.space.obstacles[prototype.doorObstacle];
			const auto expected = prototype.layout.Door();
			Check(collision.enabled && (collision.minimum - expected.minimum).Length() < 1.0f &&
				(collision.maximum - expected.maximum).Length() < 1.0f, "exported gate collision follows the transform");
			const auto& children = prototype.doorVisual->GetChildren();
			Check(!gate->visualAsset.empty() && std::any_of(children.begin(), children.end(),
				[](const GameObject* child) { return child && child->GetName() == "Content visual"; }),
				"exported replacement model is instantiated under the gate");
			for (const auto& [event, cue] : {std::pair{"Open", "door_open"}, {"Close", "door_close"}})
			{
				prototype.objectSounds->Trigger("exit", "door", event, prototype.layout.doorPosition);
				const auto events = prototype.objectSounds->DrainAudioEvents();
				Check(events.size() == 1 && events.front().sfxID == cue && prototype.audio.Play(cue, events.front().position),
					event);
			}
			return true;
		}
		if (prototype.playerCharacter.IsCustom())
		{
			Check(prototype.playerAnimator && !prototype.doll && prototype.playerHandAnchor,
				"exported player model and hand anchor replace the voxel presentation");
			for (const auto& [speed, role] : {std::pair{0.0f, "idle"}, {170.0f, "walk"}, {500.0f, "run"}})
			{
				prototype.PresentPlayerCharacter(0.1f, speed);
				Check(prototype.playerAnimator->GetClipName() == prototype.playerCharacter.Clip(role), role);
			}
			prototype.PresentPlayerCharacter(0.1f, 0);
		}
		if (prototype.stitchCharacter.IsCustom())
		{
			Check(prototype.animator->GetClipName() == prototype.stitchCharacter.Clip("idle"), "exported Stitch starts with its mapped idle");
			const auto original = prototype.brain->Capture();
			auto state = original;
			state.action = StitchAction::Roaring;
			prototype.brain->Restore(state);
			prototype.Present(0.1f);
			Check(prototype.animator->GetClipName() == prototype.stitchCharacter.Clip("roar"),
				"Stitch roar state selects the exported clip binding");
			prototype.BeginCaught();
			Check(prototype.animator->GetClipName() == prototype.stitchCharacter.Clip("catch"),
				"Stitch catch selects the exported one-shot clip");
			prototype.brain->Restore(original);
			prototype.ResetRun(false);
		}
		auto& e = *prototype.contentEditor;
		// Always test the current base map, independent of the user's saved authoring file.
		e.document = e.original;
		prototype.RebuildContentPreview();
		std::string error;
		Check(prototype.ValidateContentPlay(error), "real prototype default authoring layout validates");
		if (!error.empty())
		{
			std::printf("DETAIL %s\n", error.c_str());
		}
		Check(prototype.space.IsFree({1500, 0, 0}, prototype.config.playerRadius, prototype.config.playerHeight), "real assembled staircase leaves enough headroom underneath");
		Check(prototype.space.CanTraverse({1250, 0, 0}, {1750, 0, 0}, prototype.config.playerRadius, prototype.config.playerHeight), "real map permits a ground-floor crossing under the stairs");
		Check(!prototype.space.IsFree({1500, 0, -800}, prototype.config.playerRadius, prototype.config.playerHeight), "real staircase still blocks its low underside");
		const auto original = e.document;
		CheckGameplayRegressions();
		{
			ContentSceneEditor group;
			ContentItem a, b;
			a.id = "multi:a";
			a.name = "Multi A";
			a.kind = ContentKind::Box;
			a.transform.position = {13, 21, 37};
			b = a;
			b.id = "multi:b";
			b.name = "Multi B";
			b.transform.position = {87, 43, 159};
			group.document.items = {a, b};
			group.Select(a.id);
			group.Select(b.id, true);
			Check(group.SelectionSnapshot().size() == 2 && group.selected == b.id, "Shift selection adds objects and makes the last object active");
			group.Select(b.id, false, true);
			Check(group.IsSelected(a.id) && !group.IsSelected(b.id) && group.selected == a.id, "Ctrl selection removes only the clicked object and restores an active pivot");
			group.Select(b.id, true);
			const Vector3 relative = b.transform.position - a.transform.position;
			const auto beforeMove = group.document;
			group.MoveSelection({group.snap, 0, -group.snap});
			group.history.Commit(beforeMove, group.document);
			Check((group.document.items[0].transform.position - a.transform.position - Vector3{50, 0, -50}).Length() < 0.01f && (group.document.items[1].transform.position - group.document.items[0].transform.position - relative).Length() < 0.01f, "grid translation applies one common delta and preserves off-grid relative positions");
			const auto movedDocument = EncodeContentDocument(group.document);
			Check(group.history.Undo(group.document) && EncodeContentDocument(group.document) == EncodeContentDocument(beforeMove) && group.history.Redo(group.document) && EncodeContentDocument(group.document) == movedDocument, "one Undo and Redo restore the entire group translation");
			const auto beforeCopies = group.document;
			Check(group.DuplicateSelection(error), "multiple objects duplicate as one operation");
			const auto copies = group.SelectionSnapshot();
			Check(copies.size() == 2 && !group.IsSelected(a.id) && !group.IsSelected(b.id) && copies[0].id != copies[1].id && (copies[0].transform.position - beforeCopies.items[0].transform.position).Length() < 0.01f && (copies[1].transform.position - copies[0].transform.position - relative).Length() < 0.01f, "group duplicates stay in place, retain relative positions and replace the selection");
			Check(group.history.Undo(group.document) && EncodeContentDocument(group.document) == EncodeContentDocument(beforeCopies) && group.history.Redo(group.document), "one Undo and Redo restore the complete duplicated group");
			Check(group.CopySelection(error), "group clipboard captures the selected copies");
			group.MoveSelection({100, 0, 0});
			Check(group.PasteSelection(error), "group clipboard pastes an independent selection");
			const auto pasted = group.SelectionSnapshot();
			Check(pasted.size() == 2 && (pasted[0].transform.position - copies[0].transform.position).Length() < 0.01f && (pasted[1].transform.position - pasted[0].transform.position - relative).Length() < 0.01f, "group paste retains the copied transforms after the originals move");
			const auto beforeDelete = group.document;
			group.DeleteSelection();
			Check(group.SelectionSnapshot().empty() && group.document.items[0].enabled && group.history.Undo(group.document) && EncodeContentDocument(group.document) == EncodeContentDocument(beforeDelete), "group Delete removes only the selection and one Undo restores every object");
			group.Select(a.id);
			group.Select(b.id, true);
			ContentItem unique = a;
			unique.id = "multi:unique";
			unique.kind = ContentKind::PlayerStart;
			group.document.items.push_back(unique);
			group.Select(unique.id, true);
			const auto beforeRejected = EncodeContentDocument(group.document);
			Check(!group.DuplicateSelection(error) && EncodeContentDocument(group.document) == beforeRejected, "unsupported unique item rejects the whole group without partial copies");
			group.document = e.original;
			group.original = e.original;
			group.bases = e.bases;
			group.Select("");
			std::string railID, linkID;
			Vector3 railPosition, linkPosition;
			for (const auto& item : group.document.items)
			{
				if (railID.empty() && item.name == "Ladder rail")
				{
					railID = item.id;
					railPosition = ContentWorldTransform(group, item).position;
				}
				if (item.source == "traversal:0")
				{
					linkID = item.id;
					linkPosition = item.transform.position;
				}
			}
			group.Select(railID);
			group.Select(linkID, true);
			group.MoveSelection({50, 0, 100});
			bool railMoved = false, linkMoved = false;
			for (const auto& item : group.document.items)
			{
				if (item.id == railID)
				{
					railMoved = (ContentWorldTransform(group, item).position - railPosition - Vector3{50, 0, 100}).Length() < 0.01f;
				}
				if (item.id == linkID)
				{
					linkMoved = (item.transform.position - linkPosition - Vector3{50, 0, 100}).Length() < 0.01f;
				}
			}
			Check(railMoved && linkMoved, "selecting an interaction driver and its assembly moves each exactly once");
		}
		bool covered = true;
		int members = 0;
		for (const ObjectID& id : prototype.contentBuildObjects)
		{
			auto* node = prototype.world->FindGameObject(id);
			if (!node)
			{
				continue;
			}
			++members;
			while (node->GetParent())
			{
				node = node->GetParent();
			}
			bool found = false;
			for (const auto& [source, binding] : e.bases)
			{
				if (binding.object == node->GetObjectID())
				{
					found = true;
				}
			}
			covered &= found;
		}
		Check(covered && members > 0, "every map builder object belongs to an editable placement assembly");
		std::printf("AUDIT %d map members, %zu editable placements\n", members, e.document.items.size());
		bool door = false, background = false, beacon = false;
		int links = 0;
		for (const auto& item : e.document.items)
		{
			door |= IsContentDoor(item);
			background |= item.name == "Graybox backdrop";
			beacon |= item.name == "Escape beacon";
			links += item.kind == ContentKind::Traversal;
		}
		Check(door && background && beacon && links == 3, "door backdrop escape marker and all traversal links are registered");
		e.hideRoofs = false;
		prototype.RebuildContentPreview();
		bool allProxies = true;
		for (const auto& item : e.document.items)
		{
			if (ContentPlacementEnabled(e, item))
			{
				allProxies &= e.proxies.contains(item.id);
			}
		}
		Check(allProxies, "every active placement has a selectable editor proxy");
		for (auto& item : e.document.items)
		{
			if (item.kind == ContentKind::PlayerStart)
			{
				item.enabled = false;
			}
		}
		Check(prototype.ValidateContentPlay(error, false) && !prototype.ValidateContentPlay(error), "player start can be deleted and saved but Play explains the required start");
		e.document = original;
		for (auto& item : e.document.items)
		{
			if (IsContentDoor(item) || item.source == "traversal:0" || IsContentExit(item))
			{
				item.transform.position.z += 100;
			}
		}
		const auto ladder = std::find_if(e.document.items.begin(), e.document.items.end(), [](const ContentItem& item)
										 { return item.name == "Ladder rail"; });
		Check(ladder != e.document.items.end() && std::abs(ContentWorldTransform(e, *ladder).position.z - ladder->transform.position.z - 100) < 0.01f, "moving a ladder interaction moves its visible assembly");
		for (auto& item : e.document.items)
		{
			if (item.source == "traversal:0")
			{
				item.enabled = false;
			}
		}
		Check(ladder != e.document.items.end() && !ContentPlacementEnabled(e, *ladder), "deleting ladder interaction removes its attached assembly");
		e.document = original;
		std::string wallID, tableID, lampID;
		std::size_t obstacle = 0;
		for (auto& i : e.document.items)
		{
			if (IsContentDoor(i) || i.source == "traversal:0" || IsContentExit(i))
			{
				i.transform.position.z += 100;
			}
			if (IsContentDoor(i))
			{
				i.transform.rotation = Quaternion::CreateFromEulerAngles({0, 90, 0});
				i.visualAsset = "Game/Content/BabyDoll/Geometry/Box.gltf";
				i.doorOpenWav = "Game/Content/BabyDoll/Audio/Horror/gate_close_1.wav";
				i.doorCloseWav = "Game/Content/BabyDoll/Audio/Horror/door_open_1.wav";
			}
			if (i.name == "Escape beacon" || i.name == "Graybox backdrop")
			{
				i.enabled = false;
			}
			if (i.kind == ContentKind::PlayerStart)
			{
				i.transform.position = {200, 0, -1100};
				i.transform.rotation = Quaternion::CreateFromEulerAngles({0, 45, 0});
			}
			if (i.kind == ContentKind::MonsterStart)
			{
				i.transform.rotation = Quaternion::CreateFromEulerAngles({0, 65, 0});
			}
			if (i.source == "Storage brass key#0")
			{
				i.transform.position = {200, 100, -950};
			}
			if (i.source == "Silver key#0")
			{
				i.transform.position = {1850, 740, 900};
			}
			if (wallID.empty() && i.name == "Gallery wall")
			{
				wallID = i.id;
				auto& b = e.bases.at(i.source);
				if (!b.obstacles.empty())
				{
					obstacle = b.obstacles[0].index;
				}
				i.transform.position.x -= 100;
			}
			if (tableID.empty() && i.name == "Hide table")
			{
				tableID = i.id;
				i.enabled = false;
			}
			if (lampID.empty() && i.name == "Gallery lamp")
			{
				lampID = i.id;
				i.enabled = false;
			}
		}
		ContentItem light;
		light.id = "integration-light";
		light.kind = ContentKind::PointLight;
		light.transform.position = {200, 300, -1100};
		light.proximity = true;
		light.intensity = 2;
		light.range = 500;
		e.document.items.push_back(light);
		ContentItem box;
		box.id = "integration-box";
		box.kind = ContentKind::Box;
		box.name = "Integration box";
		box.transform.position = {2000, 50, -1600};
		box.collision = true;
		e.document.items.push_back(box);
		ContentItem sound;
		sound.id = "integration-sound";
		sound.kind = ContentKind::Sound;
		sound.asset = "Game/Content/BabyDoll/Audio/LampNoise.wav";
		sound.transform.position = {200, 100, -1100};
		sound.looping = true;
		sound.volume = 0.1f;
		e.document.items.push_back(sound);
		ContentItem checkpoint;
		checkpoint.id = "integration-checkpoint";
		checkpoint.kind = ContentKind::Checkpoint;
		checkpoint.name = "Integration checkpoint";
		checkpoint.transform.position = {200, 0, -1100};
		checkpoint.transform.rotation = Quaternion::CreateFromEulerAngles({0, 90, 0});
		checkpoint.respawnOffset = {0, 0, 100};
		checkpoint.halfExtents = {150, 100, 150};
		e.document.items.push_back(checkpoint);
		std::string copiedWall, copiedTable, copiedLamp, copiedCrate;
		for (const ContentItem& item : e.original.items)
		{
			const bool wall = copiedWall.empty() && item.name == "Gallery wall", table = copiedTable.empty() && item.name == "Hide table", lamp = copiedLamp.empty() && item.name == "Gallery lamp", crate = copiedCrate.empty() && item.name == "Jolt crate";
			if (!wall && !table && !lamp && !crate)
			{
				continue;
			}
			const Vector3 target = wall ? Vector3{0, 300, 5000} : table ? Vector3{1700, 0, -1400}
															  : lamp	? Vector3{2000, 460, -3400}
																		: Vector3{1900, 300, -900};
			std::optional<ContentItem> copy = MakeContentCopy(item, e.document, target - item.transform.position, error);
			if (!copy)
			{
				Check(false, "existing game object can be duplicated");
				return true;
			}
			if (wall)
			{
				copiedWall = copy->id;
			}
			if (table)
			{
				copiedTable = copy->id;
			}
			if (lamp)
			{
				copiedLamp = copy->id;
				copy->range = 720;
				copy->intensity = 1.25f;
			}
			if (crate)
			{
				copiedCrate = copy->id;
			}
			e.document.items.push_back(*copy);
		}
		const bool editedValid = prototype.ValidateContentPlay(error);
		Check(editedValid, "edited map with removed table/light and added objects validates");
		if (!error.empty())
		{
			std::printf("DETAIL %s\n", error.c_str());
		}
		if (!editedValid)
		{
			return true;
		}
		const auto untouched = prototype.player->GetPosition();
		prototype.RebuildContentPreview();
		Check(!copiedWall.empty() && e.proxies.contains(copiedWall) && e.proxies.at(copiedWall) != e.proxies.at(wallID), "existing wall copy has its own selectable editor object");
		int keyMarkers = 0, brassPreviews = 0, silverPreviews = 0;
		for (const ContentItem& item : e.document.items)
		{
			if (IsContentKey(item) && e.proxies.contains(item.id))
			{
				++keyMarkers;
			}
		}
		for (const auto& object : e.preview->GetGameObjects())
		{
			if (object->GetName() == "Storage brass key")
			{
				++brassPreviews;
			}
			if (object->GetName() == "Silver key")
			{
				++silverPreviews;
			}
		}
		Check(keyMarkers == 2 && brassPreviews == 1 && silverPreviews == 1, "both quest keys have selectable icon entries and exactly one preview assembly");
		Check((prototype.player->GetPosition() - untouched).Length() < 0.01f, "editing preview does not mutate the live player state");
		std::filesystem::path testPath;
		Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/real-gallery.scene.json", testPath);
		ContentDocument loaded;
		Check(SaveContentDocument(testPath, e.document, error) && LoadContentDocument(testPath, loaded, error) && EncodeContentDocument(loaded) == EncodeContentDocument(e.document), "real generated map saves and reloads every authoring item");
		e.history.Commit(original, e.document);
		Check(e.history.Undo(e.document) && EncodeContentDocument(e.document) == EncodeContentDocument(original), "real map Undo restores deleted content");
		Check(e.history.Redo(e.document), "real map Redo restores edited content");
		e.editing = false;
		e.testing = true;
		Check(prototype.ApplyContentScene(), "edited content applies to real prototype world");
		prototype.ResetRun(false);
		const auto& gateCollision = prototype.space.obstacles[prototype.doorObstacle];
		const auto gateBounds = prototype.layout.Door();
		Check((prototype.exitDoor->position - prototype.layout.doorPosition).Length() < 0.01f &&
			std::abs(prototype.layout.doorYaw - 90) < 0.01f &&
			(gateCollision.minimum - gateBounds.minimum).Length() < 1 &&
			(gateCollision.maximum - gateBounds.maximum).Length() < 1,
			"moving and rotating the door updates its real interaction and collision");
		const auto& gateVisuals = prototype.doorVisual->GetChildren();
		Check(std::any_of(gateVisuals.begin(), gateVisuals.end(), [](const GameObject* child)
			{ return child && child->GetName() == "Content visual"; }),
			"native scene plays with the replacement gate model");
		for (const auto& [cueId, path] : {
			std::pair{"door_open", "Game/Content/BabyDoll/Audio/Horror/gate_close_1.wav"},
			{"door_close", "Game/Content/BabyDoll/Audio/Horror/door_open_1.wav"}})
		{
			const auto clip = AssetManager::Get().LoadAudioClip(path);
			const auto cue = prototype.audio.cues.find(cueId);
			Check(clip && cue != prototype.audio.cues.end() && cue->second.replacement == clip &&
				prototype.audio.Play(cueId, prototype.layout.doorPosition), cueId);
		}
		Check(prototype.traversal->links.size() == 3 && std::abs(prototype.traversal->links[0].start.z - e.originalTraversal[0].start.z - 100) < 0.01f, "moved traversal link reaches actual gameplay");
		Check(prototype.exitGoalEnabled && std::abs(prototype.exitGoalTransform.position.z - 1450) < 0.01f, "moving elevator floor moves the real exit trigger");
		prototype.world->DestroyPendingGameObjects();
		Check((prototype.player->GetPosition() - Vector3{200, 0, -1100}).Length() < 0.01f && std::abs(prototype.player->GetYaw() - 45) < 0.01f, "new game uses authored player position and facing");
		Check(std::abs(prototype.brain->GetYaw() - 65) < 0.01f, "new game uses authored monster facing");
		Check((prototype.layout.keyPosition - Vector3{200, 0, -950}).Length() < 0.01f && prototype.FindObjectiveInteraction() == 1, "moved brass key updates the real pickup location");
		const Vector3 keyTestPlayer = prototype.player->GetPosition();
		prototype.player->Teleport({1850, 640, 850});
		prototype.UseHand(1);
		Check(prototype.inventory->Contains(2) && std::abs(prototype.silverKeyPosition.z - 900) < 0.01f, "moved silver key can be picked up at its authored location");
		prototype.inventory->Restore({});
		prototype.player->Teleport(keyTestPlayer);
		prototype.ApplyProgressVisuals();
		Check(prototype.deletedTables[0] && prototype.FindInteraction() < 0, "deleted hide table is excluded from interactions");
		Check(!prototype.space.obstacles[prototype.tables[0]->obstacleIndex].enabled, "deleted hide table removes gameplay collision");
		Check(!wallID.empty() && prototype.space.obstacles[obstacle].minimum.x < e.originalSpace.obstacles[obstacle].minimum.x - 50, "moving a map wall moves its gameplay collision");
		Check(prototype.deletedLamps[0] && prototype.lamps.size() > 10, "deleted and added lights retain safe runtime bindings");
		Check(!prototype.space.IsFree({2000, 0, -1600}, 30, 120), "newly added box blocks player and AI movement");
		Check(prototype.world->GetPhysicsScene().Update(0), "edited map respects actual Jolt body registration budget");
		Check(prototype.tables.size() == 3 && !prototype.deletedTables.back() && (prototype.tables.back()->center - Vector3{1700, 0, -1400}).Length() < 0.01f, "copy of a deleted original hiding table retains independent gameplay registration");
		const Vector3 savedPosition = prototype.player->GetPosition();
		prototype.player->Teleport({1700, 0, -1650});
		prototype.orbit->Reset({1700, 160, -1650}, 0, prototype.config);
		Check(prototype.FindInteraction() == 2, "duplicated hiding table can be selected by the real interaction query");
		prototype.player->Teleport(savedPosition);
		prototype.orbit->Reset(savedPosition + Vector3{0, 160, 0}, 45, prototype.config);
		bool wallVolume = false, lampClone = false, crateClone = false;
		for (const PrototypeObstacle& volume : prototype.space.obstacles)
		{
			if (volume.enabled && std::abs((volume.minimum.z + volume.maximum.z) * 0.5f - 5000) < 1)
			{
				wallVolume = true;
			}
		}
		for (const auto& object : prototype.world->GetGameObjects())
		{
			if (object->GetName() == "Gallery lamp copy")
			{
				std::vector<GameObject*> nodes{object.get()};
				for (std::size_t n = 0; n < nodes.size(); ++n)
				{
					const auto& children = nodes[n]->GetChildren();
					nodes.insert(nodes.end(), children.begin(), children.end());
					if (const auto* light = nodes[n]->GetComponent<PointLightComponent>())
					{
						lampClone = light->GetRange() == 720 && light->GetIntensity() == 1.25f && nodes[n]->GetComponent<ProximityLightComponent>() != nullptr;
					}
				}
			}
			if (object->GetName() == "Jolt crate copy")
			{
				crateClone = object->GetComponent<RigidBodyComponent>() && object->GetComponent<RigidBodyComponent>()->HasDynamicBody();
			}
		}
		Check(wallVolume, "duplicated wall has a separate gameplay collision volume at the pasted position");
		Check(lampClone, "duplicated fixture preserves its child light and proximity effect with independent parameters");
		Check(crateClone && prototype.physicsProps.GetCount() == 4, "duplicated physical crate participates in physics, reset and checkpoint registration");
		const auto* addedLight = prototype.lamps.back()->GetGameObject()->GetComponent<PointLightComponent>();
		Check(addedLight && addedLight->GetRange() == 500 && prototype.lamps.back()->GetBaseIntensity() == 2, "authored light range and intensity reach the real light component");
		prototype.paused = false;
		prototype.inspect = false;
		prototype.captured = true;
		prototype.UpdateContentAudio();
		const auto voice = e.sounds.find("integration-sound");
		Check(voice != e.sounds.end() && voice->second && prototype.gameAudio.IsSoundPlaying(*voice->second), "authored spatial WAV plays at runtime");
		prototype.paused = true;
		prototype.UpdateContentAudio();
		Check(e.sounds.empty(), "pausing stops authored spatial sound voices");
		prototype.captured = false;
		prototype.CheckContentCheckpoints();
		Check(prototype.checkpoint.tables.size() == 3 && prototype.checkpoint.props.size() == 4, "checkpoint captures the states of duplicated tables and physical props");
		prototype.checkpointWriter->Shutdown();
		prototype.checkpointWriter = std::make_unique<CheckpointWriter>();
		std::filesystem::path copiedCheckpointPath;
		Paths::GetAbsolutePath(prototype.CheckpointPath(), copiedCheckpointPath);
		PrototypeCheckpoint copiedCheckpoint;
		Check(ReadPrototypeCheckpoint(copiedCheckpointPath, copiedCheckpoint) && copiedCheckpoint.tables.size() == 3 && copiedCheckpoint.props.size() == 4, "checkpoint disk round trip preserves duplicated table and prop states");
		Check(prototype.checkpoint.checkpointID == "integration-checkpoint" && (prototype.checkpoint.playerPosition - Vector3{300, 0, -1100}).Length() < 0.1f, "checkpoint trigger saves authored respawn instead of entry position");
		Check(std::abs(prototype.checkpoint.facingYaw - 90) < 0.1f, "checkpoint saves authored respawn direction");
		const auto authored = EncodeContentDocument(e.document);
		prototype.player->Teleport({500, 0, -1000});
		prototype.RestoreCheckpoint();
		Check((prototype.player->GetPosition() - Vector3{300, 0, -1100}).Length() < 0.1f && std::abs(prototype.player->GetYaw() - 90) < 0.1f, "death recovery restores authored checkpoint position and direction");
		Check(EncodeContentDocument(e.document) == authored, "gameplay and checkpoint recovery do not change authoring data");
		authoredDocument = authored;
		return true;
	}
	void CheckReusableGameplay()
	{
		auto& e = *prototype.contentEditor;
		const auto kept = e.document;
		const auto defaults = e.original;
		prototype.OnShutdown();
		e.document = defaults;
		e.editing = false;
		e.testing = true;
		const std::string model = "Game/Content/BabyDoll/Geometry/Box.gltf";
		ContentItem key;
		key.id = "reuse:key3";
		key.name = "Reusable key 3";
		key.kind = ContentKind::Model;
		key.asset = model;
		key.behavior = ContentBehavior::Key;
		key.keyID = 3;
		key.transform.position = {-1900, 100, -1400};
		key.visualTransform.scale = {0.1f, 0.3f, 0.1f};
		e.document.items.push_back(key);
		key.id = "reuse:key4";
		key.name = "Reusable key 4";
		key.keyID = 4;
		key.transform.position.x = -1400;
		e.document.items.push_back(key);
		ContentItem door;
		door.id = "reuse:door3";
		door.name = "Reusable door 3";
		door.kind = ContentKind::Model;
		door.asset = model;
		door.behavior = ContentBehavior::Door;
		door.requiredKeyID = 3;
		door.collision = true;
		door.collisionOffset = {0, 100, 0};
		door.halfExtents = {100, 100, 15};
		door.visualTransform.position = {0, 100, 0};
		door.visualTransform.scale = {2, 2, 0.3f};
		door.transform.position = {-1900, 0, -900};
		e.document.items.push_back(door);
		std::filesystem::path prefabPath;
		Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/reusable-native.content.json", prefabPath);
		std::string prefabError;
		ContentItem reloadedDoor;
		const bool prefabReused = SaveContentPrefab(prefabPath, door, prefabError) && LoadContentPrefab(prefabPath, reloadedDoor, prefabError);
		Check(prefabReused, "native content prefab saves and reloads the complete modeled door recipe");
		if (prefabReused)
		{
			door = reloadedDoor;
		}
		door.transform.position = {-1400, 0, -900};
		door.id = "reuse:door4";
		door.name = "Reusable door 4";
		door.requiredKeyID = 4;
		door.transform.position.x = -1400;
		e.document.items.push_back(door);
		ContentItem hide;
		hide.id = "reuse:hide";
		hide.name = "Reusable hide";
		hide.kind = ContentKind::Model;
		hide.asset = model;
		hide.behavior = ContentBehavior::Hiding;
		hide.transform.position = {-1700, 0, -400};
		hide.collision = true;
		hide.halfExtents = {150, 80, 100};
		hide.collisionOffset = {0, 100, 0};
		hide.entryPoint = {0, 0, -220};
		hide.exitPoint = {0, 0, -250};
		hide.hidingUses = 3;
		e.document.items.push_back(hide);
		ContentItem passage;
		passage.id = "reuse:passage";
		passage.name = "Reusable passage";
		passage.kind = ContentKind::Box;
		passage.behavior = ContentBehavior::Passage;
		passage.passageKind = 1;
		passage.transform.position = {-1200, 0, 350};
		passage.exitPoint = {0, 0, 300};
		e.document.items.push_back(passage);
		for (auto& item : e.document.items)
		{
			if (IsContentKey(item) || IsContentDoor(item) || item.name == "Hide table")
			{
				item.visualAsset = model;
				item.visualTransform.scale = {0.3f, 0.3f, 0.3f};
			}
		}
		Check(prototype.OnInitialize(*activeEngine), "reusable scene initializes with multiple modeled keys doors hiding and passage");
		const auto reusableCount = std::count_if(e.gameplay.begin(), e.gameplay.end(), [](const auto& entry) { return entry.item.id.starts_with("reuse:"); });
		Check(!e.editing && reusableCount == 6 && prototype.tables.size() == 3 && prototype.traversal->links.size() == 4, "standalone model behaviors register independently of legacy map templates");
		if (e.editing || reusableCount != 6)
		{
			std::printf("DETAIL %s\n", e.status.c_str());
			prototype.OnShutdown();
			e.document = kept;
			e.editing = true;
			e.testing = false;
			prototype.OnInitialize(*activeEngine);
			return;
		}
		auto binding = [&](const std::string& id) -> ContentGameplayBinding&
		{ return *std::find_if(e.gameplay.begin(), e.gameplay.end(), [&](const auto& b)
							   { return b.item.id == id; }); };
		const auto face = [&](const Vector3& p)
		{prototype.player->SetMode(PlayerMode::Moving);prototype.player->Teleport(p);prototype.orbit->Reset(p+Vector3{0,160,0},0,prototype.config); };
		face({-1900, 0, -1500});
		prototype.UseHand(1);
		Check(prototype.inventory->Contains(3) && binding("reuse:key3").acquired && !binding("reuse:key4").acquired, "first custom key uses real input and only its own pickup state");
		face({-1400, 0, -1500});
		prototype.UseHand(1);
		Check(prototype.inventory->Contains(3) && !binding("reuse:key4").acquired, "a full slot leaves the second authored key in the world");
		face({-1400, 0, -1050});
		prototype.UseHand(1);
		Check(binding("reuse:door4").door->state.locked, "wrong key leaves the selected custom door locked");
		face({-1900, 0, -1050});
		prototype.UseHand(1);
		prototype.StepContentGameplay(0.6f);
		Check(binding("reuse:door3").door->IsPassable() && !prototype.inventory->Contains(3), "matching key opens the first door and frees the slot");
		face({-1400, 0, -1500});
		prototype.UseHand(1);
		face({-1400, 0, -1050});
		prototype.UseHand(1);
		prototype.StepContentGameplay(0.6f);
		Check(binding("reuse:door4").door->IsPassable() && !prototype.space.obstacles[binding("reuse:door4").obstacle].enabled, "the second matching key releases its door collision");
		const int hiding = binding("reuse:hide").table;
		face({-1700, 0, -620});
		prototype.Interact();
		Check(prototype.player->GetMode() == PlayerMode::Hidden && prototype.occupiedTable == hiding, "imported table model becomes a real hiding space through authored behavior");
		Vector3 exit;
		Check(prototype.tables[hiding]->FindExit(180, {-1000, 0, 0}, prototype.space, exit) && (exit - Vector3{-1700, 0, -650}).Length() < 0.01f, "authored hiding exit uses its local anchor and floor checks");
		face({-1200, 0, 350});
		const int link = prototype.traversal->Find(prototype.player->GetPosition(), 0, &prototype.space);
		Check(link == 3 && prototype.traversal->Begin(link, *prototype.player, prototype.config, &prototype.space), "model passage behavior registers a usable crawl traversal link");
		prototype.traversal->Reset();
		face({-1900, 0, -1050});
		prototype.tables[hiding]->Restore({2, false});
		prototype.SaveCheckpoint(false);
		const auto saved = prototype.checkpoint;
		std::filesystem::path path;
		Paths::GetAbsolutePath("Intermediate/BabyDoll/Tests/reusable-checkpoint.json", path);
		PrototypeCheckpoint disk;
		Check(WritePrototypeCheckpoint(path, saved) && ReadPrototypeCheckpoint(path, disk) && disk.gameplay.size() == e.gameplay.size()
			&& disk.hands == std::array<int, 2>{}, "disk checkpoint preserves all custom states and the empty slot after both keys are used");
		prototype.ResetRun(false);
		Check(!binding("reuse:key3").acquired && binding("reuse:door4").door->state.locked, "new run resets each authored pickup and door");
		std::filesystem::path livePath;
		Paths::GetAbsolutePath(prototype.CheckpointPath(), livePath);
		Check(WritePrototypeCheckpoint(livePath, disk) && prototype.LoadCheckpoint(), "normal checkpoint load validates and restores the reusable scene from disk");
		Check(binding("reuse:key3").acquired && binding("reuse:key4").acquired && binding("reuse:door3").door->IsPassable() && binding("reuse:door4").door->IsPassable() && !prototype.inventory->Contains(4) && prototype.tables[hiding]->GetRemainingUses() == 2, "checkpoint recovery restores independent keys doors inventory and hiding uses by placement ID");
		int replacements = 0;
		for (const auto& [id, rootID] : e.runtimeRoots)
		{
			if (auto* root = prototype.world->FindGameObject(rootID))
			{
				for (auto* child : root->GetChildren())
				{
					if (child->GetName() == "Content visual")
					{
						++replacements;
					}
				}
			}
		}
		Check(prototype.world->GetPhysicsScene().Update(0), "custom door and hiding collision shapes fit the real physics registration budget");
		prototype.tables[hiding]->Break();
		prototype.ApplyTableVisuals();
		prototype.StepContentGameplay(0);
		const auto* brokenRoot = prototype.world->FindGameObject(binding("reuse:hide").root);
		Check(!prototype.space.obstacles[binding("reuse:hide").obstacle].enabled && brokenRoot->GetComponent<TransformComponent>()->GetTransform().position.y < -10000, "broken reusable hiding space removes both gameplay collision and physical geometry from the room");
		Check(replacements >= 10, "replacement and imported models are separate visual children of gameplay roots");
		const auto board = std::find_if(e.gameplay.begin(), e.gameplay.end(), [](const auto& entry)
		{
			return entry.item.behavior == ContentBehavior::EvacuationMap && entry.item.transform.position.y < 300;
		});
		Check(board != e.gameplay.end(), "v3 evacuation map is registered from the scene document");
		if (board != e.gameplay.end())
		{
			const auto position = board->item.transform.position;
			face({position.x, 0, position.z - 100});
			prototype.UseHand(1);
			Check(prototype.evacuationMapOpen && prototype.paused, "T opens the selected evacuation map and pauses live gameplay");
		}
		prototype.OnShutdown();
		e.document = kept;
		e.editing = true;
		e.testing = false;
		Check(prototype.OnInitialize(*activeEngine), "return from reusable gameplay test preserves the user's editing document");
	}
	void OnUpdate(const InputState&, float) override
	{
		if (exportedGallery)
		{
			std::printf("Gallery export integration: %d failure(s)\n", failures);
			PostQuitMessage(failures ? 1 : 0);
			return;
		}
		++frame;
		if (frame == 3)
		{
			auto& e = *prototype.contentEditor;
			prototype.OnShutdown();
			e.editing = true;
			e.testing = false;
			Check(prototype.OnInitialize(*activeEngine), "Stop rebuilds a fresh editable prototype without stale pointers");
			const ContentDocument kept = e.document;
			for (auto& item : e.document.items)
			{
				if (IsContentDoor(item) || IsContentExit(item) || item.kind == ContentKind::MonsterStart || item.kind == ContentKind::Traversal)
				{
					item.enabled = false;
				}
			}
			Check(prototype.ApplyContentScene(), "deleted door exit monster and traversal layout applies");
			prototype.ResetRun(false);
			prototype.ApplyProgressVisuals();
			Check(!prototype.doorEnabled && !prototype.space.obstacles[prototype.doorObstacle].enabled && (!prototype.doorVisual->GetComponent<StaticMeshComponent>() || !prototype.doorVisual->GetComponent<StaticMeshComponent>()->GetStaticMesh()), "deleted door stays invisible and nonblocking after reset");
			Check(!prototype.exitGoalEnabled && !prototype.monsterPlaced && !prototype.aiEnabled && prototype.traversal->links.empty(), "deleted exit monster and traversal gameplay stay disabled");
			prototype.OnShutdown();
			e.document = kept;
			e.editing = true;
			e.testing = false;
			Check(prototype.OnInitialize(*activeEngine), "deleted gameplay assemblies can be restored to the editable scene");
			Check(EncodeContentDocument(e.document) == authoredDocument && !e.proxies.empty(), "Stop preserves scene edits and regenerates editable proxies");
			for (const ContentItem& item : e.document.items)
			{
				if (item.kind == ContentKind::PlayerStart)
				{
					e.Select(item.id);
				}
			}
		}
		if (frame == 3)
		{
			CheckReusableGameplay();
		}
		if (frame == 4)
		{
			auto& e = *prototype.contentEditor;
			int count = 0;
			e.Select("");
			for (const auto& item : e.document.items)
			{
				if (item.enabled && (item.name == "Gallery wall" || item.name == "Gallery lamp"))
				{
					e.Select(item.id, true);
					if (++count == 2)
					{
						break;
					}
				}
			}
			Check(e.SelectionSnapshot().size() == 2, "native editor shows a multiple selection with a shared move gizmo");
		}
		if (frame == 5)
		{
			auto& e = *prototype.contentEditor;
			ContentItem sample;
			sample.id = "gui:behavior";
			sample.name = "Reusable inspector preview";
			sample.kind = ContentKind::Model;
			sample.asset = "Game/Content/BabyDoll/Geometry/Box.gltf";
			sample.behavior = ContentBehavior::Hiding;
			sample.transform.position = {-1700, 0, -400};
			sample.collision = true;
			sample.collisionOffset = {0, 100, 0};
			sample.halfExtents = {150, 80, 100};
			sample.entryPoint = {0, 0, -220};
			e.document.items.push_back(sample);
			e.Select(sample.id);
			e.editPoint = 1;
			prototype.RebuildContentPreview();
		}
		if (frame == 6)
		{
			auto& e = *prototype.contentEditor;
			for (const auto& item : e.document.items)
			{
				if (item.kind == ContentKind::Ground && item.order > 0)
				{
					e.Select(item.id);
					break;
				}
			}
		}
		if (frame == 7)
		{
			auto& e = *prototype.contentEditor;
			const auto glass = std::find_if(e.document.items.begin(), e.document.items.end(), [](const auto& item)
				{ return item.behavior == ContentBehavior::GlassTile; });
			Check(glass != e.document.items.end(), "glass tile is selectable in the scene inspector");
			if (glass != e.document.items.end()) { e.Select(glass->id); }
		}
		if (frame == 8)
		{
			Check(editorGuiFrames >= 4, "scene editor GUI renders icons, inspector, bounds and selected transform gizmo");
			CheckNativeCharacterEditor();
			CheckIndependentSample();
			std::printf("Content scene integration: %d failure(s)\n", failures);
			PostQuitMessage(failures ? 1 : 0);
		}
	}
	std::optional<SceneRenderRequest> GetRenderRequest() { return prototype.GetRenderRequest(); }
	void OnGui() override
	{
		if (frame >= 3)
		{
			prototype.OnGui();
			++editorGuiFrames;
		}
	}

	void OnShutdown() noexcept override { prototype.OnShutdown(); }
};
