#pragma once

#include "LevelCharacterComponents.h"
#include "LevelCollisionComponents.h"
#include "LevelPrototypePresentation.h"
#include "PlayerMoveComponent.h"
#include "OrbitCameraComponent.h"
#include "Component/CameraComponent.h"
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
 LevelEditorPlayComponent(){primaryTick.canEverTick=true;}
 ~LevelEditorPlayComponent() override{std::erase(LevelEditorPlay::loaded,this);if(LevelEditorPlay::active==this)LevelEditorPlay::active=nullptr;}
 void OnRegister() override{SceneCapture2DComponent::OnRegister();if(GetGameObject())LevelEditorPlay::loaded.push_back(this);}
 bool GetHtmlYToNegativeZ() const{return htmlYToNegativeZ;}
 void SetHtmlYToNegativeZ(bool value){htmlYToNegativeZ=value;}
 const TransformComponent* GetPlayer() const
 {
  if(!GetGameObject())return nullptr;
  const auto* object=GetGameObject()->GetWorld().FindGameObject(playerID);
  return object?object->GetComponent<TransformComponent>():nullptr;
 }
 void SetPlayer(const TransformComponent* value){playerID=value?value->GetGameObject()->GetObjectID():ObjectID{};}
 Vector3 GetPlayerPosition() const{return movement.GetPosition();}
 bool IsReady() const{return ready;}
 bool IsFirstPerson() const{return firstPerson;}
 std::size_t GetInspectionAreaCount() const{return destinations.size();}
 float GetCameraArmLength() const{return orbit.GetArmLength();}
 float GetConfiguredCameraDistance() const{return config.cameraDistance;}
 VoxelDollComponent* GetDoll(){if(auto* actor=Player())return FindLevelDoll(*actor);return nullptr;}
 bool CanStandAt(const Vector3& position) const{return ready&&space.GroundHeight(position,position.y).has_value()&&space.IsFree(position,config.playerRadius,config.playerHeight);}
 void BeginPlay() override
 {
  SceneCapture2DComponent::BeginPlay();
  if(LevelEditorPlay::active&&LevelEditorPlay::active!=this){Log::Write(LogLevel::Error,"LV01Play","Only one walkthrough controller may play in a world");return;}
  auto* actor=Player();auto* camera=Camera();
  if(!actor||!camera){Log::Write(LogLevel::Error,"LV01Play","Walkthrough needs a player reference and a CameraComponent");return;}
  auto& world=GetGameObject()->GetWorld();initialPlayer=actor->GetComponent<TransformComponent>()->GetTransform();initialCamera=GetGameObject()->GetComponent<TransformComponent>()->GetTransform();
  if(auto* previous=world.GetActiveCamera())overviewID=previous->GetGameObject()->GetObjectID();
  space={};space.baseGroundEnabled=false;space.halfWidth=10000;space.halfDepth=10000;meshes.clear();destinations.clear();
  LevelFloorAreas floors;BuildLevelCollisionSpace(world,space,cameraSpace,&floors);
  if(space.groundPatches.empty()){Log::Write(LogLevel::Error,"LV01Play","Add an enabled LevelCollisionBoxComponent with Walkable Floor");return;}
  CollectMeshes(*actor);
  if(!LoadPrototypeConfig(config)){Log::Write(LogLevel::Error,"LV01Play","Invalid or missing shared Prototype.json");return;}
  RefreshBodyDimensions();
  for(const auto& [name,boxes]:floors)
  {
   Vector3 center{};for(const auto& b:boxes)center=center+(b.minimum+b.maximum)*.5f;center=center/static_cast<float>(boxes.size());float best=1e9f;Vector3 found{};
   for(const auto& b:boxes)for(float x=b.minimum.x+10;x<b.maximum.x;x+=10)for(float z=b.minimum.z+10;z<b.maximum.z;z+=10){Vector3 p{x,b.maximum.y,z};if(!space.IsFree(p,config.playerRadius,config.playerHeight))continue;const float d=PrototypeMath::Distance(p,center);if(d<best){best=d;found=p;}}
   if(best<1e9f)destinations[name]=found;
  }
  firstPerson=overviewMode=false;input={};ready=true;firstPanel=true;LevelEditorPlay::active=this;
  (void)camera->SetClipDistances(2,10000);Reset();world.SetActiveCamera(camera);
  Log::Write(LogLevel::Info,"LV01Play","Walkthrough started from the editor Play world");
 }
 void EndPlay() override
 {
  ReleaseCapture();RestoreMeshes(false);if(auto* doll=GetDoll())doll->RestoreAuthoredPose();
  if(ready){if(auto* actor=Player())actor->GetComponent<TransformComponent>()->SetTransform(initialPlayer);GetGameObject()->GetComponent<TransformComponent>()->SetTransform(initialCamera);auto& world=GetGameObject()->GetWorld();if(auto* old=world.FindGameObject(overviewID))world.SetActiveCamera(old->GetComponent<CameraComponent>());}
  ready=false;meshes.clear();input={};if(LevelEditorPlay::active==this)LevelEditorPlay::active=nullptr;
  SceneCapture2DComponent::EndPlay();
 }
 void Tick(float dt) override
 {
  if(!ready||!Player()){ReleaseCapture();return;}
  // Refresh authored transforms, including edits made to mesh objects during Play.
  BuildLevelCollisionSpace(GetGameObject()->GetWorld(),space,cameraSpace);
  RefreshBodyDimensions();if(space.groundPatches.empty()){input={};ReleaseCapture();return;}
  if(ImGui::GetCurrentContext())lastTickFrame=ImGui::GetFrameCount();
  const auto& state=LevelEditorPlay::host?input:GetGameObject()->GetWorld().GetInput();
  const float delta=std::clamp(dt,.0001f,.05f);
  for(const auto& event:state.GetFrameEvents())if(event.type==KeyEventType::Pressed){if(event.key==Key::V)SetFirstPerson(!firstPerson);if(event.key==Key::Tab)overviewMode=!overviewMode;if(event.key==Key::R)Reset();}
  if(!overviewMode)
  {
   const auto mouse=state.GetRawMouseDelta();if(firstPerson){yaw=std::remainder(yaw+mouse.x*.12f,360.0f);pitch=std::clamp(pitch+mouse.y*.12f,-75.0f,75.0f);}else{orbit.Look(static_cast<float>(mouse.x),static_cast<float>(mouse.y),delta,config);yaw=orbit.GetYaw();}
   PrototypeCommand command;command.forward=(state.IsKeyDown(Key::W)?1.0f:0.0f)-(state.IsKeyDown(Key::S)?1.0f:0.0f);command.right=(state.IsKeyDown(Key::D)?1.0f:0.0f)-(state.IsKeyDown(Key::A)?1.0f:0.0f);command.run=state.IsKeyDown(Key::Shift);
   movement.Step(command,firstPerson?yaw:orbit.GetYaw(),delta,config,space,true);PresentActor();
   if(auto* doll=GetDoll())if(doll->IsBound())doll->Present(movement.GetPosition(),movement.GetSpeed(),movement.GetYaw(),firstPerson?yaw:orbit.GetYaw(),movement.GetMode(),delta,config);
  }
  PresentCamera(delta);
 }
 // Called by the game-owned editor host before the stock editor updates.
 void RouteEditorInput(const InputState& raw)
 {
  input={};if(!ready)return;
  bool released=false;for(const auto& e:raw.GetFrameEvents())if(e.type==KeyEventType::Pressed&&e.key==Key::Escape){ReleaseCapture();released=true;}
  if(released||(!focused&&!captured))return;
  if(ImGui::GetCurrentContext()&&ImGui::GetIO().WantTextInput)return;
  input=raw;if(!captured)input.ResetMouseInput();if(skipMouse){input.ResetMouseInput();skipMouse=false;}
 }
 void DrawPanel()
 {
  if(!ready)return;
  const bool running=lastTickFrame==ImGui::GetFrameCount();if(!running)ReleaseCapture();
  ImGui::SetNextWindowSize({1000,680},ImGuiCond_FirstUseEver);
  if(firstPanel){ImGui::SetNextWindowFocus();firstPanel=false;}
  if(ImGui::Begin("LV01 Play"))
  {
   focused=ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
   ImGui::TextUnformatted(running?"WASD move | Click image: mouse look | Esc release | V view | Tab map | R reset":"Paused - use the editor Play button to resume");
   ImGui::Text("Player height %.2fm / collision diameter %.2fm | 1m grid",config.playerHeight/100,config.playerRadius*2/100);
   if(ImGui::Button(firstPerson?"Third person":"Eye height 1.10m"))SetFirstPerson(!firstPerson);ImGui::SameLine();if(ImGui::Button(overviewMode?"Return to teddy":"Whole map")){overviewMode=!overviewMode;PresentCamera(1);}
   if(ImGui::BeginCombo("Go to room",room.c_str())){for(const auto& [name,p]:destinations)if(ImGui::Selectable(name.c_str())){movement.Teleport(p);room=name;overviewMode=false;orbit.Reset(Pivot(),90,config);yaw=90;PresentActor();PresentCamera(1);}ImGui::EndCombo();}
   auto size=ImGui::GetContentRegionAvail();size.x=(std::max)(1.0f,size.x);size.y=(std::max)(1.0f,(std::min)(size.y,size.x*9.0f/16.0f));size.x=(std::min)(size.x,size.y*16.0f/9.0f);
   const auto tex=GetRenderTarget().FindTextureID();if(tex){ImGui::Image(static_cast<ImTextureID>(tex),size);if(running&&ImGui::IsItemClicked(ImGuiMouseButton_Left)){captured=true;skipMouse=true;if(LevelEditorPlay::host){LevelEditorPlay::host->SetCursorConfined(true);LevelEditorPlay::host->SetCursorVisible(false);}}}
   if(!focused&&!captured)input={};
  }
  else{focused=false;ReleaseCapture();input={};}
  ImGui::End();
 }
 void DrawEditorTopPreview()
 {
  if(!htmlYToNegativeZ||HasBegunPlay())return;
  ImGui::SetNextWindowSize({960,620},ImGuiCond_FirstUseEver);
  if(ImGui::Begin("HTML Top View"))
  {
   ImGui::TextUnformatted("Live engine top view | same direction as HTML | 1m grid");
   auto size=ImGui::GetContentRegionAvail();size.y=(std::max)(1.0f,(std::min)(size.y,size.x*9.0f/16.0f));size.x=size.y*16.0f/9.0f;
   const auto tex=GetRenderTarget().FindTextureID();if(tex)ImGui::Image(static_cast<ImTextureID>(tex),size);
  }
  ImGui::End();
 }
 void SetFirstPerson(bool value){if(value&&!firstPerson){yaw=orbit.GetYaw();pitch=0;}if(!value&&firstPerson)orbit.Reset(Pivot(),yaw,config);firstPerson=value;PresentCamera(1);}
private:
 struct Visual{ObjectID id;std::shared_ptr<const StaticMesh> mesh;};
 GameObject* Player(){return GetGameObject()?GetGameObject()->GetWorld().FindGameObject(playerID):nullptr;}
 CameraComponent* Camera(){return GetGameObject()?GetGameObject()->GetComponent<CameraComponent>():nullptr;}
 void CollectMeshes(GameObject& object){if(auto* mesh=object.GetComponent<StaticMeshComponent>())meshes.push_back({object.GetObjectID(),mesh->GetStaticMesh()});for(auto* child:object.GetChildren())CollectMeshes(*child);}
 void RestoreMeshes(bool hide){if(!GetGameObject())return;for(const auto& v:meshes)if(auto* object=GetGameObject()->GetWorld().FindGameObject(v.id))if(auto* c=object->GetComponent<StaticMeshComponent>())c->SetStaticMesh(hide?nullptr:v.mesh);}
 void ReleaseCapture(){captured=false;if(LevelEditorPlay::host){LevelEditorPlay::host->SetCursorConfined(false);LevelEditorPlay::host->SetCursorVisible(true);}}
 Vector3 Pivot() const{return movement.GetPosition()+Vector3{0,config.playerHeight+40,0};}
 void RefreshBodyDimensions(){if(auto* actor=Player())ReadLevelWalkBody(*actor,config,eyeHeight);}
 void Reset(){movement.Reset(initialPlayer.position);movement.SetYaw(90);yaw=90;pitch=0;orbit.Reset(Pivot(),90,config);if(auto* doll=GetDoll()){doll->RestoreAuthoredPose();doll->Reset(initialPlayer.position,false);}PresentActor();PresentCamera(1);}
 void PresentActor(){if(auto* actor=Player()){auto* t=actor->GetComponent<TransformComponent>();t->SetPosition(movement.GetPosition());t->SetRotation({0,movement.GetYaw(),0});}}
 void PresentCamera(float dt)
 {
  if(!ready||!Camera())return;auto* t=GetGameObject()->GetComponent<TransformComponent>();auto* camera=Camera();
  if(overviewMode)
  {
   if(auto* object=GetGameObject()->GetWorld().FindGameObject(overviewID))if(auto* c=object->GetComponent<CameraComponent>()){t->SetTransform(object->GetComponent<TransformComponent>()->GetTransform());camera->SetProjectionMode(c->GetProjectionMode());(void)camera->SetOrthographicHeight(c->GetOrthographicHeight());(void)camera->SetVerticalFovDegrees(c->GetVerticalFovDegrees());}RestoreMeshes(false);return;
  }
  camera->SetProjectionMode(CameraProjectionMode::Perspective);
  if(firstPerson){t->SetPosition(movement.GetPosition()+Vector3{0,eyeHeight,0});t->SetRotation({pitch,yaw,0});(void)camera->SetVerticalFovDegrees(65);}
  else orbit.Present(*camera,Pivot(),std::clamp(movement.GetSpeed()/config.maxSpeed,0.0f,1.0f),dt,config,cameraSpace,false);
  if(!firstPerson)FrameLevelPlayerNearWall(*camera,movement.GetPosition(),config.playerHeight,orbit.GetArmLength());
  RestoreMeshes(firstPerson);
 }
 ObjectID playerID,overviewID;Transform initialPlayer,initialCamera;bool ready=false,firstPerson=false,overviewMode=false,captured=false,focused=false,skipMouse=false,firstPanel=true,htmlYToNegativeZ=false;int lastTickFrame=-1;float yaw=90,pitch=0,eyeHeight=110;
 PrototypeConfig config;GameplaySpace space,cameraSpace;PlayerMoveComponent movement;OrbitCameraComponent orbit;InputState input;std::vector<Visual> meshes;std::map<std::string,Vector3> destinations;std::string room="Select a room";
};

inline bool SetupAuthoredLevelPlayer(GameObject& actor,float height,float radius)
{
 auto& world=actor.GetWorld();if(world.HasBegunPlay())return false;
 LevelEditorPlayComponent* controller=nullptr;
 for(const auto& o:world.GetGameObjects())if(auto* c=o->GetComponent<LevelEditorPlayComponent>()){if(controller)return false;controller=c;}
 auto* body=actor.GetComponent<LevelWalkBodyComponent>();if(!body)body=static_cast<LevelWalkBodyComponent*>(actor.AddComponent(std::make_unique<LevelWalkBodyComponent>()));
 if(!body||!body->SetHeight(height)||!body->SetRadius(radius)||!body->SetEyeHeight(height*(110.0f/120.0f)))return false;
 if(!controller)
 {
  if(!world.GetActiveCamera())
  {
   Transform pose;pose.position=actor.GetComponent<TransformComponent>()->GetWorldPosition()+Vector3{0,3000,0};pose.rotation=Quaternion::CreateFromEulerAngles({90,0,0});
   auto* overview=world.CreateGameObject(std::string("Level overview camera"),pose);if(!overview)return false;
   auto* camera=static_cast<CameraComponent*>(overview->AddComponent(std::make_unique<CameraComponent>()));camera->SetProjectionMode(CameraProjectionMode::Orthographic);(void)camera->SetOrthographicHeight(1800);(void)camera->SetClipDistances(1,10000);world.SetActiveCamera(camera);
  }
  const auto* overview=world.GetActiveCamera();auto* cameraObject=world.CreateGameObject(std::string("Player walkthrough camera"),overview->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform());if(!cameraObject)return false;
  auto* camera=static_cast<CameraComponent*>(cameraObject->AddComponent(std::make_unique<CameraComponent>()));camera->SetProjectionMode(overview->GetProjectionMode());(void)camera->SetOrthographicHeight(overview->GetOrthographicHeight());(void)camera->SetClipDistances(2,10000);
  auto component=std::make_unique<LevelEditorPlayComponent>();(void)component->SetWidth(1280);(void)component->SetHeight(720);component->SetPlayer(actor.GetComponent<TransformComponent>());
  controller=static_cast<LevelEditorPlayComponent*>(cameraObject->AddComponent(std::move(component)));
 }
 if(!controller)return false;
 controller->SetPlayer(actor.GetComponent<TransformComponent>());
 return true;
}

inline bool RegisterLevelEditorPlayComponent(ComponentTypeRegistry& registry)
{
 if(!registry.Register<LevelEditorPlayComponent,SceneCapture2DComponent>("LevelEditorPlayComponent"))return false;
 const bool ok=registry.AddField<LevelEditorPlayComponent>("player",&LevelEditorPlayComponent::GetPlayer,&LevelEditorPlayComponent::SetPlayer)
  &&registry.AddField<LevelEditorPlayComponent>("htmlYToNegativeZ",&LevelEditorPlayComponent::GetHtmlYToNegativeZ,&LevelEditorPlayComponent::SetHtmlYToNegativeZ,{.visibility=ComponentFieldVisibility::ReadOnly});
 if(ok)LevelCharacterAuthoring::setupPlayer=&SetupAuthoredLevelPlayer;return ok;
}

inline Vector3 HtmlToLevelPosition(const World& world,Vector3 p)
{
 for(const auto& o:world.GetGameObjects())if(const auto* c=o->GetComponent<LevelEditorPlayComponent>()){if(c->GetHtmlYToNegativeZ())p.z=-p.z;break;}return p;
}
inline float HtmlToLevelYaw(const World& world,float yaw)
{
 for(const auto& o:world.GetGameObjects())if(const auto* c=o->GetComponent<LevelEditorPlayComponent>())return c->GetHtmlYToNegativeZ()?180.0f-yaw:yaw;return yaw;
}
