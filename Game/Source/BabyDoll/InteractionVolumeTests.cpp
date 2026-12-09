#include "InteractionVolumeTests.h"
#include "InteractionVolumes.h"
#include "InteractionAssist.h"
#include "Core/Math/EulerAngles.h"
#include <cstdio>
#include <stdexcept>

void RunInteractionVolumeTests()
{
	const auto check=[](bool ok,const char* text){std::printf("[%s] %s\n",ok?"PASS":"FAIL",text);if(!ok)throw std::runtime_error(text);};
	ContentItem i;
	i.behavior=ContentBehavior::Door;
	i.halfExtents={200,100,8};
	i.transform.position={400,0,100};
	for(float x:{-340.f,0.f,340.f})for(float z:{-150.f,0.f,150.f})
		check(InteractionVolumes::Contains(i,i.transform.position+Vector3{x,0,z}),"wide door uses edge reach on both sides");
	check(!InteractionVolumes::Contains(i,{751,0,100}),"outside door interaction box is excluded");
	i.interactionBoxCenter={20,40,-30};i.interactionBoxHalf={50,60,70};
	i.transform.scale={2,1,3};
	i.transform.rotation=Quaternion::CreateFromEulerAngles({0,37,0});
	for(float x:{-49.f,0.f,49.f})for(float z:{-69.f,0.f,69.f})
		check(InteractionVolumes::Contains(i,i.transform.ToMatrix().TransformPoint(i.interactionBoxCenter+Vector3{x,0,z})),"authored rotated scaled box accepts all internal positions");
	check(!InteractionVolumes::Contains(i,i.transform.ToMatrix().TransformPoint(i.interactionBoxCenter+Vector3{51,0,0})),"authored rotated box rejects outside position");
	GameplaySpace space;
	for(float yaw:{0.f,90.f,180.f,270.f})
	{
		auto forward=PrototypeMath::Direction(yaw);
		check(InteractionAssist::Score(space,{0,0,0},forward,{0,60,100},150,45,{}, {},120,true).has_value(),"inside box is usable from every camera yaw");
	}
	space.obstacles.push_back({{-100,0,40},{100,200,50},true,true});
	check(!InteractionAssist::Score(space,{0,0,0},{0,0,1},{0,100,100},150,45,{}, {},120,true),"box membership never bypasses intervening wall");
	i={};i.behavior=ContentBehavior::Passage;i.entryPoint={0,0,0};i.exitPoint={0,0,1000};
	check(InteractionVolumes::Contains(i,{0,0,-100})&&InteractionVolumes::Contains(i,{0,0,1100}),"both passage mouths have entry boxes");
	check(!InteractionVolumes::Contains(i,{0,0,500}),"passage middle is never an entry box");
}

