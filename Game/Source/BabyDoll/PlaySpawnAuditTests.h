#pragma once
#include "Reflection/TypeRegistry.h"
#include "Component/TransformComponent.h"
#include "EditorSelection.h"
#include "EditorViewport.h"
#include "EditorVisibility.h"
#include "EditorWorldSession.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "GameRig.h"
#include "VoxelDollComponent.h"
#include "Scene/LevelLoader.h"
#include "Scene/SceneSnapshot.h"
#include "WorldContext.h"
#include <cstdio>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <stdexcept>

// Measures how far Play is from "the Play World is the editor's copy of the
// Edit World". Lists every object/component that game code creates or destroys
// while preparing Play. --play-spawn-audit only reports; --play-spawn-strict
// fails when anything outside the allowlist is created or destroyed.
struct PlaySpawnAuditTests final : IApplication
{
	// mode 1 report, 2 strict, 3 bake: move actors that Play builds (GameRigComponent
	// roots) into the Edit World and save the map, so Play finds them placed.
	explicit PlaySpawnAuditTests(int mode) : strict(mode == 2), bake(mode == 3) {}
	bool UsesGui() const noexcept override { return true; }

	// Objects that may legitimately exist only at runtime. Starts empty: an
	// entry is added only by an explicit decision (e.g. one-shot SFX voices).
	static bool Allowed(const std::string& name)
	{
		static const std::vector<std::string> prefixes = {};
		for (const auto& p : prefixes)
			if (name.starts_with(p)) return true;
		return false;
	}

	static std::string TypeName(const Component& c)
	{
		const auto* t = TypeRegistry<Component>::Get().Find(c);
		return t ? t->name : std::string(typeid(c).name());
	}

	bool OnInitialize(Engine& e) override
	{
		engine = &e;
		PrototypeMap::host = &e;
		edit = &e.CreateWorldContext();
		play = &e.CreateWorldContext();
		editor = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
		auto hidden = std::make_unique<EditorViewport>(selection, visibility, 0);
		hidden->SetWorldContext(play);
		e.AddViewport(std::move(hidden));
		if (!pumpTarget.Initialize(L"PlaySpawnAudit.Target", 1, 1)) throw std::runtime_error("render target");
		auto viewport = std::make_unique<PrototypeMapViewport>();
		viewport->SetRenderTarget(&pumpTarget);
		e.AddViewport(std::move(viewport));
		std::filesystem::path path;
		if (!Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", path) || !editor->OpenLevel(path, selection))
			throw std::runtime_error("open Map_Prototype");
		for (const auto& o : edit->GetWorld()->GetGameObjects())
		{
			auto& types = authored[o->GetObjectID()];
			for (const auto& c : o->GetComponents()) types.insert(TypeName(*c));
			names[o->GetObjectID()] = o->GetName();
		}
		if (!editor->StartPlay(selection)) throw std::runtime_error("StartPlay");
		return true;
	}

	void OnUpdate(const InputState&, float) override
	{
		if (done) return;
		if (PrototypeMap::active) PrototypeMap::active->Prepare();
		if (++frame < 3 || !PrototypeMap::active || !PrototypeMap::active->IsReady())
		{
			if (frame > 600) throw std::runtime_error("Play did not become ready");
			return;
		}
		Report();
		if (bake) CaptureRigs();
		done = true;
		editor->StopPlay(selection);
		if (bake) SaveRigs();
		engine->RequestExit();
	}

	void Report()
	{
		std::map<std::string, int> created, destroyed, added, internal;
		std::unordered_set<ObjectID> seen;
		int createdCount = 0, destroyedCount = 0, componentCount = 0, disallowed = 0;
		for (const auto& o : play->GetWorld()->GetGameObjects())
		{
			if (o->IsPendingDestroy()) continue;
			const auto id = o->GetObjectID();
			seen.insert(id);
			const auto found = authored.find(id);
			if (found == authored.end())
			{
				++createdCount;
				++created[o->GetName() + (o->GetParent() ? "  <  " + o->GetParent()->GetName() : std::string())];
				if (!Allowed(o->GetName())) ++disallowed;
				continue;
			}
			for (const auto& c : o->GetComponents())
				if (!found->second.contains(TypeName(*c)))
				{
					// Unregistered components are internal runtime state (movement, AI,
					// door state): nothing a designer sees or edits. BoxCollider is the
					// trigger/probe sensor derived from the placement's halfExtents.
					const auto* type = TypeRegistry<Component>::Get().Find(*c);
					const bool editable = type && type->name != "BoxColliderComponent";
					if (editable) ++componentCount;
					++(editable ? added : internal)[TypeName(*c) + " on " + o->GetName()];
				}
		}
		for (const auto& [id, types] : authored)
			if (!seen.contains(id))
			{
				++destroyedCount;
				++destroyed[names[id]];
			}
		auto dump = [](const char* title, const std::map<std::string, int>& rows)
		{
			std::printf("== %s (%zu kinds)\n", title, rows.size());
			for (const auto& [name, count] : rows) std::printf("  %4d  %s\n", count, name.c_str());
		};
		dump("Created at Play", created);
		dump("Destroyed at Play", destroyed);
		dump("Editable components added at Play", added);
		dump("Internal runtime components (allowed)", internal);
		std::printf("[SUMMARY] authored=%zu created=%d destroyed=%d editableComponentsAdded=%d\n",
			authored.size(), createdCount, destroyedCount, componentCount);
		std::fflush(stdout);
		const bool clean = disallowed == 0 && destroyedCount == 0 && componentCount == 0;
		std::printf("[%s] Play World is the editor copy of the Edit World\n", clean ? "PASS" : (strict ? "FAIL" : "INFO"));
		std::fflush(stdout);
		if (strict && !clean) failed = true;
	}

	// Registered components with saved fields only: internal runtime components
	// (movement, AI, animators) are attached again by code at Play.
	static bool Bakeable(const TypeInfo<Component>& t)
	{
		static const std::set<std::string> skip = {"BoxColliderComponent", "CapsuleColliderComponent", "RigidBodyComponent",
			"KinematicCapsuleComponent", "PrefabInstanceComponent", "SceneCapture2DComponent"};
		return t.create && TypeRegistry<Component>::HasSavedField(t) && !skip.contains(t.name);
	}
	void CaptureNode(GameObject& o, std::vector<GameObjectSnapshot>& out)
	{
		GameObjectSnapshot node{.objectID = o.GetObjectID(), .name = o.GetName()};
		std::set<std::string> types;
		for (const auto& c : o.GetComponents())
		{
			const auto* t = TypeRegistry<Component>::Get().Find(*c);
			if (!t || !Bakeable(*t) || !types.insert(t->name).second) continue;
			ComponentSnapshot data{.typeName = t->name};
			bool ok = true;
			TypeRegistry<Component>::ForEachField(*t, [&](const FieldInfo<Component>& field) {
				if (!ok || field.isTransient) return;
				auto value = field.get(*c);
				if (!value) { ok = false; return; }
				data.fields.emplace_back(field.name, std::move(*value));
			});
			if (ok) node.components.push_back(std::move(data));
			else std::printf("[WARN] skipped %s on %s\n", t->name.c_str(), o.GetName().c_str());
		}
		for (auto* child : o.GetChildren())
			if (!child->IsPendingDestroy()) node.childObjectIDs.push_back(child->GetObjectID());
		out.push_back(std::move(node));
		for (auto* child : o.GetChildren())
			if (!child->IsPendingDestroy()) CaptureNode(*child, out);
	}
	void CaptureRigs()
	{
		// Bake the rest pose, never a frame of animation (a wake-up frame once
		// saved the player tilted 60 degrees as its base pose).
		for (const auto& o : play->GetWorld()->GetGameObjects())
			if (auto* doll = o->GetComponent<VoxelDollComponent>()) doll->RestoreAuthoredPose();
		for (const auto& o : play->GetWorld()->GetGameObjects())
			if (!o->IsPendingDestroy() && !o->GetParent() && o->GetComponent<GameRigComponent>() && !authored.contains(o->GetObjectID()))
			{
				std::printf("[BAKE] %s (%s)\n", o->GetName().c_str(), o->GetComponent<GameRigComponent>()->role.c_str());
				CaptureNode(*o, baked);
			}
		for (const auto& o : play->GetWorld()->GetGameObjects())
		{
			if (o->IsPendingDestroy()) continue;
			const auto id = o->GetObjectID();
			auto* parent = o->GetParent();
			// New part under a placed object (e.g. the player's Trigger probe).
			if (!authored.contains(id) && parent && authored.contains(parent->GetObjectID()))
			{
				std::printf("[BAKE] part %s under %s\n", o->GetName().c_str(), parent->GetName().c_str());
				const auto first = baked.size();
				CaptureNode(*o, baked);
				attachTo[baked[first].objectID] = parent->GetObjectID();
				continue;
			}
			// Saveable component that Play attached to a placed object (e.g. its light).
			if (const auto found = authored.find(id); found != authored.end())
			{
				std::vector<GameObjectSnapshot> one;
				CaptureNode(*o, one);
				for (auto& data : one.front().components)
					if (!found->second.contains(data.typeName)) addedComponents.push_back({id, std::move(data)});
			}
		}
	}
	void SaveRigs()
	{
		int addedCount = 0;
		for (const auto& [id, data] : addedComponents)
			if (auto* object = edit->GetWorld()->FindGameObject(id))
				if (const auto* type = TypeRegistry<Component>::Get().FindByName(data.typeName); type && type->create)
				{
					auto* component = object->AddComponent(type->create());
					for (const auto& [name, value] : data.fields)
						if (const auto* field = TypeRegistry<Component>::FindField(*type, name)) (void)field->set(*component, value);
					++addedCount;
				}
		std::printf("[BAKE] %d components saved onto placed objects\n", addedCount);
		if (baked.empty() && addedCount == 0) { std::printf("[BAKE] nothing to bake\n"); return; }
		std::unordered_map<ObjectID, ObjectID> fresh;
		for (const auto& n : baked) fresh[n.objectID] = ObjectID::Generate();
		ReplaceObjectIDs(baked, fresh);
		for (auto& n : baked) n.folderPath = "Actors";
		std::vector<GameObject*> createdObjects;
		if (!baked.empty() && !RestoreGameObjects(baked, *edit->GetWorld(), SnapshotReferenceScope::RestoredObjects, createdObjects))
		{ std::printf("[FAIL] restore baked actors\n"); failed = true; return; }
		for (const auto& [oldID, parentID] : attachTo)
			if (auto* part = edit->GetWorld()->FindGameObject(fresh.at(oldID)))
				if (auto* parent = edit->GetWorld()->FindGameObject(parentID)) { (void)part->SetParent(parent); (void)part->SetFolderPath(""); }
		std::filesystem::path path;
		if (!Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", path) || !::SaveLevel(path, *edit->GetWorld()))
		{ std::printf("[FAIL] save map\n"); failed = true; return; }
		std::printf("[PASS] baked %zu objects into Map_Prototype\n", createdObjects.size());
	}

	void OnShutdown() noexcept override
	{
		if (failed) std::exit(1);
	}

	bool strict = false, bake = false, done = false, failed = false;
	std::vector<GameObjectSnapshot> baked;
	std::unordered_map<ObjectID, ObjectID> attachTo;
	std::vector<std::pair<ObjectID, ComponentSnapshot>> addedComponents;
	int frame = 0;
	Engine* engine = nullptr;
	WorldContext* edit = nullptr;
	WorldContext* play = nullptr;
	EditorUndoRedo undoRedo;
	std::unique_ptr<EditorWorldSession> editor;
	EditorSelection selection;
	EditorVisibility visibility;
	TextureRenderTarget2D pumpTarget;
	std::unordered_map<ObjectID, std::set<std::string>> authored;
	std::unordered_map<ObjectID, std::string> names;
};
