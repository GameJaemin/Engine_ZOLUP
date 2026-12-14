#include "InteractionVolumeVisualizer.h"
#include "ContentAuthoring.h"
#include "HidingAuthoring.h"
#include "InteractionVolumes.h"
#include "InteractionTrigger.h"
#include "PatrolRouteAuthoring.h"
#include "PrototypeMapComponent.h"
#include "SoundAuthoring.h"
#include "TriggerAuthoring.h"
#include "ComponentVisualizer.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "GizmoDrawing.h"
#include "World.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
		if(label&&*label&&view.drawList&&ToScreen(view,at+Vector3{0,48,0},screen))
		{
			const ImVec2 size=ImGui::CalcTextSize(label);
			// Label box padding is in 100% pixels, scaled by the monitor DPI like the text.
			const float s=view.pixelScale;
			const ImVec2 min{screen.x-size.x*0.5f-4*s,screen.y-size.y-2*s};
			view.drawList->AddRectFilled(min,{min.x+size.x+8*s,min.y+size.y+4*s},IM_COL32(0,0,0,170),3.0f*s);
			view.drawList->AddText({min.x+4*s,min.y+2*s},color,label);
		}
	}

	// Entry/exit points of a passage, drawn while it (or its prefab root) is selected.
	void DrawPassagePoints(const Component& component,GizmoView view,VisualizerSelection selection)
	{
		const auto& p=static_cast<const PrototypePlacementComponent&>(component);
		const auto* object=p.GetGameObject();
		if(selection==VisualizerSelection::None||!object||!object->GetWorld().IsEditorWorld())return;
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

	// Icon color of a hiding marker for the state Refresh chose (same meaning as the old 3D marker materials).
	ImU32 HidingMarkerColor(int kind,std::string_view state)
	{
		if(state=="Disabled")return IM_COL32(150,150,150,255);
		if(state=="Blocked")return IM_COL32(255,80,80,255);
		if(state=="Alternative")return IM_COL32(255,215,70,255);
		if(kind==1)return IM_COL32(110,180,255,255);
		return kind==0?IM_COL32(90,230,120,255):IM_COL32(255,170,60,255);
	}

	const char* HidingMarkerStateText(std::string_view state)
	{
		if(state=="Disabled")return " · 사용 안 함";
		if(state=="Blocked")return " · 막힘";
		if(state=="Alternative")return " · 대체 탈출";
		return "";
	}

	// One arrow per turned-on direction around an entry / exit marker. Same axes as the game
	// (HideTableComponent): front = from the hiding point toward this marker, then right, back, left.
	void DrawHidingDirections(const PrototypeHidingAnchorComponent& a,GizmoView view,const Vector3& at)
	{
		if(a.kind!=0&&a.kind!=2)return;
		const auto* placement=a.Placement();
		const auto* root=a.Root();
		const auto* rootTransform=root?root->GetComponent<TransformComponent>():nullptr;
		if(!placement||!rootTransform)return;
		const Vector3 hide=rootTransform->GetWorldMatrix().TransformPoint(HidingAuthoring::Point(*placement,1));
		Vector3 axis{at.x-hide.x,0,at.z-hide.z};
		if(axis.Length()<.01f)axis=rootTransform->GetWorldMatrix().TransformPoint({0,0,1})-rootTransform->GetWorldPosition();
		axis.y=0;
		if(axis.Length()<.01f)axis={0,0,1};
		axis=axis.Normalized();
		const int mask=HidingAuthoring::MarkerMask(placement->item,a.kind)&15;
		const Vector3 directions[4]={axis,{axis.z,0,-axis.x},axis*-1.0f,{-axis.z,0,axis.x}};
		view.thickness=2.5f;
		for(int d=0;d<4;++d)
		{
			if(!(mask&(1<<d)))continue;
			const Vector3 dir=directions[d];
			const Vector3 side{dir.z,0,-dir.x};
			const Vector3 base=at+dir*34.0f;
			const Vector3 tip=at+dir*72.0f;
			DrawWorldLine(view,base,tip);
			DrawWorldLine(view,tip,tip-dir*14.0f+side*9.0f);
			DrawWorldLine(view,tip,tip-dir*14.0f-side*9.0f);
		}
	}

	// Hiding spot entry / hide / exit markers, drawn like passage mouths. The name shows while selected.
	void DrawHidingMarker(const Component& component,GizmoView view,VisualizerSelection selection)
	{
		const auto& a=static_cast<const PrototypeHidingAnchorComponent&>(component);
		const auto* object=a.GetGameObject();
		if(!a.markerState||!object||!object->GetWorld().IsEditorWorld())return;
		const auto* transform=object->GetComponent<TransformComponent>();
		if(!transform)return;
		const Vector3 at=transform->GetWorldPosition();
		const Vector3 local=a.Position();
		const ImU32 color=HidingMarkerColor(a.kind,a.markerState);
		view.color=color;
		DrawHidingDirections(a,view,at);
		const char* name=a.kind==0?"진입 Entry Point":a.kind==1?"숨는 위치 Hide Point":"탈출 Exit Point";
		// Turned-on directions in words, e.g. " · 앞/뒤" (entry and exit markers only).
		std::string directions;
		if(a.kind!=1)
			if(const auto* placement=a.Placement())
			{
				const int mask=HidingAuthoring::MarkerMask(placement->item,a.kind)&15;
				for(int d=0;d<4;++d)
					if(mask&(1<<d))directions+=std::string(directions.empty()?" · ":"/")+HidingAuthoring::DirectionLabel(d);
			}
		char text[192];
		std::snprintf(text,sizeof(text),"%s (%.0f, %.0f, %.0f)%s%s",name,local.x,local.y,local.z,directions.c_str(),HidingMarkerStateText(a.markerState));
		DrawMouth(view,at,color,selection==VisualizerSelection::None?"":text);
	}

	// Clickable viewport icon of a placed sound: the stock speaker shape (EditorComponentVisualizers.cpp).
	void DrawSoundIcon(ImDrawList& drawList,const ImVec2& center,ImU32 color,float scale)
	{
		const float x=center.x,y=center.y,s=scale;
		drawList.AddRectFilled({x-6.0f*s,y-3.0f*s},{x-2.0f*s,y+3.0f*s},color);
		drawList.AddQuadFilled({x-2.0f*s,y-3.0f*s},{x+4.0f*s,y-7.0f*s},{x+4.0f*s,y+7.0f*s},{x-2.0f*s,y+3.0f*s},color);
	}

	// Range circles of a placed sound in its object's XZ plane (see SoundAuthoring.h).
	// Drawn only while that sound object is selected, like light ranges.
	void DrawSoundRanges(const Component& source,GizmoView view,VisualizerSelection selection)
	{
		const GameObject* object=source.GetGameObject();
		if(selection!=VisualizerSelection::Selected||!object||!object->GetWorld().IsEditorWorld())return;
		const auto* transform=object->GetComponent<TransformComponent>();
		if(!transform)return;
		const SoundAuthoring::Ranges ranges=SoundAuthoring::RangesOf(source);
		const Vector3 center=transform->GetWorldPosition();
		view.thickness=2.0f;
		if(ranges.hearing>0)
		{
			view.color=IM_COL32(255,31,20,255);
			DrawWorldCircle(view,center,{1,0,0},{0,0,1},ranges.hearing);
		}
		if(ranges.audible>0)
		{
			view.color=IM_COL32(26,179,255,255);
			DrawWorldCircle(view,center,{1,0,0},{0,0,1},ranges.audible);
		}
	}

	// Clickable viewport icon of a hiding marker: a small ring with a post.
	void DrawHidingMarkerIcon(ImDrawList& drawList,const ImVec2& center,ImU32 color,float scale)
	{
		drawList.AddCircle(center,6.0f*scale,color,16,1.5f*scale);
		drawList.AddLine({center.x,center.y-9.0f*scale},{center.x,center.y+9.0f*scale},color,1.5f*scale);
	}

	// Clickable viewport icon of a trigger: a small square.
	void DrawTriggerIcon(ImDrawList& drawList,const ImVec2& center,ImU32 color,float scale)
	{
		drawList.AddRect({center.x-6.0f*scale,center.y-6.0f*scale},{center.x+6.0f*scale,center.y+6.0f*scale},color,0.0f,0,1.5f*scale);
	}

	// Clickable viewport icon of a patrol point: a pin (round head on a short stem).
	void DrawPatrolPointIcon(ImDrawList& drawList,const ImVec2& center,ImU32 color,float scale)
	{
		drawList.AddCircle({center.x,center.y-4.0f*scale},5.0f*scale,color,16,1.5f*scale);
		drawList.AddLine({center.x,center.y+1.0f*scale},{center.x,center.y+9.0f*scale},color,1.5f*scale);
	}

	// Every point of the route gets the pin icon: the same children the game walks (Points).
	void PatrolPointTargets(const Component& component,std::vector<const GameObject*>& outTargets)
	{
		for(const GameObject* point:PatrolRouteAuthoring::Points(static_cast<const PatrolRouteComponent&>(component)))
			outTargets.push_back(point);
	}

	// A post on every point (first red, others orange, like the old pins) and the path in
	// visiting order, closed back to the first point as Stitch walks it. Thicker while selected.
	void DrawPatrolRoute(const Component& component,GizmoView view,VisualizerSelection selection)
	{
		const auto& route=static_cast<const PatrolRouteComponent&>(component);
		const auto* object=route.GetGameObject();
		if(!object||!object->GetWorld().IsEditorWorld())return;
		const auto points=PatrolRouteAuthoring::Points(route);
		view.thickness=selection==VisualizerSelection::Selected?3.0f:1.5f;
		for(std::size_t n=0;n<points.size();++n)
		{
			const Vector3 at=points[n]->GetComponent<TransformComponent>()->GetWorldPosition();
			view.color=n==0?IM_COL32(255,31,26,255):IM_COL32(255,115,26,255);
			DrawWorldLine(view,at,at+Vector3{0,150,0});
			if(points.size()<2)continue;
			const Vector3 next=points[(n+1)%points.size()]->GetComponent<TransformComponent>()->GetWorldPosition();
			view.color=IM_COL32(255,115,26,200);
			DrawWorldLine(view,at,next);
		}
	}

	// Trigger box: green enter area, orange event trigger, grey disabled. Thicker while selected.
	void DrawTriggerBox(const Component& component,GizmoView view,VisualizerSelection selection)
	{
		const auto& trigger=static_cast<const PrototypeTriggerVolumeComponent&>(component);
		if(!trigger.Shown())return;
		const ContentItem* item=trigger.Item();
		const auto* transform=trigger.GetGameObject()->GetComponent<TransformComponent>();
		if(!item||!transform)return;
		view.color=!item->enabled?IM_COL32(102,102,102,255)
			:item->triggerEvent=="enter"?IM_COL32(38,255,166,255)
			:IM_COL32(255,166,31,255);
		view.thickness=selection==VisualizerSelection::Selected?3.0f:1.5f;
		DrawWorldBox(view,transform->GetWorldMatrix(),item->halfExtents);
	}
}

bool RegisterInteractionVolumeVisualizer(ComponentVisualizerRegistry& registry)
{
	if(!registry.Register<PassageContentComponent>({.showName="통로 입구/출구",.showCategory="Game",.drawLines=DrawPassagePoints}))return false;
	if(!registry.Register<ObjectSoundEventComponent>({.showName="소리 반경",.showCategory="Game",.drawIcon=DrawSoundIcon,.drawLines=DrawSoundRanges}))return false;
	if(!registry.Register<SoundEmitterContentComponent>({.showName="소리 반경",.showCategory="Game",.drawIcon=DrawSoundIcon,.drawLines=DrawSoundRanges}))return false;
	if(!registry.Register<PrototypeTriggerVolumeComponent>({.showName="트리거 영역",.showCategory="Game",.drawIcon=DrawTriggerIcon,.drawLines=DrawTriggerBox}))return false;
	if(!registry.Register<PrototypeHidingAnchorComponent>({.showName="은신 진입/숨기/탈출",.showCategory="Game",.drawIcon=DrawHidingMarkerIcon,.drawLines=DrawHidingMarker}))return false;
	if(!registry.Register<PatrolRouteComponent>({.showName="순찰 경로",.showCategory="Game",.drawIcon=DrawPatrolPointIcon,.iconTargets=PatrolPointTargets,.drawLines=DrawPatrolRoute}))return false;
	return registry.Register<PrototypePlacementComponent>({
		.showName="상호작용 박스",
		.showCategory="Game",
		.drawLines=[](const Component& component,GizmoView view,VisualizerSelection)
		{
			const auto& p=static_cast<const PrototypePlacementComponent&>(component);
			if(!TriggerAuthoring::panelOpen||!TriggerAuthoring::show||!p.GetGameObject()||!p.GetGameObject()->GetWorld().IsEditorWorld())return;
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

