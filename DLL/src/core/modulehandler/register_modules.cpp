#include "modulehandler.h"
#include "modules/movement/fastplace/fastplace.h"
#include "modules/movement/snaptap/snaptap.h"
#include "modules/movement/bridgeassist/bridgeassist.h"
#include "modules/combat/velocity/velocity.h"
#include "modules/combat/autoclicker/autoclicker.h"
#include "modules/combat/blockhit/blockhit.h"
#include "modules/combat/aimassist/aimassist.h"
#include "modules/combat/silentaim/silentaim.h"
#include "modules/combat/sprintreset/sprintreset.h"
#include "modules/combat/hitselect/hitselect.h"
#include "modules/utility/friends/friends.h"
#include "modules/utility/teams/teams.h"
#include "modules/utility/autotool/autotool.h"
#include "modules/utility/antibot/antibot.h"
#include "modules/utility/altmanager/altmanager.h"
#include "modules/visuals/hud/hud.h"
#include "modules/visuals/esp/esp.h"
#include "modules/visuals/radar/radar.h"
#include "modules/visuals/nametags/nametags.h"
#include "modules/visuals/itemesp/itemesp.h"
#include "modules/visuals/chestesp/chestesp.h"
#include "modules/visuals/blockesp/blockesp.h"
#include "modules/visuals/pointers/pointers.h"
#include "modules/visuals/indicators/indicators.h"
#include "modules/visuals/trajectories/trajectories.h"
#include "modules/visuals/gui/gui.h"

void RegisterModules() {
    // Combat
    ModuleManager::RegisterModule(std::make_shared<Velocity>());
    ModuleManager::RegisterModule(std::make_shared<SilentAim>());
    ModuleManager::RegisterModule(std::make_shared<AutoClicker>());
    ModuleManager::RegisterModule(std::make_shared<BlockHit>());
    ModuleManager::RegisterModule(std::make_shared<AimAssist>());
    ModuleManager::RegisterModule(std::make_shared<SprintReset>());
    ModuleManager::RegisterModule(std::make_shared<HitSelect>());
    
    // Movement
    ModuleManager::RegisterModule(std::make_shared<FastPlace>());
    ModuleManager::RegisterModule(std::make_shared<SnapTap>());
    ModuleManager::RegisterModule(std::make_shared<BridgeAssist>());
    
    // Visuals
    ModuleManager::RegisterModule(std::make_shared<GuiModule>());
    ModuleManager::RegisterModule(std::make_shared<HUD>());
    ModuleManager::RegisterModule(std::make_shared<ESP>());
    ModuleManager::RegisterModule(std::make_shared<Nametags>());
    ModuleManager::RegisterModule(std::make_shared<Radar>());
    ModuleManager::RegisterModule(std::make_shared<ItemESP>());
    ModuleManager::RegisterModule(std::make_shared<ChestESP>());
    ModuleManager::RegisterModule(std::make_shared<BlockESP>());
    ModuleManager::RegisterModule(std::make_shared<Pointers>());
    ModuleManager::RegisterModule(std::make_shared<Indicators>());
    ModuleManager::RegisterModule(std::make_shared<Trajectories>());

    // Utility
    ModuleManager::RegisterModule(std::make_shared<FriendsModule>());
    ModuleManager::RegisterModule(std::make_shared<TeamsModule>());
    ModuleManager::RegisterModule(std::make_shared<AutoTool>());
    ModuleManager::RegisterModule(std::make_shared<AntiBot>());
    ModuleManager::RegisterModule(std::make_shared<AltManagerModule>());
}
