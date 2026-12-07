#pragma once
#include "LevelEditorPlayComponent.h"
#include "EditorWorldSession.h"
#include "EditorSelection.h"
#include "WorldContext.h"
#include "Viewport.h"
#include "Scene/LevelLoader.h"
#include "Scene/SceneSnapshot.h"
#include "Paths.h"
#include <fstream>
#include <stdexcept>

// Calls the same session operations as the stock editor toolbar, without UI automation.
class LevelEditorPlayTests final : public IApplication
{
 class TestViewport final : public Viewport
 {
 public:
  InputState input;
  bool BuildGameInput(const InputState&,InputState& output) override{output=input;return true;}
 };
public:
 bool UsesGui() const noexcept override{return true;}
 bool OnInitialize(Engine& value) override
 {
  engine=&value;LevelEditorPlay::host=engine;edit=&engine->CreateWorldContext();play=&engine->CreateWorldContext();session=std::make_unique<EditorWorldSession>(*edit,*play);
  Check(Paths::GetAbsolutePath("Game/Content/Maps/LV01_Exhibition.level.json",source),"map path");originalFile=Read(source);
  Check(session->OpenLevel(source,selection),"editor open level");
  VerifyEmptyPlayerAuthoring();
  VerifyPrototypePresentation(*edit->GetWorld());
  for(const auto& o:edit->GetWorld()->GetGameObjects())if(auto* c=o->GetComponent<LevelEditorPlayComponent>()){Check(c->GetHtmlYToNegativeZ()&&c->FindCaptureCamera()->GetProjectionMode()==CameraProjectionMode::Orthographic,"saved live HTML top preview");Check(std::abs(o->GetComponent<TransformComponent>()->GetRotation().pitch-90)<.01f,"top preview looks vertically down");}
  VerifyCollisionIsolation(*edit->GetWorld());
  const auto* player=FindPlayer(*edit->GetWorld());Check(player!=nullptr,"authored player");playerID=player->GetObjectID();spawn=player->GetComponent<TransformComponent>()->GetPosition();
  Check(LevelEditorPlay::active==nullptr,"editing does not start gameplay");
  for(const auto& object:edit->GetWorld()->GetGameObjects())if(auto* c=object->GetComponent<LevelCollisionBoxComponent>())if(auto b=c->WorldBounds())if(std::abs(b->minimum.x-320)<.01f&&std::abs((b->minimum.z+b->maximum.z)*.5f-P({380,100,1035}).z)<.01f){shelfID=object->GetObjectID();shelfTransform=object->GetComponent<TransformComponent>()->GetTransform();break;}
  Check(shelfID.IsValid(),"fixture shelf collision");
  Check(session->StartPlay(selection),"editor Play");
  auto view=std::make_unique<TestViewport>();viewport=view.get();viewport->SetWorldContext(play);engine->AddViewport(std::move(view));return true;
 }
 void OnUpdate(const InputState&,float) override
 {
  ++frame;viewport->input={};
  if(frame>=2&&frame<33)viewport->input.PressKey(Key::W);
  if(frame==2){auto* c=LevelEditorPlay::active;Check(c&&c->IsReady(),"BeginPlay activates serialized component");Check(c->GetDoll()&&c->GetDoll()->IsBound(),"serialized prototype animation references");PrototypeConfig expected;Check(LoadPrototypeConfig(expected)&&std::abs(c->GetConfiguredCameraDistance()-expected.cameraDistance)<.01f,"shared prototype camera settings connected");Check(PrototypeMath::Distance(c->GetPlayerPosition(),spawn)<.01f,"uses opened level spawn");Check(c->CanStandAt(spawn)&&c->CanStandAt(P({700,0,1255}))&&!c->CanStandAt(P({700,0,1160}))&&!c->CanStandAt(P({380,0,1035})),"opened map door/wall/furniture clearance");}
  if(frame==33)
  {
   auto* controller=LevelEditorPlay::active;Check(controller->GetPlayerPosition().x>spawn.x+20,"WASD moves Play player");
   Check(controller->GetDoll()->GetPhase()>0,"actual walking drives prototype gait");pausedPhase=controller->GetDoll()->GetPhase();
   Check(PrototypeMath::Distance(edit->GetWorld()->FindGameObject(playerID)->GetComponent<TransformComponent>()->GetPosition(),spawn)<.01f,"edit world stays unchanged");
   paused=controller->GetPlayerPosition();Check(session->SetPaused(true),"editor Pause");
  }
  if(frame>33&&frame<41){viewport->input.PressKey(Key::W);Check(PrototypeMath::Distance(LevelEditorPlay::active->GetPlayerPosition(),paused)<.01f,"Pause freezes movement");Check(LevelEditorPlay::active->GetDoll()->GetPhase()==pausedPhase,"Pause freezes prototype animation");}
  if(frame==41)Check(session->SetPaused(false),"editor Resume");
  if(frame==46){auto* shelf=play->GetWorld()->FindGameObject(shelfID);shelf->GetComponent<TransformComponent>()->SetPosition(shelfTransform.position+Vector3{100,0,0});}
  if(frame==47)Check(LevelEditorPlay::active->CanStandAt(P({380,0,1035}))&&!LevelEditorPlay::active->CanStandAt(P({480,0,1035})),"moving mesh object moves collision on next tick");
  if(frame==48)play->GetWorld()->FindGameObject(shelfID)->GetComponent<TransformComponent>()->SetTransform(shelfTransform);
  if(frame==49)Check(!LevelEditorPlay::active->CanStandAt(P({380,0,1035})),"restored mesh restores collision");
  if(frame==50)
  {
   LevelEditorPlay::active->SetFirstPerson(true);Check(LevelEditorPlay::active->IsFirstPerson(),"first person selection");
   const auto* capture=LevelEditorPlay::active->FindCaptureCamera();Check(std::abs(capture->GetGameObject()->GetComponent<TransformComponent>()->GetPosition().y-110)<.01f,"first person eye height");LevelEditorPlay::active->SetFirstPerson(false);
   const auto* controller=LevelEditorPlay::active;const auto position=controller->GetPlayerPosition();Check(position.x<=665.1f,"authored wall blocks movement");
  }
  if(frame==52)
  {
   const auto feet=LevelEditorPlay::active->GetPlayerPosition();Transform pose;pose.position=feet+Vector3{-45,200,0};
   auto* wall=play->GetWorld()->CreateGameObject(std::string("near wall visibility fixture"),pose);nearWallID=wall->GetObjectID();auto* collision=static_cast<LevelCollisionBoxComponent*>(wall->AddComponent(std::make_unique<LevelCollisionBoxComponent>()));collision->SetHalfExtents({5,200,200});
  }
  if(frame==54)
  {
   auto* controller=LevelEditorPlay::active;Check(controller->GetCameraArmLength()<40,"wall retracts actual Play camera close to teddy");
   Check(AllMeshesVisible(*play->GetWorld()->FindGameObject(playerID)),"close third-person camera keeps player meshes visible");
   Check(controller->FindCaptureCamera()->GetGameObject()->GetComponent<TransformComponent>()->GetRotation().pitch>40,"actual close Play camera frames body");
  }
  if(frame==55)play->GetWorld()->DestroyGameObject(play->GetWorld()->FindGameObject(nearWallID));
  if(frame==60)
  {
   session->StopPlay(selection);Check(LevelEditorPlay::active==nullptr&&!play->GetWorld(),"Stop destroys controller and Play world");
   auto* actor=edit->GetWorld()->FindGameObject(playerID);Check(PrototypeMath::Distance(actor->GetComponent<TransformComponent>()->GetPosition(),spawn)<.01f,"Stop restores editing spawn");
   // Change both the level name and authored spawn. The controller must use the new snapshot.
   editedSpawn=spawn+Vector3{10,0,0};actor->GetComponent<TransformComponent>()->SetPosition(editedSpawn);
   ReplaceArtAndNames(*edit->GetWorld());
   std::filesystem::path renamed;Check(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_Renamed_EditorPlay.level.json",renamed),"roundtrip path");
   Check(::SaveLevel(renamed,*edit->GetWorld()),"save registered player reference");Check(session->OpenLevel(renamed,selection),"open renamed map");Check(session->StartPlay(selection),"Play saved renamed map");
  }
  if(frame==62){auto* c=LevelEditorPlay::active;Check(c&&c->IsReady(),"second Play activates controller");Check(c->GetDoll()&&c->GetDoll()->IsBound(),"animation binding survives rename and art swap");Check(PrototypeMath::Distance(c->GetPlayerPosition(),editedSpawn)<.01f,"edited position and renamed map honored");Check(c->GetInspectionAreaCount()==14&&c->CanStandAt(P({700,0,1255}))&&!c->CanStandAt(P({380,0,1035})),"renamed folders and replacement art preserve floors, doors and furniture");}
  if(frame==90){Hakko::DataHub::RTB_ReadbackTexture request{};request.texId=LevelEditorPlay::active->GetRenderTarget().FindTextureID();Hakko::DataHub::SendRTB(request);}
  if(frame>90)for(const auto& result:Hakko::DataHub::ReadbackResultList)if(result.texId==LevelEditorPlay::active->GetRenderTarget().FindTextureID())
  {
   Check(result.width==1280&&result.height==720&&result.rawData.size()==1280*720*4,"Play camera capture rendered");
   std::filesystem::path image;Check(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_EditorPlay_Preview.ppm",image),"preview path");std::ofstream stream(image,std::ios::binary);stream<<"P6\n1280 720\n255\n";for(std::size_t i=0;i<result.rawData.size();i+=4)stream.write(reinterpret_cast<const char*>(result.rawData.data()+i),3);stream.close();Check(!stream.fail(),"preview write");
   session->StopPlay(selection);Check(LevelEditorPlay::active==nullptr,"second Stop clears controller");Check(originalFile==Read(source),"source map not modified by Play");
   Log::Write(LogLevel::Info,"LV01EditorPlayTest","PASS open / Play / input / independent collision / moving mesh follows collider / art replacement / renamed all objects and folders / Pause / Resume / Stop / save reload / edited spawn / rendered game panel / source unchanged");engine->RequestExit();return;
  }
  if(LevelEditorPlay::active)LevelEditorPlay::active->RouteEditorInput(viewport->input);
  Check(frame<600,"test timeout");
 }
 void OnGui() override{if(LevelEditorPlay::active)LevelEditorPlay::active->DrawPanel();}
 void OnShutdown() noexcept override
 {
  if(session)session->StopPlay(selection);selection.SetWorld(nullptr);session.reset();if(play)play->SetWorld(nullptr);if(edit)edit->SetWorld(nullptr);LevelEditorPlay::host=nullptr;
 }
private:
 static bool AllMeshesVisible(const GameObject& object)
 {
  if(auto* mesh=object.GetComponent<StaticMeshComponent>())if(!mesh->GetStaticMesh())return false;
  for(const auto* child:object.GetChildren())if(!AllMeshesVisible(*child))return false;return true;
 }
 static void VerifyEmptyPlayerAuthoring()
 {
  World world;
  auto* first=world.CreateGameObject(std::string("Empty"),{});
  auto* character=static_cast<BabyDollCharacterComponent*>(first->AddComponent(std::make_unique<BabyDollCharacterComponent>()));
  Check(character->SetBuildPrototype(true),"Empty builds playable teddy");
  Check(first->GetComponent<LevelWalkBodyComponent>()&&world.GetActiveCamera(),"automatic body and camera");
  auto* visual=character->GetVisualRoot();Check(visual&&visual->GetGameObject()->GetComponent<VoxelDollComponent>()->IsBound(),"automatic animation references");
  const auto count=world.GetGameObjects().size();Check(character->SetBuildPrototype(true)&&world.GetGameObjects().size()==count,"repeated build is idempotent");
  auto* second=world.CreateGameObject(std::string("New player"),{});
  auto* replacement=static_cast<BabyDollCharacterComponent*>(second->AddComponent(std::make_unique<BabyDollCharacterComponent>()));
  Check(replacement->SetBuildPrototype(true)&&replacement->SetHeight(96),"replacement player and height");
  Check(std::abs(second->GetComponent<LevelWalkBodyComponent>()->GetHeight()-96)<.01f,"visual height updates body");
  int controllers=0;for(const auto& o:world.GetGameObjects())if(auto* c=o->GetComponent<LevelEditorPlayComponent>()){++controllers;Check(c->GetPlayer()==second->GetComponent<TransformComponent>(),"new teddy becomes controlled player");}
  Check(controllers==1,"reuse single controller");
  auto* enemy=world.CreateGameObject(std::string("Empty Stitch"),{});auto* stitch=static_cast<BabyDollEnemyComponent*>(enemy->AddComponent(std::make_unique<BabyDollEnemyComponent>()));
  Check(stitch->SetBuildPrototype(true),"Empty builds Stitch visual and collision");const auto enemyCount=world.GetGameObjects().size();
  Check(stitch->SetBuildPrototype(true)&&world.GetGameObjects().size()==enemyCount,"Stitch repeated build has no duplicates");
  auto* collision=enemy->GetComponent<LevelCollisionBoxComponent>();Check(collision&&enemy->GetComponent<BoxColliderComponent>(),"Stitch both level and physics collision");
  Check(stitch->SetHeight(240)&&stitch->SetRadius(40),"editable Stitch dimensions");
  Check(std::abs(collision->GetLocalCenter().y-120)<.01f&&std::abs(collision->GetHalfExtents().x-40)<.01f,"Stitch dimensions update collision");
  auto before=collision->WorldBounds();enemy->GetComponent<TransformComponent>()->SetPosition({100,0,200});auto after=collision->WorldBounds();
  Check(before&&after&&PrototypeMath::Distance(after->minimum-before->minimum,{100,0,200})<.01f,"Stitch collision follows root movement");
  const auto selected=second->GetObjectID();std::filesystem::path path;Check(Paths::GetAbsolutePath("Intermediate/AssetPipeline/EmptyPlayerAuthoring.level.json",path),"authoring test path");
  Check(SaveLevel(path,world),"save generated player");World restored;Check(LoadLevel(path,restored).has_value(),"reload generated player");
  auto* target=restored.FindGameObject(selected);Check(target&&target->GetComponent<LevelWalkBodyComponent>(),"body survives reload");
  for(const auto& o:restored.GetGameObjects())if(auto* c=o->GetComponent<LevelEditorPlayComponent>())Check(c->GetPlayer()==target->GetComponent<TransformComponent>(),"player binding survives reload");
  auto* restoredEnemy=restored.FindGameObject(enemy->GetObjectID());Check(restoredEnemy&&restoredEnemy->GetComponent<BabyDollEnemyComponent>()->GetVisualRoot()&&restoredEnemy->GetComponent<LevelCollisionBoxComponent>(),"Stitch appearance and collision survive reload");
  Log::Write(LogLevel::Info,"LV01","PASS Empty player body, animation, camera, replacement and save/reload");
 }
 static void VerifyPrototypePresentation(World& sourceWorld)
 {
  PrototypeConfig config;Check(LoadPrototypeConfig(config),"prototype presentation configuration");
  World fixture;auto snapshot=CaptureWorld(sourceWorld);Check(snapshot&&RestoreWorld(*snapshot,fixture),"presentation fixture clone");
  auto* player=FindLevelWalkPlayer(fixture);auto* doll=FindLevelDoll(*player);Check(doll&&doll->IsBound(),"existing six-part doll binding");
  const auto rootRest=doll->GetGameObject()->GetComponent<TransformComponent>()->GetTransform();const auto legRest=doll->GetLeftLeg()->GetTransform();
  doll->Reset({},false);bool legMoved=false;Vector3 position{};
  for(int i=0;i<20;++i){position.z+=10;doll->Present(position,200,90,90,PlayerMode::Moving,1.0f/60,config);legMoved=legMoved||std::abs(doll->GetLeftLeg()->GetRotation().pitch-legRest.rotation.ToEulerAngles().pitch)>.1f;}
  Check(legMoved&&doll->GetPhase()>0,"prototype walk limb animation");const float held=doll->GetPhase();
  doll->Present(position,0,90,120,PlayerMode::Moving,.1f,config);Check(doll->GetPhase()==held,"blocked/idle position does not advance walking phase");
  Check(std::abs(doll->GetHead()->GetRotation().yaw)>10,"prototype head follows view");
  position.z+=10;doll->Present(position,config.maxSpeed,90,90,PlayerMode::Moving,.2f,config);
  Check(doll->GetGameObject()->GetComponent<TransformComponent>()->GetRotation().pitch>5,"prototype running lean");
  const auto scaled=doll->GetGameObject()->GetComponent<TransformComponent>()->GetScale();Check(std::abs(scaled.x-rootRest.scale.x)<.0001f&&std::abs(scaled.y-rootRest.scale.y)<.0001f,"animation preserves authored 120cm normalization");
  doll->RestoreAuthoredPose();Check(PrototypeMath::Distance(doll->GetLeftLeg()->GetPosition(),legRest.position)<.001f,"restore authored pose");
  auto* object=fixture.CreateGameObject(std::string("prototype camera test"),{});auto* camera=static_cast<CameraComponent*>(object->AddComponent(std::make_unique<CameraComponent>()));
  OrbitCameraComponent orbit;GameplaySpace clear,blocked;blocked.obstacles.push_back({{-200,0,-140},{200,400,-120}});const Vector3 target{0,160,0};
  orbit.Reset(target,0,config);orbit.Present(*camera,target,0,1.0f/60,config,clear,false);const float original=orbit.GetArmLength();
  orbit.Present(*camera,target,0,1.0f/60,config,blocked,false);const float shortened=orbit.GetArmLength();Check(shortened<original-100,"camera retracts before wall");
  orbit.Present(*camera,target,0,0,config,clear,false);Check(std::abs(orbit.GetArmLength()-shortened)<.001f,"zero delta camera holds arm length");
  orbit.Present(*camera,target,0,1.0f/60,config,clear,false);Check(orbit.GetArmLength()>shortened&&orbit.GetArmLength()<original,"camera interpolates return instead of snapping");
  for(int i=0;i<180;++i)orbit.Present(*camera,target,0,1.0f/60,config,clear,false);Check(std::abs(orbit.GetArmLength()-config.cameraDistance)<1,"camera returns to prototype follow distance");
  for(int i=0;i<180;++i)orbit.Present(*camera,target,1,1.0f/60,config,clear,false);Check(orbit.GetFov()>config.cameraFov+1&&orbit.GetArmLength()>config.cameraDistance,"running camera distance and FOV blend");
  GameplaySpace closeWall;closeWall.obstacles.push_back({{-200,0,-40},{200,400,-30}});orbit.Reset(target,0,config);orbit.Present(*camera,target,0,1.0f/60,config,closeWall,false);
  const auto resolved=object->GetComponent<TransformComponent>()->GetPosition();FrameLevelPlayerNearWall(*camera,{},120,orbit.GetArmLength());
  Check(PrototypeMath::Distance(resolved,object->GetComponent<TransformComponent>()->GetPosition())<.001f,"near wall framing preserves camera collision position");
  Check(object->GetComponent<TransformComponent>()->GetRotation().pitch>45&&camera->GetVerticalFovDegrees()>90,"near wall camera looks down to keep teddy framed");
  Log::Write(LogLevel::Info,"LV01PresentationTest","PASS existing rig walk/run/head pose, stationary gait, preserved scale, authored pose restore; camera wall retraction/smooth return/paused arm/run blend");
 }
 Vector3 P(Vector3 point) const{return HtmlToLevelPosition(*edit->GetWorld(),point);}
 static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string("Editor Play test: ")+message);}
 static std::string Read(const std::filesystem::path& path){std::ifstream stream(path,std::ios::binary);return {std::istreambuf_iterator<char>(stream),{}};}
 static const GameObject* FindPlayer(const World& world){for(const auto& o:world.GetGameObjects())if(o->GetComponent<LevelWalkBodyComponent>())return o.get();return nullptr;}
 static void ReplaceArtAndNames(World& world)
 {
  const auto replacement=AssetManager::Get().LoadStaticMesh("Game/Content/BabyDoll/VoxelDoll/Head.gltf|#0");Check(replacement!=nullptr,"replacement art mesh");
  int index=0;bool removed=false;
  for(const auto& object:world.GetGameObjects())
  {
   object->SetName("Art object "+std::to_string(index++));if(!object->GetParent())object->SetFolderPath("Art/Renamed folders");
   if(auto* mesh=object->GetComponent<StaticMeshComponent>())
   {
    if(!removed&&object->GetComponent<LevelCollisionBoxComponent>()){Check(object->RemoveComponent(mesh),"remove visual component without removing collision");removed=true;}
    else mesh->SetStaticMesh(replacement);
   }
  }
  world.SetFolderPaths({"Art","Art/Renamed folders"});
 }
 static void VerifyCollisionIsolation(World& sourceWorld)
 {
  auto snapshot=CaptureWorld(sourceWorld);Check(snapshot.has_value(),"capture collision fixture");World fixture;Check(RestoreWorld(*snapshot,fixture),"restore collision fixture");
  struct Record{ObjectID id;PrototypeObstacle box;bool floor,move,camera;std::string area;};std::vector<Record> records;
  for(const auto& o:fixture.GetGameObjects())if(auto* c=o->GetComponent<LevelCollisionBoxComponent>())if(auto box=c->WorldBounds())records.push_back({o->GetObjectID(),*box,c->GetWalkableFloor(),c->GetBlocksMovement(),c->GetBlocksCamera(),c->GetAreaName()});
  Check(records.size()>200,"authored collision volumes");ReplaceArtAndNames(fixture);
  std::filesystem::path path;Check(Paths::GetAbsolutePath("Intermediate/AssetPipeline/LV01_ArtSwap_Collision.level.json",path),"collision fixture path");Check(::SaveLevel(path,fixture),"save independent collision and references");World restored;Check(LoadLevel(path,restored).has_value(),"reload replacement art");
  for(const auto& r:records)
  {
   auto* object=restored.FindGameObject(r.id);Check(object!=nullptr,"collision object survives art handoff");auto* c=object->GetComponent<LevelCollisionBoxComponent>();Check(c!=nullptr,"collision component survives save");auto box=c->WorldBounds();Check(box.has_value()&&PrototypeMath::Distance(box->minimum,r.box.minimum)<.01f&&PrototypeMath::Distance(box->maximum,r.box.maximum)<.01f,"art replacement leaves authored collision bounds unchanged");Check(c->GetWalkableFloor()==r.floor&&c->GetBlocksMovement()==r.move&&c->GetBlocksCamera()==r.camera&&c->GetAreaName()==r.area,"collision roles survive name and art changes");
  }
  GameplaySpace movement,camera;LevelFloorAreas areas;BuildLevelCollisionSpace(restored,movement,camera,&areas);Check(areas.size()==14&&FindPlayer(restored),"floor labels and player roles independent of names");
  auto* object=restored.CreateGameObject(std::string("collision field fixture"),{});auto* volume=static_cast<LevelCollisionBoxComponent*>(object->AddComponent(std::make_unique<LevelCollisionBoxComponent>()));
  Check(!volume->SetHalfExtents({-1,50,50})&&volume->SetLocalCenter({0,50,0}),"validate authored collision dimensions");
  object->GetComponent<TransformComponent>()->SetPosition({5000,0,5000});volume->SetBlocksCamera(false);BuildLevelCollisionSpace(restored,movement,camera);Check(!movement.IsFree({5000,0,5000},30,120)&&camera.CameraDistance({4800,50,5000},{1,0,0},400,1)>399,"camera response independent of movement response");
  volume->SetBlocksMovement(false);volume->SetBlocksCamera(true);BuildLevelCollisionSpace(restored,movement,camera);Check(movement.IsFree({5000,0,5000},30,120)&&camera.CameraDistance({4800,50,5000},{1,0,0},400,1)<200,"camera only collision");
  volume->SetEnabled(false);BuildLevelCollisionSpace(restored,movement,camera);Check(camera.CameraDistance({4800,50,5000},{1,0,0},400,1)>399,"disabled authored collision");
  volume->SetEnabled(true);auto* parent=restored.CreateGameObject(std::string("parent fixture"),{});Check(object->SetParent(parent),"parent collision object");const auto before=volume->WorldBounds();parent->GetComponent<TransformComponent>()->SetPosition({17,0,23});const auto after=volume->WorldBounds();Check(before&&after&&PrototypeMath::Distance(after->minimum-before->minimum,{17,0,23})<.01f,"collision follows parent transform");
  Log::Write(LogLevel::Info,"LV01CollisionTest","PASS all collision bounds survive replacing every mesh, removing a visual, renaming every object/folder and save/reload; transform hierarchy and response flags verified");
 }
 Engine* engine=nullptr;WorldContext *edit=nullptr,*play=nullptr;std::unique_ptr<EditorWorldSession> session;EditorSelection selection;TestViewport* viewport=nullptr;
 std::filesystem::path source;std::string originalFile;ObjectID playerID,shelfID,nearWallID;Vector3 spawn,paused,editedSpawn;Transform shelfTransform;int frame=0;float pausedPhase=0;
};
