#pragma once
#include "Renderer/Material.h"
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
	explicit PrototypeMapTests(const BabyDollOnlineLaunch& value, bool scenario = false);
	bool UsesGui() const noexcept override { return true; }
	static StaticMeshComponent *FirstMesh(GameObject &object);
	static void Check(bool value, const char *message);
	// Editor sound display: icon + rings on Map_Prototype and the sound kits,
	// built in an edit World; saving and reloading keeps the map valid.
	static void CheckSoundDisplay();
	bool OnInitialize(Engine &e) override;
	void OnUpdate(const InputState &, float) override;

	static void RunV4Checks(BabyDollApplication& app);

	void OnGui() override;
	void OnShutdown() noexcept override;
	static std::uint64_t HashImage(const std::byte* data, std::size_t size);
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
	EditorUndoRedo undoRedo;
	std::unique_ptr<EditorWorldSession> editor;
	EditorSelection selection;
	ObjectID playerID, wallID;
	int frame = 0, placements = 0;
	std::size_t original = 0;
	float frozen = 0;
};
