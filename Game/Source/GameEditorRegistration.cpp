#include "GameLaunch.h"
#include "EditorExtensionRegistry.h"
#include "BabyDoll/HidingAuthoring.h"
#include "BabyDoll/InteractionVolumeVisualizer.h"
#include "BabyDoll/TriggerAuthoring.h"

namespace GameLaunch
{
bool RegisterEditorExtensions(EditorExtensionRegistry& registry)
{
	return RegisterInteractionVolumeVisualizer(registry.GetVisualizers()) && registry.AddEditingPanel(&TriggerAuthoring::DrawPanel) && registry.AddEditingPanel(&HidingAuthoring::DrawPanel);
}
}
