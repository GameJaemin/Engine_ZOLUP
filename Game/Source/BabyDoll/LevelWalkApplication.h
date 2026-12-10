#pragma once

#include "LevelReviewApplication.h"
#include "LevelCollisionComponents.h"
#include "LevelEditorPlayComponent.h"
#include "PlayerMoveComponent.h"
#include "OrbitCameraComponent.h"
#include "Input/InputState.h"
#include <imgui.h>
#include <queue>
#include <set>
#include <map>
#include <limits>

// Space review only: consumes the same stock level file as the editor.
// Does not start the prototype session, replace its map, or rescale geometry.
class LevelWalkApplication final : public IApplication
{
public:
 explicit LevelWalkApplication(std::string path,bool test=false,bool captureShots=false);
 bool UsesGui() const noexcept override{return !test;}
 bool OnInitialize(Engine& owner) override;
 void OnUpdate(const InputState& input,float deltaTime) override;
 void OnGui() override;
 void OnShutdown() noexcept override;
private:
 void CaptureScenes();
 static void HideReviewVisuals(GameObject& object);
 static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string("LV01 walk: ")+message);}
 void CollectMeshes(GameObject& object);
 void Capture(bool value){captured=value;skipMouse=value;engine->SetCursorMode(value?CursorMode::Captured:CursorMode::Visible);}
 Vector3 Pivot() const{return move->GetPosition()+Vector3{0,config.playerHeight+40,0};}
 void Reset();
 void SetFirstPerson(bool value);
 void ToggleOverview();
 void PresentActor();
 void PresentCamera(float dt);
 void UpdatePlayer(const InputState& input,float dt);
 void BuildRoomDestinations();
 void RunChecks();
 std::string path,currentRoom="Select a room";bool test=false,captured=false,skipMouse=false,overviewMode=false,firstPerson=false,captureShots=false;int frames=0,reachableRooms=0,shot=0,shotFrame=0;float yaw=90,pitch=0,eyeHeight=110;
 Engine* engine=nullptr;WorldContext* context=nullptr;GameObject* actor=nullptr;PlayerMoveComponent* move=nullptr;CameraComponent *camera=nullptr,*overview=nullptr;OrbitCameraComponent* orbit=nullptr;
 Vector3 spawn;PrototypeConfig config;GameplaySpace space,cameraSpace;TextureRenderTarget2D target;
 std::vector<std::pair<StaticMeshComponent*,std::shared_ptr<const StaticMesh>>> meshes;
 std::map<std::string,std::vector<PrototypeObstacle>> rooms;std::map<std::string,Vector3> destinations;
};
