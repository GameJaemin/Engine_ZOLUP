#include "BabyDollApplication.h"
#include "PlayerUi.h"
#include "Core/Log.h"
#include "LevelScenarioGuide.h"
// Compatibility entry for existing editor tests. Rendering is retained widgets.
void BabyDollApplication::DrawScenario(){
  InputState empty;
  if(!playerUi)HandleWidgetMenu(empty,0);
  UpdateWidgetHud(.15f);UpdateWidgetModals(empty,0);
}
void BabyDollApplication::ReleaseScenarioUi(){
  if(playerUi){playerUi->game.root.Detach();playerUi->modal.root.Detach();playerUi->hud.Detach();playerUi->levelFade.Detach();}
}
