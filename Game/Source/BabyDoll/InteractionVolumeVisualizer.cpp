#include "InteractionVolumeVisualizer.h"
#include "ContentAuthoring.h"
#include "InteractionVolumes.h"
#include "InteractionTrigger.h"
#include "PrototypeMapComponent.h"
#include "TriggerAuthoring.h"
#include "ComponentVisualizer.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "GizmoDrawing.h"
#include "World.h"

#include <cstdio>
#include <utility>

namespace
{
	// Screen position of a world point, or nothing behind the camera.
	bool ToScreen(const GizmoView& view,const Vector3& p,ImVec2& out)
	{
		const auto& m=view.viewProjection.m;
		const float x=p.x*m[0][0]+p.y*m[1][0]+p.z*m[2][0]+m[3][0];
		const float y=p.x*m[0][1]+p.y*m[1][1]+p.z*m[2][1]+m[3][1];
		const float w=p.x*m[0][3]+p.y*m[1][3]+p.z*m[2][3]+m[3][3];
		if(w<=0.001f)return false;
		out={view.imageMin.x+(x/w+1.0f)*0.5f*view.imageSize.x,view.imageMin.y+(1.0f-y/w)*0.5f*view.imageSize.y};
		return true;
	}

	// One passage mouth: a player-sized ring, a short post and its field name.
	void DrawMouth(GizmoView view,const Vector3& at,ImU32 color,const char* label)
	{
		view.color=color;
		view.thickness=2.0f;
		DrawWorldCircle(view,at,{1,0,0},{0,0,1},28.0f);
		DrawWorldLine(view,at+Vector3{0,-40,0},at+Vector3{0,40,0});
		DrawWorldLine(view,at+Vector3{-12,0,0},at+Vector3{12,0,0});
		DrawWorldLine(view,at+Vector3{0,0,-12},at+Vector3{0,0,12});
		ImVec2 screen;
		if(view.drawList&&ToScreen(view,at+Vector3{0,48,0},screen))
		{
			const ImVec2 size=ImGui::CalcTextSize(label);
			const ImVec2 min{screen.x-size.x*0.5f-4,screen.y-size.y-2};
			view.drawList->AddRectFilled(min,{min.x+size.x+8,min.y+size.y+4},IM_COL32(0,0,0,170),3.0f);
			view.drawList->AddText({min.x+4,min.y+2},color,label);
		}
	}

	// Entry/exit points of a passage, drawn while it (or its prefab root) is selected.
	void DrawPassagePoints(const Component& component,GizmoView view,VisualizerSelection selection)
	{
		const auto& p=static_cast<const PrototypePlacementComponent&>(component);
		const auto* object=p.GetGameObject();
		if(selection==VisualizerSelection::None||!object||object->GetWorld().HasBegunPlay())return;
		const auto* transform=object->GetComponent<TransformComponent>();
		if(!transform)return;
		const Matrix4x4 world=transform->GetWorldTransform().ToMatrix();
		const Vector3 entry=world.TransformPoint(p.item.entryPoint);
		const Vector3 exit=world.TransformPoint(p.item.exitPoint);
		// Both ways are usable: a double-headed line from mouth to mouth.
		view.color=IM_COL32(255,255,255,200);
		view.thickness=1.5f;
		DrawWorldLine(view,entry,exit);
		const Vector3 along=exit-entry;
		if(along.Length()>1.0f)
		{
			const Vector3 d=along.Normalized();
			Vector3 side=d.Cross({0,1,0});
			if(side.Length()<0.01f)side={1,0,0};
			side=side.Normalized();
			for(const auto& [tip,back]:{std::pair{exit,d},std::pair{entry,d*-1.0f}})
			{
				DrawWorldLine(view,tip,tip-back*18.0f+side*9.0f);
				DrawWorldLine(view,tip,tip-back*18.0f-side*9.0f);
			}
		}
		char text[96];
		std::snprintf(text,sizeof(text),"입구 Entry Point (%.0f, %.0f, %.0f)",p.item.entryPoint.x,p.item.entryPoint.y,p.item.entryPoint.z);
		DrawMouth(view,entry,IM_COL32(90,230,120,255),text);
		std::snprintf(text,sizeof(text),"출구 Exit Point (%.0f, %.0f, %.0f)",p.item.exitPoint.x,p.item.exitPoint.y,p.item.exitPoint.z);
		DrawMouth(view,exit,IM_COL32(255,170,60,255),text);
	}
}

bool RegisterInteractionVolumeVisualizer(ComponentVisualizerRegistry& registry)
{
	if(!registry.Register<PassageContentComponent>({.showName="통로 입구/출구",.drawLines=DrawPassagePoints}))return false;
	return registry.Register<PrototypePlacementComponent>({
		.showName="상호작용 박스",
		.drawLines=[](const Component& component,GizmoView view,VisualizerSelection)
		{
			const auto& p=static_cast<const PrototypePlacementComponent&>(component);
			if(!TriggerAuthoring::panelOpen||!TriggerAuthoring::show||!p.GetGameObject()||p.GetGameObject()->GetWorld().HasBegunPlay())return;
			auto item=p.Export();
			item.transform=p.GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform();
			if(!InteractionVolumes::IsTarget(item))return;
			// An engine trigger collider is drawn by the engine's collider visualizer.
			if(InteractionTrigger::Find(*p.GetGameObject()))return;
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

