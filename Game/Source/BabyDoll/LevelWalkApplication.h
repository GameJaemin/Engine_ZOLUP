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
 explicit LevelWalkApplication(std::string path,bool test=false,bool captureShots=false):path(std::move(path)),test(test),captureShots(captureShots){}
 bool UsesGui() const noexcept override{return !test;}
 bool OnInitialize(Engine& owner) override
 {
  engine=&owner;context=&owner.CreateWorldContext();context->SetRunning(false);context->SetWorld(std::make_unique<World>());
  auto& world=*context->GetWorld();std::filesystem::path absolute;
  Check(Paths::GetAbsolutePath(path,absolute)&&LoadLevel(absolute,world).has_value(),"load walking level");
  overview=world.GetActiveCamera();
  for(const auto& o:world.GetGameObjects())if(auto* c=o->GetComponent<LevelEditorPlayComponent>())if(const auto* player=c->GetPlayer()){actor=world.FindGameObject(player->GetGameObject()->GetObjectID());break;}
  if(!actor)actor=FindLevelWalkPlayer(world);
  Check(actor!=nullptr&&overview!=nullptr,"player and overview");spawn=actor->GetComponent<TransformComponent>()->GetPosition();
  BuildLevelCollisionSpace(world,space,cameraSpace,&rooms);Check(!space.groundPatches.empty(),"authored walkable collision floors");
  move=static_cast<PlayerMoveComponent*>(actor->AddComponent(std::make_unique<PlayerMoveComponent>()));
  auto* cameraObject=world.CreateGameObject(std::string("LV01 walking camera"),{});
  camera=static_cast<CameraComponent*>(cameraObject->AddComponent(std::make_unique<CameraComponent>()));
  orbit=static_cast<OrbitCameraComponent*>(cameraObject->AddComponent(std::make_unique<OrbitCameraComponent>()));
  (void)camera->SetClipDistances(2,10000);Check(LoadPrototypeConfig(config),"shared prototype camera and animation settings");
  ReadLevelWalkBody(*actor,config,eyeHeight);
  CollectMeshes(*actor);Reset();
  auto viewport=std::make_unique<Viewport>();viewport->SetWorldContext(context);
  if(test){Check(target.Initialize(L"LV01.WalkTest",captureShots?1792:1280,captureShots?1008:720),"test target");viewport->SetRenderTarget(&target);}
  owner.AddViewport(std::move(viewport));
  BuildRoomDestinations();
  if(test)RunChecks();else Capture(true);
  return true;
 }
 void OnUpdate(const InputState& input,float deltaTime) override
 {
  const float dt=std::clamp(deltaTime,.0001f,.05f);
  BuildLevelCollisionSpace(*context->GetWorld(),space,cameraSpace);
  ReadLevelWalkBody(*actor,config,eyeHeight);
  if(captureShots){CaptureScenes();return;}
  if(test)
  {
   ++frames;
   if(frames==1){move->Teleport(HtmlToLevelPosition(*context->GetWorld(),{1500,0,1000}));orbit->Reset(move->GetPosition()+Vector3{0,140,0},HtmlToLevelYaw(*context->GetWorld(),180),config);}
   InputState synthetic;if(frames<40)synthetic.PressKey(Key::W);UpdatePlayer(synthetic,1.0f/60.0f);
   if(frames==90){Hakko::DataHub::RTB_ReadbackTexture request{};request.texId=target.FindTextureID();Hakko::DataHub::SendRTB(request);}
   for(const auto& result:Hakko::DataHub::ReadbackResultList)if(result.texId==target.FindTextureID())
   {
    std::filesystem::path output;Check(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_WalkPreview.ppm",output),"preview path");
    std::ofstream stream(output,std::ios::binary);stream<<"P6\n"<<result.width<<' '<<result.height<<"\n255\n";
    for(std::size_t i=0;i<result.rawData.size();i+=4)stream.write(reinterpret_cast<const char*>(result.rawData.data()+i),3);
    Check(stream.good(),"write preview");Log::Write(LogLevel::Info,"LV01Walk","PASS rendered controllable teddy in authored level");engine->RequestExit();return;
   }
   Check(frames<600,"render timeout");return;
  }
  for(const auto& event:input.GetFrameEvents())if(event.type==KeyEventType::Pressed)
  {
   if(event.key==Key::Escape)Capture(!captured);
   if(event.key==Key::MouseLeft&&!captured&&!ImGui::GetIO().WantCaptureMouse&&!overviewMode)Capture(true);
   if(event.key==Key::Tab)ToggleOverview();
   if(event.key==Key::V)SetFirstPerson(!firstPerson);
   if(event.key==Key::R)Reset();
  }
  if(captured&&!overviewMode)UpdatePlayer(input,dt);else PresentCamera(dt);
 }
 void OnGui() override
 {
  ImGui::SetNextWindowPos({12,12},ImGuiCond_FirstUseEver);ImGui::SetNextWindowBgAlpha(.9f);
  ImGui::Begin("LV01 | Scale walkthrough",nullptr,ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::TextUnformatted("WASD move | mouse look | Shift fast | Esc release");
  ImGui::TextUnformatted("V first/third person | Tab overview | R reset");
  ImGui::TextUnformatted("Height: Teddy 1.20m / Stitch 3.00m | collision diameter: 0.60m / 1.00m");
  const auto p=move->GetPosition();ImGui::Text("Position %.2fm, %.2fm | speed %.2fm/s",p.x/100,p.z/100,move->GetSpeed()/100);
  ImGui::TextUnformatted("1m floor grid. Doors open for review. Stitch stays still.");
  ImGui::Text("Walkable from spawn: %d / 14 rooms. Go to room also reaches blocked areas.",reachableRooms);
  if(ImGui::Button(overviewMode?"Return to teddy":"Whole map"))ToggleOverview();ImGui::SameLine();
  if(ImGui::Button(firstPerson?"Third person":"Eye height 1.10m"))SetFirstPerson(!firstPerson);
  if(ImGui::BeginCombo("Go to room",currentRoom.c_str()))
  {
   for(const auto& [name,point]:destinations)if(ImGui::Selectable(name.c_str())){move->Teleport(point);currentRoom=name;yaw=90;pitch=0;orbit->Reset(point+Vector3{0,140,0},90,config);if(overviewMode)ToggleOverview();PresentActor();PresentCamera(1);}
   ImGui::EndCombo();
  }
  if(!captured)ImGui::TextUnformatted("Click the scene to walk. Esc releases the mouse.");
  ImGui::End();
 }
 void OnShutdown() noexcept override
 {
  if(engine){engine->SetCursorConfined(false);engine->SetCursorVisible(true);}
  target.Shutdown();meshes.clear();if(context)context->SetWorld(nullptr);context=nullptr;engine=nullptr;
 }
private:
 void CaptureScenes()
 {
  if(shotFrame==0)
  {
   firstPerson=false;overviewMode=false;for(auto& [component,mesh]:meshes)component->SetStaticMesh(mesh);
   config.cameraDistance=shot==2?400.0f:240.0f;
   const Vector3 positions[]{{500,0,1200},{1500,0,900},{750,0,1255},{1500,0,900}};
   const float angles[]{90,115,270,115};
   const int pose=shot==3?0:shot;
   const float angle=HtmlToLevelYaw(*context->GetWorld(),angles[pose]);move->Teleport(HtmlToLevelPosition(*context->GetWorld(),positions[pose]));move->SetYaw(angle);orbit->Reset(move->GetPosition()+Vector3{0,140,0},angle,config);PresentActor();
  }
  ++shotFrame;
  if(shot==3)
  {
   auto* t=camera->GetGameObject()->GetComponent<TransformComponent>();t->SetPosition(HtmlToLevelPosition(*context->GetWorld(),{1450,3000,750}));t->SetRotation({90,0,0});camera->SetProjectionMode(CameraProjectionMode::Orthographic);(void)camera->SetOrthographicHeight(1462.5f);context->GetWorld()->SetActiveCamera(camera);
  }
  else
  {
   InputState input;if(shot==0&&shotFrame<12)input.PressKey(Key::W);UpdatePlayer(input,1.0f/60.0f);
  }
  if(shotFrame==90){Hakko::DataHub::RTB_ReadbackTexture request{};request.texId=target.FindTextureID();Hakko::DataHub::SendRTB(request);}
  if(shotFrame>90)for(const auto& result:Hakko::DataHub::ReadbackResultList)if(result.texId==target.FindTextureID())
  {
   const char* names[]{"01_storage_walk","02_main_hall_stitch","03_door_90cm","05_structure_top"};
   std::filesystem::path output;Check(Paths::GetAbsolutePath(std::string("Intermediate/AssetPipeline/LV01_Screenshots/")+names[shot]+".ppm",output),"shot path");std::filesystem::create_directories(output.parent_path());
   std::ofstream stream(output,std::ios::binary);stream<<"P6\n"<<result.width<<' '<<result.height<<"\n255\n";
   Check(result.rawData.size()==static_cast<std::size_t>(result.width)*result.height*4,"shot size");
   for(std::size_t i=0;i<result.rawData.size();i+=4)stream.write(reinterpret_cast<const char*>(result.rawData.data()+i),3);
   stream.close();Check(!stream.fail(),"write shot");Log::Write(LogLevel::Info,"LV01Shots",names[shot]);
   ++shot;shotFrame=0;if(shot==4)engine->RequestExit();return;
  }
  Check(shotFrame<600,"shot readback timeout");
 }
 static void HideReviewVisuals(GameObject& object){if(auto* c=object.GetComponent<StaticMeshComponent>())c->SetStaticMesh(nullptr);for(auto* child:object.GetChildren())HideReviewVisuals(*child);}
 static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string("LV01 walk: ")+message);}
 void CollectMeshes(GameObject& object){if(auto* c=object.GetComponent<StaticMeshComponent>())meshes.push_back({c,c->GetStaticMesh()});for(auto* child:object.GetChildren())CollectMeshes(*child);}
 void Capture(bool value){captured=value;skipMouse=value;engine->SetCursorConfined(value);engine->SetCursorVisible(!value);}
 Vector3 Pivot() const{return move->GetPosition()+Vector3{0,config.playerHeight+40,0};}
 void Reset(){yaw=90;pitch=0;move->Reset(spawn);move->SetYaw(90);orbit->Reset(Pivot(),90,config);if(auto* doll=FindLevelDoll(*actor)){doll->RestoreAuthoredPose();doll->Reset(spawn,false);}PresentActor();PresentCamera(1);}
 void SetFirstPerson(bool value){if(value&&!firstPerson){yaw=orbit->GetYaw();pitch=0;}if(!value&&firstPerson)orbit->Reset(Pivot(),yaw,config);firstPerson=value;for(auto& [component,mesh]:meshes)component->SetStaticMesh(value&&!overviewMode?nullptr:mesh);PresentCamera(1);}
 void ToggleOverview(){overviewMode=!overviewMode;context->GetWorld()->SetActiveCamera(overviewMode?overview:camera);for(auto& [component,mesh]:meshes)component->SetStaticMesh(firstPerson&&!overviewMode?nullptr:mesh);if(overviewMode)Capture(false);else Capture(true);}
 void PresentActor(){auto* t=actor->GetComponent<TransformComponent>();t->SetPosition(move->GetPosition());t->SetRotation({0,move->GetYaw(),0});}
 void PresentCamera(float dt)
 {
  if(overviewMode)return;
  if(firstPerson){auto* t=camera->GetGameObject()->GetComponent<TransformComponent>();t->SetPosition(move->GetPosition()+Vector3{0,eyeHeight,0});t->SetRotation({pitch,yaw,0});(void)camera->SetVerticalFovDegrees(65);}
  else orbit->Present(*camera,Pivot(),std::clamp(move->GetSpeed()/config.maxSpeed,0.0f,1.0f),dt,config,cameraSpace,false);
  if(!firstPerson)FrameLevelPlayerNearWall(*camera,move->GetPosition(),config.playerHeight,orbit->GetArmLength());
  const bool hideBody=firstPerson;
  for(auto& [component,mesh]:meshes)component->SetStaticMesh(hideBody?nullptr:mesh);
  context->GetWorld()->SetActiveCamera(camera);
 }
 void UpdatePlayer(const InputState& input,float dt)
 {
  const auto mouse=skipMouse?RawMouseDelta{}:input.GetRawMouseDelta();skipMouse=false;
  if(firstPerson){yaw=std::remainder(yaw+mouse.x*.12f,360.0f);pitch=std::clamp(pitch+mouse.y*.12f,-75.0f,75.0f);}
  else{orbit->Look(static_cast<float>(mouse.x),static_cast<float>(mouse.y),dt,config);yaw=orbit->GetYaw();}
  PrototypeCommand command;command.forward=(input.IsKeyDown(Key::W)?1.0f:0.0f)-(input.IsKeyDown(Key::S)?1.0f:0.0f);command.right=(input.IsKeyDown(Key::D)?1.0f:0.0f)-(input.IsKeyDown(Key::A)?1.0f:0.0f);command.run=input.IsKeyDown(Key::Shift);
  move->Step(command,firstPerson?yaw:orbit->GetYaw(),dt,config,space,true);PresentActor();if(auto* doll=FindLevelDoll(*actor))if(doll->IsBound())doll->Present(move->GetPosition(),move->GetSpeed(),move->GetYaw(),firstPerson?yaw:orbit->GetYaw(),move->GetMode(),dt,config);PresentCamera(dt);
 }
 void BuildRoomDestinations()
 {
  // Flood the exact authored footprint with the same radius/height used by walking.
  std::queue<std::pair<int,int>> queue;std::set<std::pair<int,int>> visited;
  const auto initial=std::pair{static_cast<int>(std::round(spawn.x/10)),static_cast<int>(std::round(spawn.z/10))};queue.push(initial);visited.insert(initial);
  while(!queue.empty())
  {
   const auto cell=queue.front();queue.pop();const Vector3 p{cell.first*10.0f,0,cell.second*10.0f};
   for(const auto& delta:std::array<std::pair<int,int>,4>{{{1,0},{-1,0},{0,1},{0,-1}}})
   {
    const auto next=std::pair{cell.first+delta.first,cell.second+delta.second};if(visited.contains(next))continue;
    const Vector3 q{next.first*10.0f,0,next.second*10.0f};if(!space.GroundHeight(q,0)||!space.IsFree(q,30,120))continue;
    if(PrototypeMath::Distance(space.Move(p,q-p,30,120),q)>.05f)continue;
    visited.insert(next);queue.push(next);
   }
  }
  for(const auto& [name,boxes]:rooms)
  {
   Vector3 center{};for(const auto& box:boxes)center=center+(box.minimum+box.maximum)*.5f;center=center/static_cast<float>(boxes.size());
   float best=1e9f;Vector3 found{};
   for(const auto& cell:visited){Vector3 p{cell.first*10.0f,0,cell.second*10.0f};for(const auto& box:boxes)if(p.x>box.minimum.x&&p.x<box.maximum.x&&p.z>box.minimum.z&&p.z<box.maximum.z){const auto d=PrototypeMath::Distance(p,center);if(d<best){best=d;found=p;}}}
   if(best<1e9f)++reachableRooms;
   else
   {
    Log::Write(LogLevel::Warning,"LV01Walk","Source layout blocks walking route to "+name+"; available via room selector");
    for(const auto& box:boxes)for(float x=box.minimum.x+10;x<box.maximum.x;x+=10)for(float z=box.minimum.z+10;z<box.maximum.z;z+=10)
    {
     const Vector3 p{x,0,z};if(!space.IsFree(p,30,120)||!space.GroundHeight(p,0))continue;
     const float d=PrototypeMath::Distance(p,center);if(d<best){best=d;found=p;}
    }
   }
   Check(best<1e9f,("no teddy-sized space in "+name).c_str());destinations[name]=found;
  }
  Check(destinations.size()==14,"all authored rooms inspectable");
  Log::Write(LogLevel::Info,"LV01Walk","PASS all 14 rooms have safe teddy-sized inspection positions; "+std::to_string(reachableRooms)+" rooms reachable on foot from spawn");
 }
 void RunChecks()
 {
  Check(destinations.size()==14,"14 room destinations");Check(space.IsFree(spawn,30,120),"spawn clearance");
  const auto P=[&](Vector3 p){return HtmlToLevelPosition(*context->GetWorld(),p);};
  const auto throughDoor=space.Move(P({650,0,1255}),{100,0,0},30,120);Check(throughDoor.x>749,"90cm curtain passage fits teddy");
  const auto againstWall=space.Move(P({650,0,1160}),{200,0,0},30,120);Check(againstWall.x<666,"wall blocks teddy without tunneling");
  const auto againstShelf=space.Move(P({380,0,1120}),P({0,0,-150}),30,120);Check(P(againstShelf).z>1084,"furniture blocks teddy");
  const auto edge=space.Move(P({1500,0,1250}),P({0,0,300}),30,120);Check(P(edge).z<=1300,"no walking outside floor footprint");
  InputState input;input.PressKey(Key::W);for(int i=0;i<20;++i)UpdatePlayer(input,1.0f/60.0f);Check(move->GetPosition().x>spawn.x+30,"W input moves authored teddy");
  SetFirstPerson(true);PresentCamera(1);Check(std::abs(camera->GetGameObject()->GetComponent<TransformComponent>()->GetPosition().y-110)<.01f,"eye height 110cm");SetFirstPerson(false);
  ToggleOverview();Check(context->GetWorld()->GetActiveCamera()==overview,"overview toggle");ToggleOverview();Capture(false);Reset();
  Log::Write(LogLevel::Info,"LV01Walk","PASS WASD movement, wall/furniture collision, doorway clearance, floor boundary, eye height and overview switch");
 }
 std::string path,currentRoom="Select a room";bool test=false,captured=false,skipMouse=false,overviewMode=false,firstPerson=false,captureShots=false;int frames=0,reachableRooms=0,shot=0,shotFrame=0;float yaw=90,pitch=0,eyeHeight=110;
 Engine* engine=nullptr;WorldContext* context=nullptr;GameObject* actor=nullptr;PlayerMoveComponent* move=nullptr;CameraComponent *camera=nullptr,*overview=nullptr;OrbitCameraComponent* orbit=nullptr;
 Vector3 spawn;PrototypeConfig config;GameplaySpace space,cameraSpace;TextureRenderTarget2D target;
 std::vector<std::pair<StaticMeshComponent*,std::shared_ptr<const StaticMesh>>> meshes;
 std::map<std::string,std::vector<PrototypeObstacle>> rooms;std::map<std::string,Vector3> destinations;
};
