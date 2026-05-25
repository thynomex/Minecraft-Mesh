#include "sdk.h"
#include "strayCache.h"
#include "../java/java.h"
#include "../java/jni_scope.h"
#include "../utilities/logger.h"
#include <vector>
#include <string>
#include <cstring>
#include <Windows.h>

// ─── Cached discovered field names ──────────────────────────────────────────
std::string SDK::s_mcInstanceField;     // static field holding the MC singleton
std::string SDK::s_minecraftClassSignature = "Lave;";
std::string SDK::s_theWorldField;       // instance field for theWorld
std::string SDK::s_thePlayerField;      // instance field for thePlayer
std::string SDK::s_gameSettingsField;   // instance field for gameSettings
std::string SDK::s_loadedEntityListField; // World.loadedEntityList
std::string SDK::s_gammaField;          // gammaSetting in GameSettings

static bool ShouldLogMappingDetails() {
    static int enabled = -1;
    if (enabled == -1) {
        char value[8] = {};
        enabled = GetEnvironmentVariableA("MESH_MAPPING_DEBUG", value, sizeof(value)) > 0 ? 1 : 0;
    }
    return enabled == 1;
}

// ─── Reflection helpers ─────────────────────────────────────────────────────
struct FieldInfo {
    std::string name;
    std::string typeName;
    bool isStatic;
};

static std::vector<FieldInfo> GetAllFields(JNIEnv* env, jclass clazz) {
    std::vector<FieldInfo> result;
    if (!env || !clazz)
        return result;

    JniScope scope(env, 64);
    if (!scope.ok())
        return result;

    jclass classClass = JNI_OR_NULL(env, env->FindClass("java/lang/Class"));
    jclass fieldClass = JNI_OR_NULL(env, env->FindClass("java/lang/reflect/Field"));
    jclass modClass   = JNI_OR_NULL(env, env->FindClass("java/lang/reflect/Modifier"));
    if (!classClass || !fieldClass || !modClass)
        return result;

    jmethodID getDeclaredFields = JNI_OR_NULL(env, env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;"));
    jmethodID classGetName      = JNI_OR_NULL(env, env->GetMethodID(classClass, "getName", "()Ljava/lang/String;"));
    jmethodID fName             = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "getName", "()Ljava/lang/String;"));
    jmethodID fType             = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "getType", "()Ljava/lang/Class;"));
    jmethodID fMods             = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "getModifiers", "()I"));
    jmethodID isStaticMod       = JNI_OR_NULL(env, env->GetStaticMethodID(modClass, "isStatic", "(I)Z"));
    if (!getDeclaredFields || !classGetName || !fName || !fType || !fMods || !isStaticMod)
        return result;

    jobjectArray fields = (jobjectArray)JNI_OR_NULL(env, env->CallObjectMethod(clazz, getDeclaredFields));
    if (!fields)
        return result;

    jint count = env->GetArrayLength(fields);
    for (jint i = 0; i < count; i++) {
        // Per-iteration frame keeps the local-ref table bounded even on huge classes.
        JniScope iter(env, 16);
        if (!iter.ok()) break;

        jobject field = JNI_OR_NULL(env, env->GetObjectArrayElement(fields, i));
        if (!field) continue;

        FieldInfo fi;

        jstring nameStr = (jstring)JNI_OR_NULL(env, env->CallObjectMethod(field, fName));
        if (nameStr) {
            const char* nc = env->GetStringUTFChars(nameStr, nullptr);
            if (nc) {
                fi.name = nc;
                env->ReleaseStringUTFChars(nameStr, nc);
            }
        }

        jclass ft = (jclass)JNI_OR_NULL(env, env->CallObjectMethod(field, fType));
        if (ft) {
            jstring tnStr = (jstring)JNI_OR_NULL(env, env->CallObjectMethod(ft, classGetName));
            if (tnStr) {
                const char* tnc = env->GetStringUTFChars(tnStr, nullptr);
                if (tnc) {
                    fi.typeName = tnc;
                    env->ReleaseStringUTFChars(tnStr, tnc);
                }
            }
        }

        if (fi.name.empty() || fi.typeName.empty())
            continue;

        jint mods = env->CallIntMethod(field, fMods);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }
        fi.isStatic = env->CallStaticBooleanMethod(modClass, isStaticMod, mods) == JNI_TRUE;
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            continue;
        }

        result.push_back(std::move(fi));
    }

    return result;
}

static jobject GetFieldValueByName(JNIEnv* env, jclass clazz, const std::string& fieldName, bool isStatic) {
    if (!env || !clazz)
        return nullptr;

    JniScope scope(env, 16);
    if (!scope.ok())
        return nullptr;

    jclass classClass = JNI_OR_NULL(env, env->FindClass("java/lang/Class"));
    jclass fieldClass = JNI_OR_NULL(env, env->FindClass("java/lang/reflect/Field"));
    if (!classClass || !fieldClass)
        return nullptr;

    jmethodID getDeclaredField = JNI_OR_NULL(env, env->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;"));
    jmethodID setAccessible    = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "setAccessible", "(Z)V"));
    jmethodID getField         = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;"));
    if (!getDeclaredField || !setAccessible || !getField)
        return nullptr;

    jstring jname = env->NewStringUTF(fieldName.c_str());
    jobject field = JNI_OR_NULL(env, env->CallObjectMethod(clazz, getDeclaredField, jname));
    if (!field)
        return nullptr;

    JNI_CHECKED(env, env->CallVoidMethod(field, setAccessible, JNI_TRUE));
    // Static fields are looked up with null receiver — this overload is only ever
    // called with isStatic=true today; instance reads should use GetInstanceFieldValueByName.
    (void)isStatic;
    jobject value = JNI_OR_NULL(env, env->CallObjectMethod(field, getField, (jobject)nullptr));

    // PopLocalFrame in JniScope will release every intermediate ref, including
    // `value`'s frame entry. Re-publish it to the caller's frame.
    return value ? scope.env()->NewLocalRef(value) : nullptr;
}

static jobject GetInstanceFieldValueByName(JNIEnv* env, jclass clazz, jobject instance, const std::string& fieldName) {
    if (!env || !clazz)
        return nullptr;

    JniScope scope(env, 16);
    if (!scope.ok())
        return nullptr;

    jclass classClass = JNI_OR_NULL(env, env->FindClass("java/lang/Class"));
    jclass fieldClass = JNI_OR_NULL(env, env->FindClass("java/lang/reflect/Field"));
    if (!classClass || !fieldClass)
        return nullptr;

    jmethodID getDeclaredField = JNI_OR_NULL(env, env->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;"));
    jmethodID setAccessible    = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "setAccessible", "(Z)V"));
    jmethodID getField         = JNI_OR_NULL(env, env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;"));
    if (!getDeclaredField || !setAccessible || !getField)
        return nullptr;

    jstring jname = env->NewStringUTF(fieldName.c_str());
    jobject field = JNI_OR_NULL(env, env->CallObjectMethod(clazz, getDeclaredField, jname));
    if (!field)
        return nullptr;

    JNI_CHECKED(env, env->CallVoidMethod(field, setAccessible, JNI_TRUE));
    jobject value = JNI_OR_NULL(env, env->CallObjectMethod(field, getField, instance));

    return value ? env->NewLocalRef(value) : nullptr;
}

// ─── Discover all Minecraft class fields by type ────────────────────────────
bool SDK::DiscoverMappings(JNIEnv* env) {
    if (!StrayCache::minecraftClass) return false;
    
    auto fields = GetAllFields(env, StrayCache::minecraftClass);
    Logger::Info(("MC class has " + std::to_string(fields.size()) + " fields").c_str());
    
    if (ShouldLogMappingDetails()) {
        for (auto& fi : fields) {
            Logger::Info(("  MC." + fi.name + " : " + fi.typeName + (fi.isStatic ? " [static]" : "")).c_str());
        }
    }
    
    // Find the static field whose type is the Minecraft class itself (singleton)
    for (auto& fi : fields) {
        if (fi.isStatic && (fi.typeName == "ave" || fi.typeName == "net.minecraft.client.Minecraft")) {
            s_mcInstanceField = fi.name;
            s_minecraftClassSignature = fi.typeName == "ave" ? "Lave;" : "Lnet/minecraft/client/Minecraft;";
            Logger::Success(("Discovered MC instance field: '" + fi.name + "'").c_str());
            break;
        }
    }
    
    // Find gameSettings (type avh)
    for (auto& fi : fields) {
        if (!fi.isStatic && (fi.typeName == "avh" || fi.typeName == "net.minecraft.client.settings.GameSettings")) {
            s_gameSettingsField = fi.name;
            Logger::Success(("Discovered gameSettings field: '" + fi.name + "' (type=" + fi.typeName + ")").c_str());
            break;
        }
    }
    
    // For theWorld and thePlayer, we need to identify them by position and heuristics.
    // In 1.8.9 notch mappings, the order in the class is typically:
    //   renderEngine, world (WorldClient), renderGlobal, entityRenderer, 
    //   pointedEntity, effectRenderer, thePlayer (EntityPlayerSP), 
    //   renderViewEntity (EntityLivingBase), objectMouseOver, ...
    //
    // Strategy: We know gameSettings type (avh). We look for non-static object fields
    // that are NOT java/com/org types, NOT primitives, NOT arrays, NOT avh.
    // Then we try to match by checking if the field's class extends known base classes.
    
    // Collect all candidate non-static object fields (obfuscated MC types only)
    struct CandidateField {
        std::string name;
        std::string typeName;
    };
    std::vector<CandidateField> mcObjectFields;
    
    for (auto& fi : fields) {
        if (fi.isStatic) continue;
        if (fi.typeName == "boolean" || fi.typeName == "int" || fi.typeName == "long" || 
            fi.typeName == "float" || fi.typeName == "double" || fi.typeName == "byte" ||
            fi.typeName == "char" || fi.typeName == "short") continue;
        if (fi.typeName.find("[") != std::string::npos) continue;
        if (fi.typeName.find("java.") != std::string::npos) continue;
        if (fi.typeName.find("com.") != std::string::npos) continue;
        if (fi.typeName.find("org.") != std::string::npos) continue;
        if (fi.typeName == "avh") continue; // gameSettings - already found
        
        mcObjectFields.push_back({fi.name, fi.typeName});
    }
    
    Logger::Info(("Found " + std::to_string(mcObjectFields.size()) + " MC-typed object fields").c_str());
    
    // Now check each candidate's class hierarchy to find World and Player
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getSuperclass = env->GetMethodID(classClass, "getSuperclass", "()Ljava/lang/Class;");
    jmethodID classGetName = env->GetMethodID(classClass, "getName", "()Ljava/lang/String;");
    
    for (auto& cf : mcObjectFields) {
        // Get the class object for this type
        std::string classPath = cf.typeName;
        // Replace dots with slashes for JNI
        for (char& c : classPath) { if (c == '.') c = '/'; }
        
        jclass candidateClass = StrayCache::FindClass(env, classPath.c_str());
        if (!candidateClass) {
            env->ExceptionClear();
            continue;
        }
        
        // Walk up the class hierarchy
        std::string hierarchy;
        jclass current = candidateClass;
        int depth = 0;
        while (current && depth < 10) {
            jstring cn = (jstring)env->CallObjectMethod(current, classGetName);
            const char* cnc = env->GetStringUTFChars(cn, nullptr);
            if (depth > 0) hierarchy += " -> ";
            hierarchy += cnc;
            env->ReleaseStringUTFChars(cn, cnc);
            env->DeleteLocalRef(cn);
            
            // Check if this class IS or extends our known classes
            if (StrayCache::worldClass && env->IsAssignableFrom(current, StrayCache::worldClass)) {
                if (s_theWorldField.empty()) {
                    s_theWorldField = cf.name;
                    Logger::Success(("Discovered theWorld field: '" + cf.name + "' (type=" + cf.typeName + ", hierarchy: " + hierarchy + ")").c_str());
                }
            }
            if (StrayCache::entityPlayerSPClass && env->IsAssignableFrom(current, StrayCache::entityPlayerSPClass)) {
                if (s_thePlayerField.empty()) {
                    s_thePlayerField = cf.name;
                    Logger::Success(("Discovered thePlayer field: '" + cf.name + "' (type=" + cf.typeName + ", hierarchy: " + hierarchy + ")").c_str());
                }
            }
            if (StrayCache::entityLivingBaseClass && env->IsAssignableFrom(current, StrayCache::entityLivingBaseClass)) {
                // Could be thePlayer or renderViewEntity
                if (s_thePlayerField.empty() && cf.typeName != "pk") { // pk is EntityLivingBase itself
                    // Only assign if it's a more specific subclass
                    Logger::Info(("Candidate player field: '" + cf.name + "' (type=" + cf.typeName + ")").c_str());
                }
            }
            
            current = (jclass)env->CallObjectMethod(current, getSuperclass);
            depth++;
        }
        
        env->DeleteLocalRef(candidateClass);
    }
    
    env->DeleteLocalRef(classClass);
    
    // If we still don't have thePlayer, try fields whose type is assignable from EntityPlayerSP
    if (s_thePlayerField.empty() && StrayCache::entityPlayerSPClass) {
        for (auto& cf : mcObjectFields) {
            std::string classPath = cf.typeName;
            for (char& c : classPath) { if (c == '.') c = '/'; }
            jclass candidateClass = StrayCache::FindClass(env, classPath.c_str());
            if (!candidateClass) { env->ExceptionClear(); continue; }
            
            // Check if EntityPlayerSP is assignable FROM this class (i.e., this class is a superclass)
            // OR if this class IS EntityPlayerSP
            if (env->IsSameObject(candidateClass, StrayCache::entityPlayerSPClass)) {
                s_thePlayerField = cf.name;
                Logger::Success(("Discovered thePlayer field (exact match): '" + cf.name + "'").c_str());
                env->DeleteLocalRef(candidateClass);
                break;
            }
            env->DeleteLocalRef(candidateClass);
        }
    }
    
    if (StrayCache::worldClass) {
        auto worldFields = GetAllFields(env, StrayCache::worldClass);
        Logger::Info(("World class has " + std::to_string(worldFields.size()) + " fields").c_str());

        for (auto& fi : worldFields) {
            if (fi.typeName == "java.util.List") {
                if (ShouldLogMappingDetails())
                    Logger::Info(("  World list field: '" + fi.name + "'").c_str());
                if (fi.name == "f" || fi.name == "loadedEntityList" || fi.name == "field_72996_f") {
                    s_loadedEntityListField = fi.name;
                    Logger::Success(("Discovered loadedEntityList field: '" + fi.name + "'").c_str());
                }
            }
        }

        if (s_loadedEntityListField.empty()) {
            for (auto& fi : worldFields) {
                if (fi.typeName == "java.util.List") {
                    s_loadedEntityListField = fi.name;
                    Logger::Warn(("Using first World java.util.List field as loadedEntityList fallback: '" + fi.name + "'").c_str());
                    break;
                }
            }
        }
    }

    // Now discover GameSettings gamma field
    if (StrayCache::gameSettingsClass) {
        auto gsFields = GetAllFields(env, StrayCache::gameSettingsClass);
        Logger::Info(("GameSettings has " + std::to_string(gsFields.size()) + " fields").c_str());
        
        for (auto& fi : gsFields) {
            if (fi.typeName == "float") {
                if (ShouldLogMappingDetails())
                    Logger::Info(("  GS float field: '" + fi.name + "'").c_str());
            }
        }
    }
    
    return !s_mcInstanceField.empty();
}

// ─── Try to get the MC instance using discovered field name ─────────────────
jobject SDK::TryGetInstance(JNIEnv* env) {
    static int callCount = 0;
    callCount++;
    bool verbose = (callCount <= 3) || (callCount % 120 == 0); // Log first 3 calls then every 2 seconds
    
    // Method 1: Call static method ave.A() -> returns Minecraft instance
    // This is func_71410_x / getMinecraft() in MCP mappings
    {
        jmethodID mid = env->GetStaticMethodID(StrayCache::minecraftClass, "A", ("()" + s_minecraftClassSignature).c_str());
        if (mid) {
            if (verbose) Logger::Info("TryGetInstance: Found ave.A() method, calling...");
            jobject val = env->CallStaticObjectMethod(StrayCache::minecraftClass, mid);
            if (env->ExceptionCheck()) {
                if (verbose) {
                    Logger::Error("TryGetInstance: ave.A() threw exception!");
                    env->ExceptionDescribe();
                }
                env->ExceptionClear();
            } else if (val) {
                static bool logged = false;
                if (!logged) {
                    Logger::Success("Got MC instance via ave.A() [getMinecraft]");
                    logged = true;
                }
                return val;
            } else {
                if (verbose) Logger::Warn("TryGetInstance: ave.A() returned null (MC not initialized yet)");
            }
        } else {
            env->ExceptionClear();
            if (verbose) Logger::Warn("TryGetInstance: ave.A() method NOT found! Trying alternate names...");
            
            // Try other possible method names for getMinecraft
            const char* altNames[] = { "a", "B", "C", "getMinecraft", "func_71410_x" };
            for (const char* name : altNames) {
                jmethodID altMid = env->GetStaticMethodID(StrayCache::minecraftClass, name, ("()" + s_minecraftClassSignature).c_str());
                if (altMid) {
                    jobject val = env->CallStaticObjectMethod(StrayCache::minecraftClass, altMid);
                    if (!env->ExceptionCheck() && val) {
                        Logger::Success(("Got MC instance via ave." + std::string(name) + "()").c_str());
                        return val;
                    }
                    env->ExceptionClear();
                }
                env->ExceptionClear();
            }
        }
    }
    
    // Method 2: Direct JNI static field access (fastest path)
    if (!s_mcInstanceField.empty()) {
        jfieldID mcField = env->GetStaticFieldID(StrayCache::minecraftClass, s_mcInstanceField.c_str(), s_minecraftClassSignature.c_str());
        if (mcField) {
            jobject val = env->GetStaticObjectField(StrayCache::minecraftClass, mcField);
            if (val) {
                static bool logged = false;
                if (!logged) {
                    Logger::Success(("Got MC instance via JNI field '" + s_mcInstanceField + "'").c_str());
                    logged = true;
                }
                return val;
            } else {
                if (verbose) Logger::Warn(("TryGetInstance: JNI field '" + s_mcInstanceField + "' is null").c_str());
            }
        } else {
            env->ExceptionClear();
            if (verbose) Logger::Error(("TryGetInstance: GetStaticFieldID failed for '" + s_mcInstanceField + "'").c_str());
        }
    }
    
    // Method 3: Reflection-based Field.get(null)
    if (!s_mcInstanceField.empty()) {
        jclass classClass = env->FindClass("java/lang/Class");
        jmethodID getDeclaredField = env->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
        jclass fieldClass = env->FindClass("java/lang/reflect/Field");
        jmethodID setAccessible = env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
        jmethodID getField = env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
        
        jstring jname = env->NewStringUTF(s_mcInstanceField.c_str());
        jobject field = env->CallObjectMethod(StrayCache::minecraftClass, getDeclaredField, jname);
        env->DeleteLocalRef(jname);
        
        if (field && !env->ExceptionCheck()) {
            env->CallVoidMethod(field, setAccessible, JNI_TRUE);
            jobject val = env->CallObjectMethod(field, getField, nullptr);
            
            if (env->ExceptionCheck()) {
                if (verbose) {
                    Logger::Error("TryGetInstance: reflection Field.get() threw exception");
                    env->ExceptionDescribe();
                }
                env->ExceptionClear();
            }
            
            env->DeleteLocalRef(field);
            env->DeleteLocalRef(fieldClass);
            env->DeleteLocalRef(classClass);
            
            if (val) {
                static bool logged = false;
                if (!logged) {
                    Logger::Success(("Got MC instance via reflection '" + s_mcInstanceField + "'").c_str());
                    logged = true;
                }
                return val;
            } else {
                if (verbose) Logger::Warn(("TryGetInstance: reflection field '" + s_mcInstanceField + "' value is null").c_str());
            }
        } else {
            if (verbose) Logger::Error("TryGetInstance: reflection getDeclaredField failed");
            env->ExceptionClear();
        }
        env->DeleteLocalRef(fieldClass);
        env->DeleteLocalRef(classClass);
    }
    
    // Method 4: Scan ALL threads for one that has a non-null MC instance
    // This handles the case where we're on the wrong thread/classloader
    if (verbose) {
        Logger::Info("TryGetInstance: Attempting thread scan...");
        
        jclass threadClass = env->FindClass("java/lang/Thread");
        jmethodID getAllStackTraces = env->GetStaticMethodID(threadClass, "getAllStackTraces", "()Ljava/util/Map;");
        if (getAllStackTraces) {
            jobject threadMap = env->CallStaticObjectMethod(threadClass, getAllStackTraces);
            if (threadMap) {
                jclass mapClass = env->FindClass("java/util/Map");
                jmethodID keySet = env->GetMethodID(mapClass, "keySet", "()Ljava/util/Set;");
                jmethodID mapSize = env->GetMethodID(mapClass, "size", "()I");
                jint numThreads = env->CallIntMethod(threadMap, mapSize);
                Logger::Info(("TryGetInstance: Found " + std::to_string(numThreads) + " Java threads").c_str());
                
                jobject keySetObj = env->CallObjectMethod(threadMap, keySet);
                jclass setClass = env->FindClass("java/util/Set");
                jmethodID toArray = env->GetMethodID(setClass, "toArray", "()[Ljava/lang/Object;");
                jobjectArray threadArray = (jobjectArray)env->CallObjectMethod(keySetObj, toArray);
                
                if (threadArray) {
                    jint threadCount = env->GetArrayLength(threadArray);
                    jmethodID getName = env->GetMethodID(threadClass, "getName", "()Ljava/lang/String;");
                    jmethodID getContextCL = env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
                    
                    for (jint i = 0; i < threadCount; i++) {
                        jobject thread = env->GetObjectArrayElement(threadArray, i);
                        if (!thread) continue;
                        
                        jstring tname = (jstring)env->CallObjectMethod(thread, getName);
                        const char* tnameChars = env->GetStringUTFChars(tname, nullptr);
                        
                        // Check if this is the main/client thread
                        if (strstr(tnameChars, "Client") || strstr(tnameChars, "main") || strstr(tnameChars, "Server")) {
                            Logger::Info(("TryGetInstance: Found thread '" + std::string(tnameChars) + "'").c_str());
                            
                            // Try getting context class loader from this thread
                            jobject cl = env->CallObjectMethod(thread, getContextCL);
                            if (cl) {
                                Logger::Info(("TryGetInstance: Thread '" + std::string(tnameChars) + "' has ClassLoader").c_str());
                            }
                        }
                        
                        env->ReleaseStringUTFChars(tname, tnameChars);
                        env->DeleteLocalRef(tname);
                        env->DeleteLocalRef(thread);
                    }
                    env->DeleteLocalRef(threadArray);
                }
                env->DeleteLocalRef(keySetObj);
                env->DeleteLocalRef(setClass);
                env->DeleteLocalRef(mapClass);
                env->DeleteLocalRef(threadMap);
            }
        }
        env->DeleteLocalRef(threadClass);
    }
    
    // All methods failed — log once per 2 seconds
    static int failCount = 0;
    if (failCount++ % 120 == 0) {
        Logger::Warn(("TryGetInstance: all methods returned null (attempt " + std::to_string(failCount) + ")").c_str());
    }
    return nullptr;
}

bool SDK::Init() {
    JNIEnv* env = Java::GetEnv();
    if (!env) {
        Logger::Error("Failed to get JNIEnv");
        return false;
    }
    
    StrayCache::Init(env);
    
    if (!StrayCache::minecraftClass) {
        Logger::Error("Failed to find Minecraft class (ave)");
        return false;
    }
    Logger::Info("Minecraft class (ave) found");
    
    if (StrayCache::entityPlayerSPClass)
        Logger::Info("EntityPlayerSP class (wn) found");
    if (StrayCache::entityClass)
        Logger::Info("Entity class (pr) found");
    
    // Discover all field mappings via reflection
    Logger::Info("Discovering field mappings via reflection...");
    DiscoverMappings(env);
    
    // Try to get MC instance
    jobject mc = TryGetInstance(env);
    if (mc) {
        StrayCache::mcInstance = env->NewGlobalRef(mc);
        env->DeleteLocalRef(mc);
    } else {
        Logger::Warn("Minecraft instance not available yet — will retry on render thread");
    }
    
    return true;
}

void SDK::Shutdown() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return;
    // Defensive frame so cleanup work cannot leak refs or leave a pending
    // exception that would poison whatever runs after us.
    JniScope scope(env, 16);
    StrayCache::Cleanup(env);
}
