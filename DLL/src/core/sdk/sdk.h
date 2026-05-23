#pragma once
#include "../java/java.h"
#include <string>

class SDK {
public:
    static bool Init();
    static void Shutdown();
    
    // Reflection-based field discovery
    static bool DiscoverMappings(JNIEnv* env);
    static jobject TryGetInstance(JNIEnv* env);
    
    // Discovered field names (populated by DiscoverMappings)
    static std::string s_mcInstanceField;
    static std::string s_minecraftClassSignature;
    static std::string s_theWorldField;
    static std::string s_thePlayerField;
    static std::string s_gameSettingsField;
    static std::string s_loadedEntityListField;
    static std::string s_gammaField;
};
