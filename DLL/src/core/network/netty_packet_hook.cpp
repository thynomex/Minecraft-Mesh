#include "netty_packet_hook.h"
#include "netty_packet_hook_class.h"
#include "../java/java.h"
#include "../sdk/strayCache.h"
#include "../sdk/mapping_resolver.h"
#include "../sdk/net/minecraft/client/Minecraft.h"
#include "../managers/silent_rotation_manager.h"
#include "../utilities/logger.h"
#include <jni.h>
#include <algorithm>
#include <cctype>
#include <string>

namespace {
constexpr const char* kHandlerName = "mesh_packet_hook_v3";

jclass g_hookClass = nullptr;
jfieldID g_enabledField = nullptr;
jfieldID g_delayField = nullptr;
jmethodID g_ctor = nullptr;
bool g_injected = false;

void ClearJni(JNIEnv* env) {
    if (env && env->ExceptionCheck())
        env->ExceptionClear();
}

std::string ToString(JNIEnv* env, jstring value) {
    if (!env || !value) return "";
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(value, chars);
    return out;
}

jboolean JNICALL ShouldDelay(JNIEnv* env, jclass, jobject packet) {
    if (!env || !packet)
        return JNI_FALSE;

    jclass objectClass = env->GetObjectClass(packet);
    if (!objectClass)
        return JNI_FALSE;

    std::string name = MappingResolver::ClassName(env, objectClass);
    env->DeleteLocalRef(objectClass);
    ClearJni(env);

    if (name == "ii")
        return JNI_TRUE;

    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return (char)std::tolower(c);
    });

    if (lower.find("c0fpacketconfirmtransaction") != std::string::npos ||
        lower.find("confirmtransaction") != std::string::npos)
        return JNI_TRUE;

    return JNI_FALSE;
}

jboolean JNICALL OnPacketWrite(JNIEnv* env, jclass, jobject ctx, jobject packet) {
    return SilentRotationManager::OnPacketWrite(env, ctx, packet) ? JNI_TRUE : JNI_FALSE;
}

bool EnsureHookClass(JNIEnv* env) {
    if (!env)
        return false;
    if (g_hookClass)
        return true;

    jobject loader = StrayCache::GetClassLoader(env);
    jclass local = env->DefineClass(
        "mesh/NettyPacketHookV3",
        loader,
        reinterpret_cast<const jbyte*>(kMeshNettyPacketHookClass),
        (jsize)kMeshNettyPacketHookClassSize);

    if (!local || env->ExceptionCheck()) {
        ClearJni(env);
        local = StrayCache::FindClass(env, "mesh/NettyPacketHookV3");
    }
    if (!local || env->ExceptionCheck()) {
        ClearJni(env);
        Logger::Error("NettyPacketHook: failed to define Java hook class");
        return false;
    }

    JNINativeMethod natives[] = {
        { const_cast<char*>("shouldDelay"), const_cast<char*>("(Ljava/lang/Object;)Z"), reinterpret_cast<void*>(&ShouldDelay) },
        { const_cast<char*>("onPacketWrite"), const_cast<char*>("(Lio/netty/channel/ChannelHandlerContext;Ljava/lang/Object;)Z"), reinterpret_cast<void*>(&OnPacketWrite) }
    };
    if (env->RegisterNatives(local, natives, 2) != JNI_OK || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(local);
        Logger::Error("NettyPacketHook: failed to register native callback");
        return false;
    }

    g_enabledField = env->GetStaticFieldID(local, "enabled", "Z");
    g_delayField = env->GetStaticFieldID(local, "transactionDelayMs", "I");
    g_ctor = env->GetMethodID(local, "<init>", "()V");
    if (!g_enabledField || !g_delayField || !g_ctor || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(local);
        Logger::Error("NettyPacketHook: failed to resolve Java hook members");
        return false;
    }

    g_hookClass = (jclass)env->NewGlobalRef(local);
    env->DeleteLocalRef(local);
    Logger::Info("NettyPacketHook: Java hook class loaded");
    return g_hookClass != nullptr;
}

jobject GetFieldObject(JNIEnv* env, jobject owner, const char* name, const char* sig) {
    if (!env || !owner)
        return nullptr;
    jclass clazz = env->GetObjectClass(owner);
    if (!clazz)
        return nullptr;

    jfieldID field = MappingResolver::Field(env, clazz, { name }, sig);
    jobject value = nullptr;
    if (field && !env->ExceptionCheck())
        value = env->GetObjectField(owner, field);
    ClearJni(env);
    env->DeleteLocalRef(clazz);
    return value;
}

jobject GetNetworkManager(JNIEnv* env) {
    jobject player = Minecraft::GetThePlayer();
    if (!player) {
        jobject mc = Minecraft::GetInstance();
        if (!mc)
            return nullptr;
        return MappingResolver::FindAssignableField(env, mc, McClassId::NetworkManager);
    }

    jobject netHandler = GetFieldObject(env, player, "a", "Lbcy;");
    if (!netHandler)
        netHandler = MappingResolver::FindAssignableField(env, player, McClassId::NetHandlerPlayClient);

    env->DeleteLocalRef(player);
    if (!netHandler)
        return nullptr;

    jobject networkManager = GetFieldObject(env, netHandler, "c", "Lek;");
    if (!networkManager)
        networkManager = MappingResolver::FindAssignableField(env, netHandler, McClassId::NetworkManager);

    env->DeleteLocalRef(netHandler);
    if (!networkManager) {
        jobject mc = Minecraft::GetInstance();
        if (mc) {
            networkManager = MappingResolver::FindAssignableField(env, mc, McClassId::NetworkManager);
        }
    }
    return networkManager;
}

jobject GetChannel(JNIEnv* env, jobject networkManager) {
    jobject channel = GetFieldObject(env, networkManager, "k", "Lio/netty/channel/Channel;");
    if (!channel)
        channel = MappingResolver::FindAssignableField(env, networkManager, McClassId::NettyChannel);
    return channel;
}

bool InjectIntoPipeline(JNIEnv* env) {
    if (!EnsureHookClass(env))
        return false;

    jobject networkManager = GetNetworkManager(env);
    if (!networkManager)
        return false;

    jobject channel = GetChannel(env, networkManager);
    env->DeleteLocalRef(networkManager);
    if (!channel)
        return false;

    jclass channelClass = StrayCache::FindClass(env, "io/netty/channel/Channel");
    jmethodID pipelineMethod = channelClass
        ? env->GetMethodID(channelClass, "pipeline", "()Lio/netty/channel/ChannelPipeline;")
        : nullptr;
    jobject pipeline = pipelineMethod ? env->CallObjectMethod(channel, pipelineMethod) : nullptr;
    if (channelClass) env->DeleteLocalRef(channelClass);
    env->DeleteLocalRef(channel);
    if (!pipeline || env->ExceptionCheck()) {
        ClearJni(env);
        return false;
    }

    jclass pipelineClass = StrayCache::FindClass(env, "io/netty/channel/ChannelPipeline");
    jclass handlerClass = StrayCache::FindClass(env, "io/netty/channel/ChannelHandler");
    if (!pipelineClass || !handlerClass) {
        ClearJni(env);
        if (pipelineClass) env->DeleteLocalRef(pipelineClass);
        if (handlerClass) env->DeleteLocalRef(handlerClass);
        env->DeleteLocalRef(pipeline);
        return false;
    }

    jstring hookName = env->NewStringUTF(kHandlerName);
    jmethodID getHandler = env->GetMethodID(pipelineClass, "get", "(Ljava/lang/String;)Lio/netty/channel/ChannelHandler;");
    jobject existing = getHandler ? env->CallObjectMethod(pipeline, getHandler, hookName) : nullptr;
    ClearJni(env);
    if (existing) {
        env->DeleteLocalRef(existing);
        env->DeleteLocalRef(hookName);
        env->DeleteLocalRef(handlerClass);
        env->DeleteLocalRef(pipelineClass);
        env->DeleteLocalRef(pipeline);
        g_injected = true;
        return true;
    }

    jobject handler = env->NewObject(g_hookClass, g_ctor);
    if (!handler || env->ExceptionCheck()) {
        ClearJni(env);
        env->DeleteLocalRef(hookName);
        env->DeleteLocalRef(handlerClass);
        env->DeleteLocalRef(pipelineClass);
        env->DeleteLocalRef(pipeline);
        return false;
    }

    jstring packetHandlerName = env->NewStringUTF("packet_handler");
    jmethodID addAfter = env->GetMethodID(
        pipelineClass,
        "addAfter",
        "(Ljava/lang/String;Ljava/lang/String;Lio/netty/channel/ChannelHandler;)Lio/netty/channel/ChannelPipeline;");
    jobject added = addAfter
        ? env->CallObjectMethod(pipeline, addAfter, packetHandlerName, hookName, handler)
        : nullptr;
    if (env->ExceptionCheck()) {
        ClearJni(env);
        added = nullptr;
    }

    if (!added) {
        jmethodID addLast = env->GetMethodID(
            pipelineClass,
            "addLast",
            "(Ljava/lang/String;Lio/netty/channel/ChannelHandler;)Lio/netty/channel/ChannelPipeline;");
        added = addLast ? env->CallObjectMethod(pipeline, addLast, hookName, handler) : nullptr;
        if (env->ExceptionCheck()) {
            ClearJni(env);
            added = nullptr;
        }
    }

    if (added) env->DeleteLocalRef(added);
    env->DeleteLocalRef(packetHandlerName);
    env->DeleteLocalRef(handler);
    env->DeleteLocalRef(hookName);
    env->DeleteLocalRef(handlerClass);
    env->DeleteLocalRef(pipelineClass);
    env->DeleteLocalRef(pipeline);

    g_injected = added != nullptr;
    if (g_injected)
        Logger::Info("NettyPacketHook: injected into channel pipeline");
    return g_injected;
}
}

bool NettyPacketHook::EnsureInstalled() {
    return InjectIntoPipeline(Java::GetEnv());
}

bool NettyPacketHook::SetTransactionDelay(int delayMs) {
    JNIEnv* env = Java::GetEnv();
    if (!env)
        return false;

    delayMs = std::clamp(delayMs, 0, 1000);
    if (!InjectIntoPipeline(env))
        return false;

    env->SetStaticBooleanField(g_hookClass, g_enabledField, delayMs > 0 ? JNI_TRUE : JNI_FALSE);
    env->SetStaticIntField(g_hookClass, g_delayField, delayMs);
    ClearJni(env);
    return true;
}

void NettyPacketHook::Disable() {
    JNIEnv* env = Java::GetEnv();
    if (!env || !g_hookClass || !g_enabledField || !g_delayField)
        return;

    env->SetStaticBooleanField(g_hookClass, g_enabledField, JNI_FALSE);
    env->SetStaticIntField(g_hookClass, g_delayField, 0);
    ClearJni(env);
}
