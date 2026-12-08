#pragma once

#include "HeartComponent.h"
#include "HideTableComponent.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "PrototypeInputAdapter.h"
#include "StitchBrainComponent.h"
#include "ProximityLightComponent.h"
#include "EscapeScenarioTests.h"
#include "CaughtCameraComponent.h"

#include "PoseAnimatorComponent.h"
#include "VoxelDollComponent.h"
#include "ChapterTests.h"
#include "BabyDollAudioTests.h"
#include "CheckpointWriterTests.h"
#include "SpatialAudioTests.h"
#include "ContentSceneTests.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Renderer/Material.h"
#include "Component/CameraComponent.h"

#include "Component/BoxColliderComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/EngineComponentTypes.h"
#include "Component/PointLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Prefab/Prefab.h"
#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Physics/CollisionProfile.h"
#include "Physics/JoltRuntime.h"
#include "Scene/SceneSnapshot.h"
#include "World.h"

#include <cstdio>
#include <functional>

namespace PrototypeTests
{
	int Run();
}
