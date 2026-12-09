#include "StitchVisualTests.h"
#include "StitchVisualComponent.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
void RunStitchVisualTests(StitchVisualComponent& visual){
 auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);std::printf("[PASS] %s\n",text);};
 check(visual.ConfigureOpening(1500,650,.9f,.55f),"v5 tentacle data accepted");visual.Reset();
 visual.Present(StitchState::Chase,StitchAction::Moving,1500,0,.5f);
 check(visual.GetOpening()==0,"tentacles stay closed at OpenStartDist");
 visual.Present(StitchState::Chase,StitchAction::Moving,650,0,.5f);
 check(std::abs(visual.GetOpening()-.45f)<.001f,"tentacles open at the authored speed");
 visual.Present(StitchState::Chase,StitchAction::Moving,650,0,1);
 check(visual.GetOpening()==1,"tentacles fully open at OpenFullDist");
 visual.Present(StitchState::Patrol,StitchAction::Moving,650,0,.5f);
 check(std::abs(visual.GetOpening()-.725f)<.001f,"patrol closes tentacles at the authored speed");
 check(!visual.ConfigureOpening(500,650,.9f,.55f),"inverted opening distances rejected");visual.Reset();
}
