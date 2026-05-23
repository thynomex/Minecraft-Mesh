#include "modulehandler.h"
#include "modules/movement/sprint/sprint.h"
#include "modules/combat/velocity/velocity.h"
#include "modules/utility/arraylist/arrayList.h"
#include "modules/visuals/fullbright/fullbright.h"
#include "modules/visuals/watermark/watermark.h"
#include "modules/visuals/esp/esp.h"
#include "modules/visuals/radar/radar.h"
#include "modules/visuals/nametags/nametags.h"

void RegisterModules() {
    // Combat
    ModuleManager::RegisterModule(std::make_shared<Velocity>());
    
    // Movement
    ModuleManager::RegisterModule(std::make_shared<Sprint>());
    
    // Visuals
    ModuleManager::RegisterModule(std::make_shared<ArrayList>());
    ModuleManager::RegisterModule(std::make_shared<FullBright>());
    ModuleManager::RegisterModule(std::make_shared<Watermark>());
    ModuleManager::RegisterModule(std::make_shared<ESP>());
    ModuleManager::RegisterModule(std::make_shared<Nametags>());
    ModuleManager::RegisterModule(std::make_shared<Radar>());
}
