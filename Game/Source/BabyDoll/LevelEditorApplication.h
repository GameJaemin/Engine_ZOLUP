#pragma once
#include "EditorApplication.h"
#include "LevelEditorPlayComponent.h"

// Game-side composition of the unmodified editor, including its original Play toolbar.
class LevelEditorApplication final : public IApplication
{
public:
 bool UsesGui() const noexcept override{return editor.UsesGui();}
 bool OnInitialize(Engine& engine) override{LevelEditorPlay::host=&engine;return editor.OnInitialize(engine);}
 void OnUpdate(const InputState& input,float dt) override{if(LevelEditorPlay::active)LevelEditorPlay::active->RouteEditorInput(input);editor.OnUpdate(input,dt);}
 void OnGui() override{editor.OnGui();if(LevelEditorPlay::active)LevelEditorPlay::active->DrawPanel();else for(auto* level:LevelEditorPlay::loaded)if(level->GetHtmlYToNegativeZ()&&!level->HasBegunPlay()){level->DrawEditorTopPreview();break;}}
 void OnCloseRequested(Engine& engine) override{editor.OnCloseRequested(engine);}
 void OnShutdown() noexcept override{editor.OnShutdown();LevelEditorPlay::host=nullptr;}
private:
 EditorApplication editor;
};
