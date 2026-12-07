#pragma once
#include "VoxelDollComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "GameObject.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"

// Keep the third-person body framed when collision retracts the orbit above it.
// This changes only viewing direction/FOV, never the collision-resolved position.
inline void FrameLevelPlayerNearWall(CameraComponent& camera,const Vector3& feet,float height,float armLength)
{
 const float blend=std::clamp(1.0f-armLength/(height*2.0f),0.0f,1.0f);
 if(blend<=0)return;
 auto* transform=camera.GetGameObject()->GetComponent<TransformComponent>();
 const auto direction=feet+Vector3{0,height*.5f,0}-transform->GetPosition();
 const float horizontal=std::sqrt(direction.x*direction.x+direction.z*direction.z);
 auto view=transform->GetRotation();
 const float pitch=std::atan2(-direction.y,(std::max)(.001f,horizontal))*57.2957795f;
 const float yaw=std::atan2(direction.x,direction.z)*57.2957795f;
 view.pitch+=(pitch-view.pitch)*blend;view.yaw=PrototypeMath::ApproachAngle(view.yaw,yaw,blend);transform->SetRotation(view);
 (void)camera.SetVerticalFovDegrees(camera.GetVerticalFovDegrees()+(100.0f-camera.GetVerticalFovDegrees())*blend);
}

inline VoxelDollComponent* FindLevelDoll(GameObject& actor)
{
 if(auto* doll=actor.GetComponent<VoxelDollComponent>())return doll;
 for(auto* child:actor.GetChildren())if(auto* doll=FindLevelDoll(*child))return doll;
 return nullptr;
}
inline bool RegisterLevelPrototypePresentation(ComponentTypeRegistry& registry)
{
 if(!registry.Register<VoxelDollComponent,Component>("VoxelDollComponent"))return false;
 return registry.AddField<VoxelDollComponent>("body",&VoxelDollComponent::GetBody,&VoxelDollComponent::SetBody)
  &&registry.AddField<VoxelDollComponent>("head",&VoxelDollComponent::GetHead,&VoxelDollComponent::SetHead)
  &&registry.AddField<VoxelDollComponent>("leftArm",&VoxelDollComponent::GetLeftArm,&VoxelDollComponent::SetLeftArm)
  &&registry.AddField<VoxelDollComponent>("rightArm",&VoxelDollComponent::GetRightArm,&VoxelDollComponent::SetRightArm)
  &&registry.AddField<VoxelDollComponent>("leftLeg",&VoxelDollComponent::GetLeftLeg,&VoxelDollComponent::SetLeftLeg)
  &&registry.AddField<VoxelDollComponent>("rightLeg",&VoxelDollComponent::GetRightLeg,&VoxelDollComponent::SetRightLeg);
}
