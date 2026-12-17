#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/LevelPrototypePresentation.h"
#include "BabyDoll/ProximityLightComponent.h"
#include "BabyDoll/PrototypeMapComponent.h"
#include "BabyDoll/GameRig.h"
#include "BabyDoll/SoundRingAppearanceComponent.h"
#include "BabyDoll/ObjectSoundAuthoring.h"
#include "BabyDoll/PatrolRouteAuthoring.h"
#include "BabyDoll/ThirdPersonCameraAuthoring.h"
#include "BabyDoll/HideTableStages.h"
#include "BabyDoll/LevelTransitionComponent.h"
#include "BabyDoll/FloorTransitionComponent.h"
#include "BabyDoll/CardReaderComponent.h"
#include "BabyDoll/CameraCeilingComponent.h"
#include "BabyDoll/PropAnimationComponent.h"
#include "BabyDoll/ConditionGlowComponent.h"
#include "BabyDoll/LightStageComponent.h"
#include "BabyDoll/NavGuidePointComponent.h"
#include "BabyDoll/EmergencyBeaconComponent.h"
#include "BabyDoll/ScreenVideoComponent.h"
#include "BabyDoll/SceneryCollision.h"

namespace GameLaunch
{
bool RegisterComponents(TypeRegistry<Component>& registry)
{
	return RegisterSoundRingAppearanceComponent(registry) && RegisterPrototypeLightType() && GameRig::Register(registry) && ThirdPersonCameraAuthoring::Register(registry) && ObjectSoundAuthoring::Register(registry) &&PatrolRouteAuthoring::Register(registry) && RegisterLevelPrototypePresentation(registry) && RegisterPrototypeMapComponents(registry) && HideTableStages::Register(registry) && LevelTransitionComponent::Register(registry) && FloorTransitionComponent::Register(registry) && CardReaderComponent::Register(registry) && CameraCeilingComponent::Register(registry) && PropAnimationComponent::Register(registry) && ScreenVideoComponent::Register(registry) && ConditionGlowComponent::Register(registry) && LightStageComponent::Register(registry) && NavGuidePointComponent::Register(registry) && EmergencyBeaconComponent::Register(registry) && SceneryCollision::Register();
}
}
