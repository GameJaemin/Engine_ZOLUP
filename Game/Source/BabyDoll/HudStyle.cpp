#include "HudStyle.h"
namespace BabyDollHudStyle {
const char* BodyFont(){return "Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf";}
const char* TitleFont(){return "Game/Content/BabyDoll/UI/ThirdParty/Creepster/Creepster-Regular.ttf";}
std::string KeyImage(Key key){
 const char* name=nullptr;
 switch(key){case Key::S:name="keyboard_s";break;case Key::D:name="keyboard_d";break;
 case Key::W:name="keyboard_w";break;case Key::T:name="keyboard_t";break;
 case Key::Period:name="keyboard_period";break;case Key::Escape:name="keyboard_escape";break;
 case Key::Enter:name="keyboard_enter";break;case Key::MouseRight:name="mouse_right";break;
 default:return {};}
 return std::string("Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/")+name+".png";
}
std::string PanelImage(int r,int c){return "Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_"+std::to_string(r)+std::to_string(c)+".png";}
}
