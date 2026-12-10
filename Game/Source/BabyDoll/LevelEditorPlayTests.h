#pragma once
#include "IApplication.h"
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
 bool OnInitialize(Engine& value) override;
 void OnUpdate(const InputState&,float) override;
 void OnGui() override{if(LevelEditorPlay::active)LevelEditorPlay::active->DrawPanel();}
 void OnShutdown() noexcept override;
private:
 static bool AllMeshesVisible(const GameObject& object);
 static void VerifyEmptyPlayerAuthoring();
 static void VerifyPrototypePresentation(World& sourceWorld);
 Vector3 P(Vector3 point) const{return HtmlToLevelPosition(*edit->GetWorld(),point);}
 static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string("Editor Play test: ")+message);}
 static std::string Read(const std::filesystem::path& path){std::ifstream stream(path,std::ios::binary);return {std::istreambuf_iterator<char>(stream),{}};}
 static const GameObject* FindPlayer(const World& world);
 static void ReplaceArtAndNames(World& world);
 static void VerifyCollisionIsolation(World& sourceWorld);
 Engine* engine=nullptr;WorldContext *edit=nullptr,*play=nullptr;EditorUndoRedo undoRedo;std::unique_ptr<EditorWorldSession> session;EditorSelection selection;TestViewport* viewport=nullptr;
 std::filesystem::path source;std::string originalFile;ObjectID playerID,shelfID,nearWallID;Vector3 spawn,paused,editedSpawn;Transform shelfTransform;int frame=0;float pausedPhase=0;
};
