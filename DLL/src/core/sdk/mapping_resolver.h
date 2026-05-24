#pragma once

#include <jni.h>
#include <initializer_list>
#include <string>
#include <vector>

enum class McClassId {
    Minecraft,
    Entity,
    EntityLivingBase,
    EntityPlayer,
    EntityPlayerSP,
    World,
    WorldClient,
    GameSettings,
    KeyBinding,
    InventoryPlayer,
    PlayerControllerMP,
    ServerData,
    RenderManager,
    ActiveRenderInfo,
    BlockPos,
    Vec3,
    MovingObjectPosition,
    ItemStack,
    Item,
    Block,
    IBlockState,
    TileEntityChest,
    TileEntityEnderChest,
    NetworkManager,
    NetHandlerPlayClient,
    NettyChannel,
    NettyPipeline,
    NettyHandler,
    EntityItem,
    EntityArrow,
    EntityFireball,
    EntityLargeFireball,
    EntitySmallFireball,
    EntitySnowball,
    EntityThrowable,
    EntityEgg,
    EntityEnderPearl,
    EntityExpBottle,
    EntityPotion,
    EntityWitherSkull,
    EntityFishHook
};

class MappingResolver {
public:
    static void ClearJni(JNIEnv* env);
    static bool DebugEnabled();

    static jclass ResolveClass(JNIEnv* env, McClassId id);
    static jclass FindClassAny(JNIEnv* env, std::initializer_list<const char*> names);
    static std::string ClassName(JNIEnv* env, jobject objectOrClass);

    static jfieldID Field(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig);
    static jfieldID StaticField(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig);
    static jmethodID Method(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig);
    static jmethodID StaticMethod(JNIEnv* env, jclass clazz, std::initializer_list<const char*> names, const char* sig);

    static jobject GetObjectFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, std::initializer_list<const char*> sigs);
    static jobject GetObjectFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, McClassId target);
    static double GetDoubleFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, double fallback = 0.0);
    static float GetFloatFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, float fallback = 0.0f);
    static int GetIntFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, int fallback = 0);
    static bool GetBooleanFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, bool fallback = false);
    static bool SetBooleanFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, bool value);
    static bool SetIntFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, int value);
    static bool SetDoubleFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, double value);
    static bool SetFloatFieldAny(JNIEnv* env, jobject owner, std::initializer_list<const char*> names, float value);

    static jobject FindAssignableField(JNIEnv* env, jobject owner, McClassId target);
    static jobject FindAssignableField(JNIEnv* env, jobject owner, jclass targetClass);
    static jobject FindStringFieldContaining(JNIEnv* env, jobject owner, const char* requiredA, const char* requiredB = nullptr);

    static bool IsInstance(JNIEnv* env, jobject obj, McClassId id);
    static bool IsAssignable(JNIEnv* env, jclass child, McClassId parent);
};
