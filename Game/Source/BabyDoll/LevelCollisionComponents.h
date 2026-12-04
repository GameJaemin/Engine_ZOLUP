#pragma once

#include "Component/ComponentTypeRegistry.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "World.h"
#include "GameplaySpace.h"
#include <cmath>
#include <map>
#include <string>

// Authored game collision. Neither asset geometry nor display names participate.
// On the same object as a mesh, moving that object moves both art and collision.
class LevelCollisionBoxComponent final : public Component
{
public:
 Vector3 GetLocalCenter() const{return center;}
 bool SetLocalCenter(const Vector3& v){if(!Finite(v))return false;center=v;return true;}
 Vector3 GetHalfExtents() const{return half;}
 bool SetHalfExtents(const Vector3& v){if(!Finite(v)||v.x<=0||v.y<=0||v.z<=0)return false;half=v;return true;}
 bool GetEnabled() const{return enabled;}void SetEnabled(bool v){enabled=v;}
 bool GetWalkableFloor() const{return floor;}void SetWalkableFloor(bool v){floor=v;}
 bool GetBlocksMovement() const{return blocksMovement;}void SetBlocksMovement(bool v){blocksMovement=v;}
 bool GetBlocksCamera() const{return blocksCamera;}void SetBlocksCamera(bool v){blocksCamera=v;}
 const std::string& GetAreaName() const{return areaName;}void SetAreaName(const std::string& v){areaName=v;}
 std::optional<PrototypeObstacle> WorldBounds() const
 {
  if(!enabled||!GetGameObject())return std::nullopt;
  const auto* t=GetGameObject()->GetComponent<TransformComponent>();if(!t)return std::nullopt;
  const auto matrix=t->GetWorldMatrix();PrototypeObstacle box{{1e9f,1e9f,1e9f},{-1e9f,-1e9f,-1e9f}};
  for(float x:{-half.x,half.x})for(float y:{-half.y,half.y})for(float z:{-half.z,half.z})
  {
   const auto p=matrix.TransformPoint(center+Vector3{x,y,z});
   box.minimum={(std::min)(box.minimum.x,p.x),(std::min)(box.minimum.y,p.y),(std::min)(box.minimum.z,p.z)};
   box.maximum={(std::max)(box.maximum.x,p.x),(std::max)(box.maximum.y,p.y),(std::max)(box.maximum.z,p.z)};
  }
  return box;
 }
private:
 static bool Finite(const Vector3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
 Vector3 center{},half{50,50,50};bool enabled=true,floor=false,blocksMovement=true,blocksCamera=true;std::string areaName;
};

// Physical player dimensions survive replacing the entire visual subtree.
class LevelWalkBodyComponent final : public Component
{
public:
 float GetHeight() const{return height;}bool SetHeight(float v){if(!std::isfinite(v)||v<=0||v>1000)return false;height=v;return true;}
 float GetRadius() const{return radius;}bool SetRadius(float v){if(!std::isfinite(v)||v<=0||v>500)return false;radius=v;return true;}
 float GetEyeHeight() const{return eye;}bool SetEyeHeight(float v){if(!std::isfinite(v)||v<=0||v>1000)return false;eye=v;return true;}
private:
 float height=120,radius=30,eye=110;
};

using LevelFloorAreas=std::map<std::string,std::vector<PrototypeObstacle>>;
inline void BuildLevelCollisionSpace(const World& world,GameplaySpace& movement,GameplaySpace& camera,LevelFloorAreas* areas=nullptr)
{
 movement={};camera={};movement.baseGroundEnabled=camera.baseGroundEnabled=false;
 movement.halfWidth=movement.halfDepth=camera.halfWidth=camera.halfDepth=100000;
 if(areas)areas->clear();
 for(const auto& object:world.GetGameObjects())if(const auto* collision=object->GetComponent<LevelCollisionBoxComponent>())if(auto box=collision->WorldBounds())
 {
  if(collision->GetWalkableFloor())
  {
   movement.groundPatches.push_back({box->minimum,box->maximum,box->maximum.y,box->maximum.y});
   if(areas){const auto& name=collision->GetAreaName();(*areas)[name.empty()?"Unnamed area":name].push_back(*box);}
  }
  if(collision->GetBlocksMovement())movement.obstacles.push_back(*box);
  if(collision->GetBlocksCamera())camera.obstacles.push_back(*box);
 }
}

inline GameObject* FindLevelWalkPlayer(World& world)
{
 for(const auto& object:world.GetGameObjects())if(object->GetComponent<LevelWalkBodyComponent>())return object.get();
 return nullptr;
}

inline void ReadLevelWalkBody(const GameObject& actor,PrototypeConfig& config,float& eyeHeight)
{
 if(const auto* body=actor.GetComponent<LevelWalkBodyComponent>())
 {
  const auto scale=actor.GetComponent<TransformComponent>()->GetWorldTransform().scale;
  const float vertical=(std::max)(.001f,std::abs(scale.y)),horizontal=(std::max)(.001f,(std::max)(std::abs(scale.x),std::abs(scale.z)));
  config.playerHeight=body->GetHeight()*vertical;config.playerRadius=body->GetRadius()*horizontal;eyeHeight=body->GetEyeHeight()*vertical;
 }
}

inline bool RegisterLevelCollisionComponents(ComponentTypeRegistry& registry)
{
 if(!registry.Register<LevelCollisionBoxComponent,Component>("LevelCollisionBoxComponent"))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("localCenter",&LevelCollisionBoxComponent::GetLocalCenter,&LevelCollisionBoxComponent::SetLocalCenter,{.displayName="Collision center (cm)"}))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("halfExtents",&LevelCollisionBoxComponent::GetHalfExtents,&LevelCollisionBoxComponent::SetHalfExtents,{.displayName="Collision half size (cm)",.minValue=.01f}))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("enabled",&LevelCollisionBoxComponent::GetEnabled,&LevelCollisionBoxComponent::SetEnabled))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("walkableFloor",&LevelCollisionBoxComponent::GetWalkableFloor,&LevelCollisionBoxComponent::SetWalkableFloor))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("blocksMovement",&LevelCollisionBoxComponent::GetBlocksMovement,&LevelCollisionBoxComponent::SetBlocksMovement))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("blocksCamera",&LevelCollisionBoxComponent::GetBlocksCamera,&LevelCollisionBoxComponent::SetBlocksCamera))return false;
 if(!registry.AddField<LevelCollisionBoxComponent>("areaName",&LevelCollisionBoxComponent::GetAreaName,&LevelCollisionBoxComponent::SetAreaName))return false;
 if(!registry.Register<LevelWalkBodyComponent,Component>("LevelWalkBodyComponent"))return false;
 return registry.AddField<LevelWalkBodyComponent>("heightCm",&LevelWalkBodyComponent::GetHeight,&LevelWalkBodyComponent::SetHeight)
  &&registry.AddField<LevelWalkBodyComponent>("radiusCm",&LevelWalkBodyComponent::GetRadius,&LevelWalkBodyComponent::SetRadius)
  &&registry.AddField<LevelWalkBodyComponent>("eyeHeightCm",&LevelWalkBodyComponent::GetEyeHeight,&LevelWalkBodyComponent::SetEyeHeight);
}
