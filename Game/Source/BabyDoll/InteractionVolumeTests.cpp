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
	i={};i.behavior=ContentBehavior::Passage;i.entryPoint={0,0,0};i.exitPoint={0,0,1000};i.halfExtents={60,150,10};i.collisionOffset={0,0,500};
	const float m=InteractionVolumes::PassageMargin;
	check(InteractionVolumes::Boxes(i).size()==1,"passage has one trigger box around the whole passage");
	for(float z:{-m+1,0.f,500.f,1000.f,1000+m-1})for(float x:{-60-m+1,0.f,60+m-1})
		check(InteractionVolumes::Contains(i,{x,0,z}),"passage trigger covers both mouths, its body and the side margin");
	check(!InteractionVolumes::Contains(i,{60+m+1,0,500})&&!InteractionVolumes::Contains(i,{0,0,-m-1})&&!InteractionVolumes::Contains(i,{0,0,1000+m+1}),"passage trigger ends at its margin");
	i.transform.scale={1,1,2};
	check(InteractionVolumes::Contains(i,{0,0,-m+1})&&!InteractionVolumes::Contains(i,{0,0,-m-1}),"passage margin stays in world cm on a scaled placement");
	i.transform.scale={1,1,1};i.interactionBoxCenter={0,0,0};i.interactionBoxHalf={20,100,20};
	check(InteractionVolumes::Contains(i,{0,0,15})&&!InteractionVolumes::Contains(i,{0,0,500}),"an authored passage trigger replaces the automatic one");
}

