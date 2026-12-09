#include "InteractionVolumeVisualizer.h"
#include "InteractionVolumes.h"
#include "PrototypeMapComponent.h"
#include "TriggerAuthoring.h"
#include "ComponentVisualizer.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "GizmoDrawing.h"
#include "World.h"

bool RegisterInteractionVolumeVisualizer(ComponentVisualizerRegistry& registry)
{
	return registry.Register<PrototypePlacementComponent>({
		.showName="상호작용 박스",
		.drawLines=[](const Component& component,GizmoView view,VisualizerSelection)
		{
			const auto& p=static_cast<const PrototypePlacementComponent&>(component);
			if(!TriggerAuthoring::panelOpen||!TriggerAuthoring::show||!p.GetGameObject()||p.GetGameObject()->GetWorld().HasBegunPlay())return;
			auto item=p.Export();
			item.transform=p.GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform();
			if(!InteractionVolumes::IsTarget(item))return;
			const float y=item.transform.position.y;
			if((TriggerAuthoring::floorFilter==1&&y< -100)||(TriggerAuthoring::floorFilter==2&&y>= -100))return;
			view.color=IM_COL32(91,188,255,190);
			for(const auto& box:InteractionVolumes::Boxes(item))
			{
				auto transform=item.transform;
				transform.position=item.transform.ToMatrix().TransformPoint(box.center);
				DrawWorldBox(view,transform.ToMatrix(),box.half);
			}
		}});
}

