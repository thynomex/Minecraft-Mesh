#include "mapping_resolver.h"
#include "strayCache.h"
#include "../utilities/logger.h"
#include "../utilities/crash_diagnostics.h"
#include <Windows.h>
#include <algorithm>
#include <unordered_map>

namespace {
std::unordered_map<int, jclass> g_classCache;
jclass g_classClass = nullptr;
jclass g_fieldClass = nullptr;
jmethodID g_classGetName = nullptr;
jmethodID g_classGetDeclaredFields = nullptr;
jmethodID g_classGetSuperclass = nullptr;
jmethodID g_fieldSetAccessible = nullptr;
jmethodID g_fieldGet = nullptr;
jmethodID g_fieldGetType = nullptr;
jmethodID g_fieldGetName = nullptr;

struct ClassAliases {
    McClassId id;
    std::initializer_list<const char*> names;
};

const ClassAliases kClassAliases[] = {
    { McClassId::Minecraft, { "ave", "net/minecraft/client/Minecraft" } },
    { McClassId::EntityPlayerSP, { "bew", "net/minecraft/client/entity/EntityPlayerSP" } },
    { McClassId::Entity, { "pk", "net/minecraft/entity/Entity" } },
    { McClassId::EntityLivingBase, { "pr", "net/minecraft/entity/EntityLivingBase" } },
    { McClassId::EntityPlayer, { "wn", "net/minecraft/entity/player/EntityPlayer" } },
    { McClassId::World, { "adm", "net/minecraft/world/World" } },
    { McClassId::WorldClient, { "bdb", "net/minecraft/client/multiplayer/WorldClient" } },
    { McClassId::GameSettings, { "avh", "net/minecraft/client/settings/GameSettings" } },
    { McClassId::KeyBinding, { "avb", "net/minecraft/client/settings/KeyBinding" } },
    { McClassId::InventoryPlayer, { "wm", "net/minecraft/entity/player/InventoryPlayer" } },
    { McClassId::PlayerControllerMP, { "bda", "net/minecraft/client/multiplayer/PlayerControllerMP" } },
    { McClassId::ServerData, { "bde", "net/minecraft/client/multiplayer/ServerData" } },
    { McClassId::RenderManager, { "biu", "net/minecraft/client/renderer/entity/RenderManager" } },
    { McClassId::ActiveRenderInfo, { "auz", "net/minecraft/client/renderer/ActiveRenderInfo" } },
    { McClassId::BlockPos, { "cj", "net/minecraft/util/BlockPos" } },
    { McClassId::Vec3, { "aui", "net/minecraft/util/Vec3" } },
    { McClassId::MovingObjectPosition, { "auh", "net/minecraft/util/MovingObjectPosition" } },
    { McClassId::ItemStack, { "zx", "net/minecraft/item/ItemStack" } },
    { McClassId::Item, { "zw", "net/minecraft/item/Item" } },
    { McClassId::Block, { "afh", "net/minecraft/block/Block" } },
    { McClassId::IBlockState, { "alz", "net/minecraft/block/state/IBlockState" } },
    { McClassId::TileEntityChest, { "aky", "aor", "net/minecraft/tileentity/TileEntityChest" } },
    { McClassId::TileEntityEnderChest, { "alf", "aov", "aow", "net/minecraft/tileentity/TileEntityEnderChest" } },
    { McClassId::NetworkManager, { "ek", "net/minecraft/network/NetworkManager" } },
    { McClassId::NetHandlerPlayClient, { "bcy", "net/minecraft/client/network/NetHandlerPlayClient" } },
    { McClassId::NettyChannel, { "io/netty/channel/Channel" } },
    { McClassId::NettyPipeline, { "io/netty/channel/ChannelPipeline" } },
    { McClassId::NettyHandler, { "io/netty/channel/ChannelHandler" } },
    { McClassId::EntityItem, { "uz", "net/minecraft/entity/item/EntityItem" } },
    { McClassId::EntityArrow, { "wq", "net/minecraft/entity/projectile/EntityArrow" } },
    { McClassId::EntityFireball, { "ws", "net/minecraft/entity/projectile/EntityFireball" } },
    { McClassId::EntityLargeFireball, { "wu", "net/minecraft/entity/projectile/EntityLargeFireball" } },
    { McClassId::EntitySmallFireball, { "ww", "net/minecraft/entity/projectile/EntitySmallFireball" } },
    { McClassId::EntitySnowball, { "wx", "net/minecraft/entity/projectile/EntitySnowball" } },
    { McClassId::EntityThrowable, { "wy", "net/minecraft/entity/projectile/EntityThrowable" } },
    { McClassId::EntityEgg, { "wz", "net/minecraft/entity/projectile/EntityEgg" } },
    { McClassId::EntityEnderPearl, { "xa", "net/minecraft/entity/item/EntityEnderPearl" } },
    { McClassId::EntityExpBottle, { "xb", "net/minecraft/entity/item/EntityExpBottle" } },
    { McClassId::EntityPotion, { "xc", "net/minecraft/entity/projectile/EntityPotion" } },
    { McClassId::EntityWitherSkull, { "xd", "net/minecraft/entity/projectile/EntityWitherSkull" } },
    { McClassId::EntityFishHook, { "ur", "net/minecraft/entity/projectile/EntityFishHook" } }
};

bool EnsureReflection(JNIEnv* env) {
    if (!env)
        return false;
    if (g_classClass && g_fieldClass)
        return true;

    jclass localClass = env->FindClass("java/lang/Class");
    MappingResolver::ClearJni(env);
    jclass localField = env->FindClass("java/lang/reflect/Field");
    MappingResolver::ClearJni(env);
    if (!localClass || !localField) {
        if (localClass) env->DeleteLocalRef(localClass);
        if (localField) env->DeleteLocalRef(localField);
        return false;
    }

    g_classClass = (jclass)env->NewGlobalRef(localClass);
    g_fieldClass = (jclass)env->NewGlobalRef(localField);
    env->DeleteLocalRef(localClass);
    env->DeleteLocalRef(localField);

    g_classGetName = env->GetMethodID(g_classClass, "getName", "()Ljava/lang/String;");
    g_classGetDeclaredFields = env->GetMethodID(g_classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;");
    g_classGetSuperclass = env->GetMethodID(g_classClass, "getSuperclass", "()Ljava/lang/Class;");
    g_fieldSetAccessible = env->GetMethodID(g_fieldClass, "setAccessible", "(Z)V");
    g_fieldGet = env->GetMethodID(g_fieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
    g_fieldGetType = env->GetMethodID(g_fieldClass, "getType", "()Ljava/lang/Class;");
    g_fieldGetName = env->GetMethodID(g_fieldClass, "getName", "()Ljava/lang/String;");
    MappingResolver::ClearJni(env);
    return g_classGetName && g_classGetDeclaredFields && g_fieldSetAccessible && g_fieldGet && g_fieldGetType;
}

std::string JavaString(JNIEnv* env, jstring value) {
    if (!env || !value)
        return "";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return out;
}

bool ContainsAll(const std::string& text, const char* a, const char* b) {
    if (a && a[0] && text.find(a) == std::string::npos)
        return false;
    if (b && b[0] && text.find(b) == std::string::npos)
        return false;
    return true;
}
}

void MappingResolver::ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck()) {
        CrashDiagnostics::RecordJniException("MappingResolver::ClearJni");
        env->ExceptionClear();
    }
}

bool MappingResolver::DebugEnabled() {
    static int enabled = -1;
    if (enabled == -1) {
        char value[8] = {};
        enabled = GetEnvironmentVariableA("MESH_MAPPING_DEBUG", value, sizeof(value)) > 0 ? 1 : 0;
    }
    return enabled == 1;
}

jclass MappingResolver::FindClassAny(JNIEnv* env, std::initializer_list<const char*> names) {
    if (!env)
        return nullptr;
    for (const char* name : names) {
        if (!name || !name[0])
            continue;
        jclass local = StrayCache::FindClass(env, name);
        if (local && !env->ExceptionCheck())
            return local;
        ClearJni(env);
    }
    return nullptr;
}

jclass MappingResolver::ResolveClass(JNIEnv* env, McClassId id) {
    if (!env)
        return nullptr;
    int key = (int)id;
    auto it = g_classCache.find(key);
    if (it != g_classCache.end())
        return it->second;

    for (const ClassAliases& aliases : kClassAliases) {
        if (aliases.id != id)
            continue;
        jclass local = FindClassAny(env, aliases.names);
        if (!local)
            return nullptr;
        jclass global = (jclass)env->NewGlobalRef(local);
        env->DeleteLocalRef(local);
        g_classCache[key] = global;
        if (DebugEnabled())
            Logger::Info(("MappingResolver: class " + ClassName(env, global)).c_str());
        return global;
    }
    return nullptr;
}

std::string MappingResolver::ClassName(JNIEnv* env, jobject objectOrClass) {
    if (!env || !objectOrClass || !EnsureReflection(env) || !g_classGetName)
        return "";

    jobject clazz = objectOrClass;
    bool deleteClass = false;
    if (!env->IsInstanceOf(objectOrClass, g_classClass)) {
        clazz = env->GetObjectClass(objectOrClass);
        deleteClass = clazz != nullptr;
    }

    jstring raw = clazz ? (jstring)env->CallObjectMethod(clazz, g_classGetName) : nullptr;
    ClearJni(env);
    std::string out = JavaString(env, raw);
    if (raw) env->DeleteLocalRef(raw);
    if (deleteClass && clazz) env->DeleteLocalRef(clazz);
    return out;
}

jfieldID MappingResolver::Field(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig) {
    if (!env || !clazz || !sig)
        return nullptr;
    for (const char* name : names) {
        if (!name || !name[0])
            continue;
        jfieldID field = env->GetFieldID(clazz, name, sig);
        if (field)
            return field;
        ClearJni(env);
    }
    return nullptr;
}

jfieldID MappingResolver::StaticField(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig) {
    if (!env || !clazz || !sig)
        return nullptr;
    for (const char* name : names) {
        if (!name || !name[0])
            continue;
        jfieldID field = env->GetStaticFieldID(clazz, name, sig);
        if (field)
            return field;
        ClearJni(env);
    }
    return nullptr;
}

jmethodID MappingResolver::Method(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig) {
    if (!env || !clazz || !sig)
        return nullptr;
    for (const char* name : names) {
        if (!name || !name[0])
            continue;
        jmethodID method = env->GetMethodID(clazz, name, sig);
        if (method)
            return method;
        ClearJni(env);
    }
    return nullptr;
}

jmethodID MappingResolver::StaticMethod(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig) {
    if (!env || !clazz || !sig)
        return nullptr;
    for (const char* name : names) {
        if (!name || !name[0])
            continue;
        jmethodID method = env->GetStaticMethodID(clazz, name, sig);
        if (method)
            return method;
        ClearJni(env);
    }
    return nullptr;
}

jobject MappingResolver::GetObjectFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, std::initializer_list<const char*> sigs) {
    if (!env || !owner)
        return nullptr;
    jclass clazz = env->GetObjectClass(owner);
    if (!clazz)
        return nullptr;
    for (const char* sig : sigs) {
        jfieldID field = Field(env, clazz, names, sig);
        if (!field)
            continue;
        jobject value = env->GetObjectField(owner, field);
        ClearJni(env);
        env->DeleteLocalRef(clazz);
        return value;
    }
    env->DeleteLocalRef(clazz);
    return nullptr;
}

static jfieldID FieldOnObject(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, const char* sig) {
    if (!env || !owner || !sig)
        return nullptr;
    jclass clazz = env->GetObjectClass(owner);
    jfieldID field = MappingResolver::Field(env, clazz, names, sig);
    if (clazz) env->DeleteLocalRef(clazz);
    return field;
}

jobject MappingResolver::GetObjectFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, McClassId target) {
    jclass targetClass = ResolveClass(env, target);
    std::string sig;
    if (targetClass) {
        std::string name = ClassName(env, targetClass);
        if (!name.empty()) {
            std::replace(name.begin(), name.end(), '.', '/');
            sig = "L" + name + ";";
        }
    }

    if (!sig.empty()) {
        jfieldID field = FieldOnObject(env, owner, names, sig.c_str());
        if (field) {
            jobject value = env->GetObjectField(owner, field);
            ClearJni(env);
            if (value)
                return value;
        }
    }

    return FindAssignableField(env, owner, target);
}

double MappingResolver::GetDoubleFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, double fallback) {
    jfieldID field = FieldOnObject(env, owner, names, "D");
    if (!field)
        return fallback;
    double value = env->GetDoubleField(owner, field);
    if (env->ExceptionCheck()) {
        ClearJni(env);
        return fallback;
    }
    return value;
}

float MappingResolver::GetFloatFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, float fallback) {
    jfieldID field = FieldOnObject(env, owner, names, "F");
    if (!field)
        return fallback;
    float value = env->GetFloatField(owner, field);
    if (env->ExceptionCheck()) {
        ClearJni(env);
        return fallback;
    }
    return value;
}

int MappingResolver::GetIntFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, int fallback) {
    jfieldID field = FieldOnObject(env, owner, names, "I");
    if (!field)
        return fallback;
    int value = env->GetIntField(owner, field);
    if (env->ExceptionCheck()) {
        ClearJni(env);
        return fallback;
    }
    return value;
}

bool MappingResolver::GetBooleanFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, bool fallback) {
    jfieldID field = FieldOnObject(env, owner, names, "Z");
    if (!field)
        return fallback;
    bool value = env->GetBooleanField(owner, field) == JNI_TRUE;
    if (env->ExceptionCheck()) {
        ClearJni(env);
        return fallback;
    }
    return value;
}

bool MappingResolver::SetBooleanFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, bool value) {
    if (!env || !owner)
        return false;
    jclass clazz = env->GetObjectClass(owner);
    jfieldID field = Field(env, clazz, names, "Z");
    if (clazz) env->DeleteLocalRef(clazz);
    if (!field)
        return false;
    env->SetBooleanField(owner, field, value ? JNI_TRUE : JNI_FALSE);
    bool ok = !env->ExceptionCheck();
    ClearJni(env);
    return ok;
}

bool MappingResolver::SetIntFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, int value) {
    if (!env || !owner)
        return false;
    jclass clazz = env->GetObjectClass(owner);
    jfieldID field = Field(env, clazz, names, "I");
    if (clazz) env->DeleteLocalRef(clazz);
    if (!field)
        return false;
    env->SetIntField(owner, field, value);
    bool ok = !env->ExceptionCheck();
    ClearJni(env);
    return ok;
}

bool MappingResolver::SetDoubleFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, double value) {
    if (!env || !owner)
        return false;
    jfieldID field = FieldOnObject(env, owner, names, "D");
    if (!field)
        return false;
    env->SetDoubleField(owner, field, value);
    bool ok = !env->ExceptionCheck();
    ClearJni(env);
    return ok;
}

bool MappingResolver::SetFloatFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, float value) {
    if (!env || !owner)
        return false;
    jfieldID field = FieldOnObject(env, owner, names, "F");
    if (!field)
        return false;
    env->SetFloatField(owner, field, value);
    bool ok = !env->ExceptionCheck();
    ClearJni(env);
    return ok;
}

jobject MappingResolver::FindAssignableField(JNIEnv* env, jobject owner, McClassId target) {
    return FindAssignableField(env, owner, ResolveClass(env, target));
}

jobject MappingResolver::FindAssignableField(JNIEnv* env, jobject owner, jclass targetClass) {
    if (!env || !owner || !targetClass || !EnsureReflection(env))
        return nullptr;

    jobject result = nullptr;
    jclass ownerClass = env->GetObjectClass(owner);
    jclass currentClass = ownerClass;
    while (currentClass && !result) {
        jobjectArray fields = (jobjectArray)env->CallObjectMethod(currentClass, g_classGetDeclaredFields);
        if (!fields || env->ExceptionCheck()) {
            ClearJni(env);
            break;
        }

        jsize count = env->GetArrayLength(fields);
        for (jsize i = 0; i < count && !result; ++i) {
            jobject field = env->GetObjectArrayElement(fields, i);
            if (!field) continue;
            jobject type = env->CallObjectMethod(field, g_fieldGetType);
            if (type && env->IsAssignableFrom((jclass)type, targetClass)) {
                env->CallVoidMethod(field, g_fieldSetAccessible, JNI_TRUE);
                result = env->CallObjectMethod(field, g_fieldGet, owner);
                if (env->ExceptionCheck()) {
                    ClearJni(env);
                    result = nullptr;
                }
            }
            if (type) env->DeleteLocalRef(type);
            env->DeleteLocalRef(field);
        }
        env->DeleteLocalRef(fields);

        if (!result && g_classGetSuperclass) {
            jclass next = (jclass)env->CallObjectMethod(currentClass, g_classGetSuperclass);
            ClearJni(env);
            if (currentClass != ownerClass) env->DeleteLocalRef(currentClass);
            currentClass = next;
        } else {
            break;
        }
    }

    if (currentClass && currentClass != ownerClass) env->DeleteLocalRef(currentClass);
    if (ownerClass) env->DeleteLocalRef(ownerClass);
    return result;
}

jobject MappingResolver::FindStringFieldContaining(JNIEnv* env, jobject owner, const char* requiredA, const char* requiredB) {
    if (!env || !owner || !EnsureReflection(env))
        return nullptr;
    jclass stringClass = StrayCache::stringClass ? StrayCache::stringClass : env->FindClass("java/lang/String");
    jclass ownerClass = env->GetObjectClass(owner);
    jobject result = nullptr;

    jobjectArray fields = ownerClass ? (jobjectArray)env->CallObjectMethod(ownerClass, g_classGetDeclaredFields) : nullptr;
    ClearJni(env);
    if (fields) {
        jsize count = env->GetArrayLength(fields);
        for (jsize i = 0; i < count && !result; ++i) {
            jobject field = env->GetObjectArrayElement(fields, i);
            jobject type = field ? env->CallObjectMethod(field, g_fieldGetType) : nullptr;
            bool isString = type && stringClass && env->IsSameObject(type, stringClass);
            if (isString) {
                env->CallVoidMethod(field, g_fieldSetAccessible, JNI_TRUE);
                jstring value = (jstring)env->CallObjectMethod(field, g_fieldGet, owner);
                ClearJni(env);
                std::string text = JavaString(env, value);
                if (ContainsAll(text, requiredA, requiredB)) {
                    result = value;
                    value = nullptr;
                }
                if (value) env->DeleteLocalRef(value);
            }
            if (type) env->DeleteLocalRef(type);
            if (field) env->DeleteLocalRef(field);
        }
        env->DeleteLocalRef(fields);
    }
    if (!StrayCache::stringClass && stringClass) env->DeleteLocalRef(stringClass);
    if (ownerClass) env->DeleteLocalRef(ownerClass);
    return result;
}

bool MappingResolver::IsInstance(JNIEnv* env, jobject obj, McClassId id) {
    jclass clazz = ResolveClass(env, id);
    return env && obj && clazz && env->IsInstanceOf(obj, clazz);
}

bool MappingResolver::IsAssignable(JNIEnv* env, jclass child, McClassId parent) {
    jclass clazz = ResolveClass(env, parent);
    return env && child && clazz && env->IsAssignableFrom(child, clazz);
}
