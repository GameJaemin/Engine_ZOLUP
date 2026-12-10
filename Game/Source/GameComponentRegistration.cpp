#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/LevelCharacterComponents.h"
#include "BabyDoll/LevelEditorPlayComponent.h"
#include "BabyDoll/LevelPrototypePresentation.h"
#include "BabyDoll/ProximityLightComponent.h"
#include "BabyDoll/SoundAuthoring.h"
#include "BabyDoll/PrototypeMapComponent.h"
#include "BabyDoll/GameRig.h"
#include "BabyDoll/SoundRingAppearanceComponent.h"
#include "BabyDoll/ObjectSoundAuthoring.h"
#include "BabyDoll/PatrolRouteAuthoring.h"
#include "BabyDoll/ThirdPersonCameraAuthoring.h"
#include "BabyDoll/HideTableStages.h"
#include "BabyDoll/LevelTransitionComponent.h"
#include "BabyDoll/CardReaderComponent.h"
#include "BabyDoll/CameraCeilingComponent.h"

namespace GameLaunch
{
bool RegisterComponents(TypeRegistry<Component>& registry)
{
	return RegisterSoundRingAppearanceComponent(registry) && RegisterPrototypeLightType() && GameRig::Register(registry) && ThirdPersonCameraAuthoring::Register(registry) && ObjectSoundAuthoring::Register(registry) && SoundAuthoring::Register(registry) && PatrolRouteAuthoring::Register(registry) && RegisterLevelCharacterComponents(registry) && RegisterLevelCollisionComponents(registry) && RegisterLevelPrototypePresentation(registry) && RegisterLevelEditorPlayComponent(registry) && RegisterPrototypeMapComponents(registry) && HideTableStages::Register(registry) && LevelTransitionComponent::Register(registry) && CardReaderComponent::Register(registry) && CameraCeilingComponent::Register(registry);
}
}
