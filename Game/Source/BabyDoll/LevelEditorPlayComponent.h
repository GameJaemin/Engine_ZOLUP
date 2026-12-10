#pragma once

#include "LevelCharacterComponents.h"
#include "LevelCollisionComponents.h"
#include "LevelPrototypePresentation.h"
#include "PlayerMoveComponent.h"
#include "OrbitCameraComponent.h"
#include "Component/CameraComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Mesh/StaticMesh.h"
#include "Core/Log.h"
#include "Engine.h"
#include <imgui.h>
#include <map>
#include <set>

// Game-owned panel bridge: the stock editor owns Play/Pause/Stop and its scene camera.
// No editor internals, fixed map path, or process-global level state is used.
class LevelEditorPlayComponent;
namespace LevelEditorPlay
{
 inline LevelEditorPlayComponent* active=nullptr;
 inline Engine* host=nullptr;
 inline std::vector<LevelEditorPlayComponent*> loaded;
}

class LevelEditorPlayComponent final : public SceneCapture2DComponent
{
public:
 LevelEditorPlayComponent();
 ~LevelEditorPlayComponent() override;
 void OnRegister() override{SceneCapture2DComponent::OnRegister();if(GetGameObject())LevelEditorPlay::loaded.push_back(this);}
 bool GetHtmlYToNegativeZ() const{return htmlYToNegativeZ;}
 void SetHtmlYToNegativeZ(bool value){htmlYToNegativeZ=value;}
 const TransformComponent* GetPlayer() const;
 void SetPlayer(const TransformComponent* value){playerID=value?value->GetGameObject()->GetObjectID():ObjectID{};}
 Vector3 GetPlayerPosition() const{return movement.GetPosition();}
 bool IsReady() const{return ready;}
 bool IsFirstPerson() const{return firstPerson;}
 std::size_t GetInspectionAreaCount() const{return destinations.size();}
 float GetCameraArmLength() const{return orbit.GetArmLength();}
 float GetConfiguredCameraDistance() const{return config.cameraDistance;}
 VoxelDollComponent* GetDoll(){if(auto* actor=Player())return FindLevelDoll(*actor);return nullptr;}
 bool CanStandAt(const Vector3& position) const;
 void BeginPlay() override;
 void EndPlay() override;
 void Tick(float dt) override;
 // Called by the game-owned editor host before the stock editor updates.
 void RouteEditorInput(const InputState& raw);
 void DrawPanel();
 void DrawEditorTopPreview();
 void SetFirstPerson(bool value);
private:
 struct Visual{ObjectID id;std::shared_ptr<const StaticMesh> mesh;};
 GameObject* Player(){return GetGameObject()?GetGameObject()->GetWorld().FindGameObject(playerID):nullptr;}
 CameraComponent* Camera(){return GetGameObject()?GetGameObject()->GetComponent<CameraComponent>():nullptr;}
 void CollectMeshes(GameObject& object);
 void RestoreMeshes(bool hide);
 void ReleaseCapture();
 Vector3 Pivot() const{return movement.GetPosition()+Vector3{0,config.playerHeight+40,0};}
 void RefreshBodyDimensions(){if(auto* actor=Player())ReadLevelWalkBody(*actor,config,eyeHeight);}
 void Reset();
 void PresentActor();
 void PresentCamera(float dt);
 ObjectID playerID,overviewID;Transform initialPlayer,initialCamera;bool ready=false,firstPerson=false,overviewMode=false,captured=false,focused=false,skipMouse=false,firstPanel=true,htmlYToNegativeZ=false;int lastTickFrame=-1;float yaw=90,pitch=0,eyeHeight=110;
 PrototypeConfig config;GameplaySpace space,cameraSpace;PlayerMoveComponent movement;OrbitCameraComponent orbit;InputState input;std::vector<Visual> meshes;std::map<std::string,Vector3> destinations;std::string room="Select a room";
};

bool SetupAuthoredLevelPlayer(GameObject& actor,float height,float radius);

bool RegisterLevelEditorPlayComponent(TypeRegistry<Component>& registry);

Vector3 HtmlToLevelPosition(const World& world,Vector3 p);
float HtmlToLevelYaw(const World& world,float yaw);
