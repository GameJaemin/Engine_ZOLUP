#pragma once

#include "AssetManager.h"
#include "Component/BoxColliderComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Prefab/Prefab.h"
#include "World.h"
#include "Core/Math/EulerAngles.h"
#include "Physics/CollisionProfile.h"
#include "VoxelDollComponent.h"
#include "LevelCollisionComponents.h"

#include <cmath>
#include <vector>

namespace LevelCharacterAuthoring
{
 inline bool (*setupPlayer)(GameObject&,float,float)=nullptr;
}

// Content authoring components. They bind the existing prototype visuals and dimensions;
// cooperative input and Stitch AI remain owned by the BabyDoll game session.
class BabyDollCharacterComponent : public Component
{
public:
	float GetHeight() const { return height; }
	bool SetHeight(float value) { if (!std::isfinite(value) || value <= 0 || value > 1000) return false; height=value; ApplyDimensions(); return true; }
	float GetRadius() const { return radius; }
	bool SetRadius(float value) { if (!std::isfinite(value) || value <= 0 || value > 500) return false; radius=value; ApplyDimensions(); return true; }
	float GetSourceHeight() const { return sourceHeight; }
	bool SetSourceHeight(float value) { if (!std::isfinite(value) || value <= 0) return false; sourceHeight=value; ApplyDimensions(); return true; }
	float GetSourceFloor() const { return sourceFloor; }
	bool SetSourceFloor(float value) { if (!std::isfinite(value)) return false; sourceFloor=value; ApplyDimensions(); return true; }
	const TransformComponent* GetVisualRoot() const
	{
		if (!GetGameObject() || !visualID.IsValid()) return nullptr;
		auto* found=GetGameObject()->GetWorld().FindGameObject(visualID);
		return found ? found->GetComponent<TransformComponent>() : nullptr;
	}
	void SetVisualRoot(const TransformComponent* value)
	{
		visualID=value ? value->GetGameObject()->GetObjectID() : ObjectID{};
		ApplyDimensions();
	}
	bool GetBuildPrototype() const { return false; }
	bool SetBuildPrototype(bool build)
	{
		if (!build) return true;
		if (!GetGameObject()) return false;
		if(GetGameObject()->GetWorld().HasBegunPlay())return false;
		if(IsEnemy())EnsureEnemyCollision();
		if(GetVisualRoot())return IsEnemy()||!LevelCharacterAuthoring::setupPlayer||LevelCharacterAuthoring::setupPlayer(*GetGameObject(),height,radius);
		const std::vector<const char*> player{"Body","Head","LeftArm","RightArm","LeftLeg","RightLeg"};
		const std::vector<const char*> enemy{"StitchTorsoLeft","StitchTorsoRight","StitchHeadLeft","StitchHeadRight","LeftArm","RightArm","LeftLeg","RightLeg"};
		const auto& names=IsEnemy() ? enemy : player;
		std::vector<std::shared_ptr<const Model>> models;
		for (const auto* name : names)
		{
			auto model=AssetManager::Get().LoadModel(std::string("Game/Content/BabyDoll/VoxelDoll/")+name+".gltf");
			if (!model) return false;
			models.push_back(std::move(model));
		}
		auto& world=GetGameObject()->GetWorld();
		auto* visual=world.CreateGameObject(std::string("Prototype visual"),{});
		if (!visual || !visual->SetParent(GetGameObject())) return false;
		const Vector3 origins[]{{0,60,0},{0,92,0},{-31,76,0},{31,76,0},{-13,28,0},{13,28,0}};
		std::array<const TransformComponent*,6> playerParts{};
		for (std::size_t i=0;i<models.size();++i)
		{
			Transform pose;
			if (!IsEnemy()) pose.position=origins[i];
			else if (i>=4)
			{
				const float side=i%2==0 ? -1.0f : 1.0f;
				const bool arm=i<6;
				pose.position={side*(arm?94.0f:38.0f),arm?185.0f:78.0f,0};
				pose.scale={2.7f,2.7f,2.7f};
				pose.rotation=Quaternion::CreateFromEulerAngles({0,0,arm?side*10.0f:0});
			}
			auto* part=InstantiateModel(world,models[i],{},{std::string(names[i]),pose});
			if (!part || !part->SetParent(visual)) { world.DestroyGameObject(visual); return false; }
			if(!IsEnemy())playerParts[i]=part->GetComponent<TransformComponent>();
		}
		SetVisualRoot(visual->GetComponent<TransformComponent>());
		if(!IsEnemy()){auto* doll=static_cast<VoxelDollComponent*>(visual->AddComponent(std::make_unique<VoxelDollComponent>()));doll->SetBody(playerParts[0]);doll->SetHead(playerParts[1]);doll->SetLeftArm(playerParts[2]);doll->SetRightArm(playerParts[3]);doll->SetLeftLeg(playerParts[4]);doll->SetRightLeg(playerParts[5]);}
		return IsEnemy()||!LevelCharacterAuthoring::setupPlayer||LevelCharacterAuthoring::setupPlayer(*GetGameObject(),height,radius);
	}
	void BeginPlay() override { Component::BeginPlay(); ApplyDimensions(); }

protected:
	virtual bool IsEnemy() const { return false; }
	float height=120, radius=30, sourceHeight=124, sourceFloor=0;

private:
	void EnsureEnemyCollision()
	{
		auto* actor=GetGameObject();
		if(!actor->GetComponent<BoxColliderComponent>()){auto* box=static_cast<BoxColliderComponent*>(actor->AddComponent(std::make_unique<BoxColliderComponent>()));(void)box->SetCollisionPreset("BlockAllDynamic");}
		if(!actor->GetComponent<LevelCollisionBoxComponent>())actor->AddComponent(std::make_unique<LevelCollisionBoxComponent>());
		ApplyDimensions();
	}
	void ApplyDimensions()
	{
		auto* visualObject=GetGameObject() && visualID.IsValid() ? GetGameObject()->GetWorld().FindGameObject(visualID) : nullptr;
		if (auto* visual=visualObject ? visualObject->GetComponent<TransformComponent>() : nullptr)
		{
			const float scale=height/sourceHeight;
			visual->SetScale({scale,scale,scale});
			visual->SetPosition({0,-sourceFloor*scale,0});
		}
		if (GetGameObject()) if (auto* collider=GetGameObject()->GetComponent<BoxColliderComponent>())
		{
			(void)collider->SetLocalCenter({0,height*0.5f,0});
			(void)collider->SetLocalHalfExtents({radius,height*0.5f,radius});
		}
		if(GetGameObject())if(auto* body=GetGameObject()->GetComponent<LevelWalkBodyComponent>()){body->SetHeight(height);body->SetRadius(radius);body->SetEyeHeight(height*(110.0f/120.0f));}
		if(IsEnemy()&&GetGameObject())if(auto* box=GetGameObject()->GetComponent<LevelCollisionBoxComponent>()){box->SetLocalCenter({0,height*.5f,0});box->SetHalfExtents({radius,height*.5f,radius});}
	}
	ObjectID visualID;
};

class BabyDollEnemyComponent final : public BabyDollCharacterComponent
{
public:
	BabyDollEnemyComponent() { height=300; radius=50; sourceHeight=329.6f; sourceFloor=2.4f; }
protected:
	bool IsEnemy() const override { return true; }
};

inline bool RegisterLevelCharacterComponents(ComponentTypeRegistry& registry)
{
	auto& collision=CollisionProfile::Get();
	if (!collision.FindPreset("BabyDollCharacter") && !collision.DefinePreset({"BabyDollCharacter",CollisionChannel::Pawn,{}})) return false;
	if (!collision.FindPreset("BabyDollEnemy") && !collision.DefinePreset({"BabyDollEnemy",CollisionChannel::Pawn,{}})) return false;
	if (!registry.Register<BabyDollCharacterComponent,Component>("BabyDollCharacterComponent")) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("heightCm",&BabyDollCharacterComponent::GetHeight,&BabyDollCharacterComponent::SetHeight,{.displayName="Height (cm)",.dragSpeed=1,.minValue=1,.maxValue=1000})) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("radiusCm",&BabyDollCharacterComponent::GetRadius,&BabyDollCharacterComponent::SetRadius,{.displayName="Collision radius (cm)",.dragSpeed=1,.minValue=1,.maxValue=500})) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("sourceHeightCm",&BabyDollCharacterComponent::GetSourceHeight,&BabyDollCharacterComponent::SetSourceHeight,{.visibility=ComponentFieldVisibility::ReadOnly})) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("sourceFloorCm",&BabyDollCharacterComponent::GetSourceFloor,&BabyDollCharacterComponent::SetSourceFloor,{.visibility=ComponentFieldVisibility::ReadOnly})) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("visualRoot",&BabyDollCharacterComponent::GetVisualRoot,&BabyDollCharacterComponent::SetVisualRoot)) return false;
	if (!registry.AddField<BabyDollCharacterComponent>("buildPrototypeVisual",&BabyDollCharacterComponent::GetBuildPrototype,&BabyDollCharacterComponent::SetBuildPrototype,{.displayName="Build prototype visual"})) return false;
	return registry.Register<BabyDollEnemyComponent,BabyDollCharacterComponent>("BabyDollEnemyComponent")!=nullptr;
}
