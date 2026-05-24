#include "Minecraft.h"
#include "../../../../java/java.h"
#include "../../../strayCache.h"
#include "../../../sdk.h"
#include "../../../mapping_resolver.h"
#include "../../../../utilities/logger.h"
#include <algorithm>
#include <cctype>

// Helper: get instance field value by name using reflection
static jobject GetFieldByName(JNIEnv* env, jclass clazz, jobject instance, const std::string& fieldName) {
    if (fieldName.empty()) return nullptr;
    
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getDeclaredField = env->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
    jclass fieldClass = env->FindClass("java/lang/reflect/Field");
    jmethodID setAccessible = env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
    jmethodID getField = env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
    
    jstring jname = env->NewStringUTF(fieldName.c_str());
    jobject field = env->CallObjectMethod(clazz, getDeclaredField, jname);
    env->DeleteLocalRef(jname);
    
    if (!field || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) {
            Logger::Error(("GetFieldByName: getDeclaredField('" + fieldName + "') threw exception").c_str());
            env->ExceptionDescribe();
            env->ExceptionClear();
        } else {
            Logger::Error(("GetFieldByName: getDeclaredField('" + fieldName + "') returned null").c_str());
        }
        env->DeleteLocalRef(fieldClass);
        env->DeleteLocalRef(classClass);
        return nullptr;
    }
    
    env->CallVoidMethod(field, setAccessible, JNI_TRUE);
    jobject value = env->CallObjectMethod(field, getField, instance);
    
    if (env->ExceptionCheck()) {
        Logger::Error(("GetFieldByName: Field.get('" + fieldName + "') threw exception").c_str());
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    
    env->DeleteLocalRef(field);
    env->DeleteLocalRef(fieldClass);
    env->DeleteLocalRef(classClass);
    return value;
}

jobject Minecraft::GetInstance() {
    // If we already have a cached instance, verify it's still valid
    if (StrayCache::mcInstance) {
        return StrayCache::mcInstance;
    }
    
    // Retry getting the MC instance — it may not have been available at inject time
    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::minecraftClass) return nullptr;
    
    jobject mc = SDK::TryGetInstance(env);
    if (mc) {
        StrayCache::mcInstance = env->NewGlobalRef(mc);
        env->DeleteLocalRef(mc);
        static bool logged = false;
        if (!logged) {
            Logger::Success("MC instance acquired (lazy init)");
            logged = true;
        }
    }
    return StrayCache::mcInstance;
}

jobject Minecraft::GetThePlayer() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return nullptr;
    
    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return nullptr;
    
    static jfieldID cachedField = nullptr;
    if (!cachedField) {
        cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "h" }, "Lbew;");
        if (!cachedField) {
            env->ExceptionClear();
            if (!SDK::s_thePlayerField.empty()) {
                jobject player = GetFieldByName(env, StrayCache::minecraftClass, mc, SDK::s_thePlayerField);
                if (player) return player;
            }
        }
        if (cachedField)
            Logger::Info("Cached thePlayer field: ave/h (Lbew;)");
    }
    if (cachedField) {
        jobject player = env->GetObjectField(mc, cachedField);
        if (!env->ExceptionCheck() && player)
            return player;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    jobject player = MappingResolver::FindAssignableField(env, mc, McClassId::EntityPlayerSP);
    if (!player)
        player = MappingResolver::FindAssignableField(env, mc, McClassId::EntityPlayer);
    return player;
}

jobject Minecraft::GetTheWorld() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return nullptr;
    
    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return nullptr;
    
    static jfieldID cachedField = nullptr;
    if (!cachedField) {
        cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "f" }, "Lbdb;");
        if (!cachedField) {
            env->ExceptionClear();
            cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "f" }, "Ladm;");
        }
        if (!cachedField) {
            env->ExceptionClear();
            if (!SDK::s_theWorldField.empty()) {
                jobject world = GetFieldByName(env, StrayCache::minecraftClass, mc, SDK::s_theWorldField);
                if (world) return world;
            }
        }
        if (cachedField)
            Logger::Info("Cached theWorld field: ave/f");
    }
    if (cachedField) {
        jobject world = env->GetObjectField(mc, cachedField);
        if (!env->ExceptionCheck() && world)
            return world;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    jobject world = MappingResolver::FindAssignableField(env, mc, McClassId::WorldClient);
    if (!world)
        world = MappingResolver::FindAssignableField(env, mc, McClassId::World);
    return world;
}

jobject Minecraft::GetGameSettings() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return nullptr;
    
    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return nullptr;
    
    static jfieldID cachedField = nullptr;
    if (!cachedField) {
        cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "t" }, "Lavh;");
        if (!cachedField) {
            env->ExceptionClear();
            if (!SDK::s_gameSettingsField.empty()) {
                jobject settings = GetFieldByName(env, StrayCache::minecraftClass, mc, SDK::s_gameSettingsField);
                if (settings) return settings;
            }
        }
        if (cachedField)
            Logger::Info("Cached gameSettings field: ave/t (Lavh;)");
    }
    if (cachedField) {
        jobject settings = env->GetObjectField(mc, cachedField);
        if (!env->ExceptionCheck() && settings)
            return settings;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    return MappingResolver::FindAssignableField(env, mc, McClassId::GameSettings);
}

jobject Minecraft::GetObjectMouseOver() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return nullptr;

    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return nullptr;

    static jfieldID cachedField = nullptr;
    static bool resolved = false;
    if (!resolved) {
        const char* names[] = { "field_71476_x", "objectMouseOver", "s" };
        const char* sigs[] = {
            "Lauh;",
            "Lnet/minecraft/util/MovingObjectPosition;",
            "Ljava/lang/Object;"
        };
        for (const char* name : names) {
            for (const char* sig : sigs) {
                cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, sig);
                if (cachedField) break;
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            if (cachedField) break;
        }
        resolved = true;
    }

    jobject value = cachedField ? env->GetObjectField(mc, cachedField) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        value = nullptr;
    }
    if (value)
        return value;
    return MappingResolver::FindAssignableField(env, mc, McClassId::MovingObjectPosition);
}

bool Minecraft::HasCurrentScreen() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;

    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return false;

    static jfieldID cachedField = nullptr;
    if (!cachedField) {
        cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "field_71462_r" }, "Lnet/minecraft/client/gui/GuiScreen;");
        if (!cachedField) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { "r" }, "Laxu;");
        }
        if (!cachedField) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
    }

    jobject screen = env->GetObjectField(mc, cachedField);
    bool hasScreen = screen != nullptr;
    if (screen) env->DeleteLocalRef(screen);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return hasScreen;
}

bool Minecraft::SetInGameFocus(bool focused) {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;

    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return false;

    static jfieldID focusField = nullptr;
    static bool resolved = false;
    if (!resolved) {
        const char* names[] = { "field_71415_G", "inGameHasFocus", "aw", "aF" };
        for (const char* name : names) {
            focusField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "Z");
            if (focusField) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        resolved = true;
    }

    bool fieldOk = false;
    if (focusField) {
        env->SetBooleanField(mc, focusField, focused ? JNI_TRUE : JNI_FALSE);
        fieldOk = !env->ExceptionCheck();
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (!fieldOk) {
        fieldOk = MappingResolver::SetBooleanFieldAny(env, mc,
            { "field_71415_G", "inGameHasFocus", "aw", "aF" }, focused);
    }

    jclass mouseClass = StrayCache::FindClass(env, "org/lwjgl/input/Mouse");
    jmethodID setGrabbed = mouseClass
        ? env->GetStaticMethodID(mouseClass, "setGrabbed", "(Z)V")
        : nullptr;
    if (setGrabbed) {
        env->CallStaticVoidMethod(mouseClass, setGrabbed, focused ? JNI_TRUE : JNI_FALSE);
        if (env->ExceptionCheck()) env->ExceptionClear();
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    if (mouseClass) env->DeleteLocalRef(mouseClass);

    return fieldOk || setGrabbed;
}

bool Minecraft::IsPlayerUsingItem() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;

    jobject player = GetThePlayer();
    if (!player) return false;

    jclass playerClass = env->GetObjectClass(player);
    static jmethodID isUsingItemMethod = nullptr;
    static bool isUsingItemResolved = false;
    if (!isUsingItemResolved) {
        const char* methodNames[] = { "func_71057_bx", "isUsingItem", "bx", "bF" };
        for (const char* name : methodNames) {
            isUsingItemMethod = MappingResolver::Method(env, playerClass, { name }, "()Z");
            if (isUsingItemMethod) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        isUsingItemResolved = true;
    }

    if (isUsingItemMethod) {
        jboolean usingItem = env->CallBooleanMethod(player, isUsingItemMethod);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            usingItem = JNI_FALSE;
        }
        env->DeleteLocalRef(playerClass);
        env->DeleteLocalRef(player);
        return usingItem == JNI_TRUE;
    }

    static jfieldID itemInUseField = nullptr;
    static bool itemInUseResolved = false;
    if (!itemInUseResolved) {
        const char* fieldNames[] = { "field_71074_e", "itemInUse", "f", "e" };
        for (const char* name : fieldNames) {
            itemInUseField = MappingResolver::Field(env, playerClass, { name }, "Lzx;");
            if (!itemInUseField)
                itemInUseField = MappingResolver::Field(env, playerClass, { name }, "Lnet/minecraft/item/ItemStack;");
            if (itemInUseField) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        itemInUseResolved = true;
    }

    bool usingItem = false;
    if (itemInUseField) {
        jobject itemInUse = env->GetObjectField(player, itemInUseField);
        usingItem = itemInUse != nullptr;
        if (itemInUse) env->DeleteLocalRef(itemInUse);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    env->DeleteLocalRef(playerClass);
    env->DeleteLocalRef(player);
    return usingItem;
}

static std::string NormalizeServerBase(std::string address) {
    std::transform(address.begin(), address.end(), address.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });

    size_t slash = address.find('/');
    if (slash != std::string::npos) address = address.substr(0, slash);
    size_t colon = address.find(':');
    if (colon != std::string::npos) address = address.substr(0, colon);
    while (!address.empty() && (address.back() == ' ' || address.back() == '\t'))
        address.pop_back();
    while (!address.empty() && (address.front() == ' ' || address.front() == '\t'))
        address.erase(address.begin());
    return address;
}

static std::string GetStringFieldByName(JNIEnv* env, jobject obj, jclass clazz, const char* name) {
    jfieldID field = MappingResolver::Field(env, clazz, { name }, "Ljava/lang/String;");
    if (!field) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return "";
    }

    jstring value = (jstring)env->GetObjectField(obj, field);
    if (!value) return "";

    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string result = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    env->DeleteLocalRef(value);
    return result;
}

std::string Minecraft::GetServerBaseAddress() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return "";

    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return "";

    jobject serverData = MappingResolver::GetObjectFieldAny(env, mc,
        { "field_71422_O", "currentServerData", "u", "ad" }, McClassId::ServerData);
    if (!serverData)
        serverData = MappingResolver::FindAssignableField(env, mc, McClassId::ServerData);

    if (!serverData) {
        jclass classClass = env->FindClass("java/lang/Class");
        jclass fieldClass = env->FindClass("java/lang/reflect/Field");
        jmethodID getDeclaredFields = env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
        jmethodID setAccessible = env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
        jmethodID getField = env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");

        jobjectArray fields = (jobjectArray)env->CallObjectMethod(StrayCache::minecraftClass, getDeclaredFields);
        if (fields && !env->ExceptionCheck()) {
            jsize count = env->GetArrayLength(fields);
            for (jsize i = 0; i < count && !serverData; ++i) {
                jobject field = env->GetObjectArrayElement(fields, i);
                env->CallVoidMethod(field, setAccessible, JNI_TRUE);
                jobject value = env->CallObjectMethod(field, getField, mc);
                if (value && !env->ExceptionCheck()) {
                    jclass valueClass = env->GetObjectClass(value);
                    const char* addressFields[] = { "field_78845_b", "serverIP", "b" };
                    for (const char* addressField : addressFields) {
                        std::string candidate = GetStringFieldByName(env, value, valueClass, addressField);
                        if (candidate.find('.') != std::string::npos || candidate.find(':') != std::string::npos) {
                            serverData = value;
                            value = nullptr;
                            break;
                        }
                    }
                    env->DeleteLocalRef(valueClass);
                }
                if (env->ExceptionCheck()) env->ExceptionClear();
                if (value) env->DeleteLocalRef(value);
                env->DeleteLocalRef(field);
            }
            env->DeleteLocalRef(fields);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(fieldClass);
        env->DeleteLocalRef(classClass);
    }

    if (!serverData) return "";

    jclass serverClass = env->GetObjectClass(serverData);
    std::string address;
    const char* addressFields[] = { "field_78845_b", "serverIP", "b" };
    for (const char* fieldName : addressFields) {
        address = GetStringFieldByName(env, serverData, serverClass, fieldName);
        if (!address.empty()) break;
    }

    if (address.empty()) {
        jclass classClass = env->FindClass("java/lang/Class");
        jclass fieldClass = env->FindClass("java/lang/reflect/Field");
        jclass stringClass = env->FindClass("java/lang/String");
        jmethodID getDeclaredFields = env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
        jmethodID setAccessible = env->GetMethodID(fieldClass, "setAccessible", "(Z)V");
        jmethodID getType = env->GetMethodID(fieldClass, "getType", "()Ljava/lang/Class;");
        jmethodID getField = env->GetMethodID(fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");

        jobjectArray fields = (jobjectArray)env->CallObjectMethod(serverClass, getDeclaredFields);
        if (fields && !env->ExceptionCheck()) {
            jsize count = env->GetArrayLength(fields);
            for (jsize i = 0; i < count; ++i) {
                jobject field = env->GetObjectArrayElement(fields, i);
                env->CallVoidMethod(field, setAccessible, JNI_TRUE);
                jobject type = env->CallObjectMethod(field, getType);
                bool isString = type && env->IsSameObject(type, stringClass);
                if (type) env->DeleteLocalRef(type);

                if (isString) {
                    jstring value = (jstring)env->CallObjectMethod(field, getField, serverData);
                    if (value && !env->ExceptionCheck()) {
                        const char* chars = env->GetStringUTFChars(value, nullptr);
                        std::string candidate = chars ? chars : "";
                        if (chars) env->ReleaseStringUTFChars(value, chars);
                        if (candidate.find('.') != std::string::npos || candidate.find(':') != std::string::npos) {
                            address = candidate;
                            env->DeleteLocalRef(value);
                            env->DeleteLocalRef(field);
                            break;
                        }
                        env->DeleteLocalRef(value);
                    }
                    if (env->ExceptionCheck()) env->ExceptionClear();
                }
                env->DeleteLocalRef(field);
            }
            env->DeleteLocalRef(fields);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(stringClass);
        env->DeleteLocalRef(fieldClass);
        env->DeleteLocalRef(classClass);
    }

    env->DeleteLocalRef(serverClass);
    env->DeleteLocalRef(serverData);
    return NormalizeServerBase(address);
}

float Minecraft::GetTimer() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return 1.0f;

    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return 1.0f;
    
    static jfieldID timerField = nullptr;
    static jfieldID partialField = nullptr;
    static jclass timerClass = nullptr;

    if (!timerField) {
        struct Candidate { const char* name; const char* sig; };
        Candidate fields[] = {
            { "field_71428_T", "Lnet/minecraft/util/Timer;" },
            { "timer", "Lnet/minecraft/util/Timer;" },
            { "Y", "Lavl;" }
        };
        for (const auto& candidate : fields) {
            timerField = MappingResolver::Field(env, StrayCache::minecraftClass, { candidate.name }, candidate.sig);
            if (timerField) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    if (!timerField) return 1.0f;

    jobject timer = env->GetObjectField(mc, timerField);
    if (!timer || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return 1.0f;
    }

    if (!timerClass) {
        jclass local = env->GetObjectClass(timer);
        if (local) {
            timerClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
        }
    }

    if (timerClass && !partialField) {
        const char* names[] = { "field_74281_c", "renderPartialTicks", "c" };
        for (const char* name : names) {
            partialField = MappingResolver::Field(env, timerClass, { name }, "F");
            if (partialField) break;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }
    
    float partial = partialField ? env->GetFloatField(timer, partialField) : 1.0f;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        partial = 1.0f;
    }
    env->DeleteLocalRef(timer);

    if (partial < 0.0f || partial > 1.5f) partial = 1.0f;
    return partial;
}

bool Minecraft::SetRightClickDelay(int delay) {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;
    
    jobject mc = GetInstance();
    if (!mc || !StrayCache::minecraftClass) return false;

    if (env->ExceptionCheck()) env->ExceptionClear();
    if (delay < 0) delay = 0;
    if (delay > 4) delay = 4;
    
    // Try multiple possible field names for rightClickDelayTimer
    // In 1.8.9 MCP: field_71467_ac, obfuscated varies by client
    static jfieldID cachedField = nullptr;
    static bool resolved = false;
    static bool loggedSuccess = false;
    
    if (!resolved) {
        const char* names[] = {
            "field_71467_ac",
            "rightClickDelayTimer",
            "rightClickDelay",
            "ac",
            "ap",
            "ao",
            "an"
        };
        for (const char* name : names) {
            cachedField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "I");
            if (cachedField) {
                Logger::Info((std::string("Cached rightClickDelayTimer field: ") + name).c_str());
                break;
            }
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
            }
        }
        resolved = true;
        if (!cachedField) {
            Logger::Error("Failed to resolve rightClickDelayTimer field");
        }
    }
    
    if (cachedField) {
        env->SetIntField(mc, cachedField, delay);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            cachedField = nullptr;
            resolved = false;
        } else {
            if (!loggedSuccess) {
                Logger::Info("FastPlace: rightClickDelayTimer control active");
                loggedSuccess = true;
            }
            return true;
        }
    }

    if (MappingResolver::SetIntFieldAny(env, mc,
        { "field_71467_ac", "rightClickDelayTimer", "rightClickDelay", "ac", "ap", "ao", "an" }, delay)) {
        if (!loggedSuccess) {
            Logger::Info("FastPlace: rightClickDelayTimer control active");
            loggedSuccess = true;
        }
        return true;
    }
    return false;
}
