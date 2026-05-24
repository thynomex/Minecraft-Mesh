#include "math.h"
#include "../../sdk/sdk.h"
#include "../../java/java.h"
#include "../../utilities/logger.h"
#include "../../sdk/net/minecraft/client/Minecraft.h"
#include "../../sdk/net/minecraft/entity/Entity.h"
#include "../../sdk/strayCache.h"
#include "../../sdk/mapping_resolver.h"
#include "imgui.h"
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include <string>

static float GetFov(JNIEnv* env) {
    jobject settings = Minecraft::GetGameSettings();
    if (!env || !settings || !StrayCache::gameSettingsClass) return 70.0f;

    static jfieldID cachedField = nullptr;
    if (cachedField) {
        float fov = env->GetFloatField(settings, cachedField);
        env->DeleteLocalRef(settings);
        return (fov >= 30.0f && fov <= 120.0f) ? fov : 70.0f;
    }

    const char* names[] = { "field_74334_X", "K", "fovSetting" };
    for (const char* name : names) {
        jfieldID field = MappingResolver::Field(env, StrayCache::gameSettingsClass, { name }, "F");
        if (field) {
            cachedField = field;
            float fov = env->GetFloatField(settings, field);
            env->DeleteLocalRef(settings);
            if (fov >= 30.0f && fov <= 120.0f) return fov;
            return 70.0f;
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    env->DeleteLocalRef(settings);
    return 70.0f;
}

struct CameraState {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float fov = 70.0f;
    bool valid = false;
};

struct MatrixProjectionState {
    GLdouble model[16] = {};
    GLdouble proj[16] = {};
    GLint viewport[4] = {};
    DWORD tick = 0;
    bool valid = false;
};

static MatrixProjectionState g_capturedWorldMatrices;
static jclass g_activeRenderInfoClass = nullptr;
static jclass g_floatBufferClass = nullptr;
static jfieldID g_activeModelViewField = nullptr;
static jfieldID g_activeProjectionField = nullptr;
static jmethodID g_floatBufferGet = nullptr;
static jclass g_methodClass = nullptr;
static jmethodID g_methodInvoke = nullptr;
static jfieldID g_renderManagerXField = nullptr;
static jfieldID g_renderManagerYField = nullptr;
static jfieldID g_renderManagerZField = nullptr;
static jfieldID g_renderManagerYawField = nullptr;
static jfieldID g_renderManagerPitchField = nullptr;
static jfieldID g_renderManagerField = nullptr;
static jobject g_renderManagerReflectField = nullptr;
static jclass g_reflectFieldClass = nullptr;
static jmethodID g_reflectFieldGet = nullptr;

static bool GetCachedViewport(GLint viewport[4]) {
    static GLint cached[4] = {};
    static int cachedFrame = -1;
    int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : (int)GetTickCount();
    if (cachedFrame != frame) {
        glGetIntegerv(GL_VIEWPORT, cached);
        cachedFrame = frame;
    }
    viewport[0] = cached[0];
    viewport[1] = cached[1];
    viewport[2] = cached[2];
    viewport[3] = cached[3];
    return viewport[2] > 0 && viewport[3] > 0;
}

static jfieldID FindField(JNIEnv* env, jclass clazz, const char* const* names, int count, const char* sig) {
    for (int i = 0; i < count; ++i) {
        jfieldID field = MappingResolver::Field(env, clazz, { names[i] }, sig);
        if (field) return field;
    }
    return nullptr;
}

static jfieldID FindStaticField(JNIEnv* env, jclass clazz, const char* const* names, int count, const char* sig) {
    for (int i = 0; i < count; ++i) {
        jfieldID field = MappingResolver::StaticField(env, clazz, { names[i] }, sig);
        if (field) return field;
    }
    return nullptr;
}

static bool FindActiveRenderInfo(JNIEnv* env) {
    if (g_activeRenderInfoClass && g_activeModelViewField && g_activeProjectionField && g_floatBufferGet)
        return true;
    if (!env) return false;

    if (!g_activeRenderInfoClass) {
        jclass local = MappingResolver::ResolveClass(env, McClassId::ActiveRenderInfo);
        if (local)
            g_activeRenderInfoClass = (jclass)env->NewGlobalRef(local);
    }
    if (!g_activeRenderInfoClass) return false;

    if (!g_floatBufferClass) {
        jclass local = env->FindClass("java/nio/FloatBuffer");
        if (!local || env->ExceptionCheck()) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
        g_floatBufferClass = (jclass)env->NewGlobalRef(local);
        env->DeleteLocalRef(local);
    }

    if (!g_floatBufferGet) {
        g_floatBufferGet = env->GetMethodID(g_floatBufferClass, "get", "(I)F");
        if (!g_floatBufferGet || env->ExceptionCheck()) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
    }

    if (!g_activeModelViewField) {
        const char* modelNames[] = { "field_178812_b", "MODELVIEW", "b" };
        g_activeModelViewField = FindStaticField(env, g_activeRenderInfoClass, modelNames, 3, "Ljava/nio/FloatBuffer;");
    }
    if (!g_activeProjectionField) {
        const char* projNames[] = { "field_178813_c", "PROJECTION", "c" };
        g_activeProjectionField = FindStaticField(env, g_activeRenderInfoClass, projNames, 3, "Ljava/nio/FloatBuffer;");
    }

    bool ok = g_activeModelViewField && g_activeProjectionField;
    static bool logged = false;
    if (ok && !logged) {
        Logger::Info("WorldToScreen: using ActiveRenderInfo matrix buffers");
        logged = true;
    }
    return ok;
}

static bool ClassHasField(JNIEnv* env, jclass clazz, const char* name) {
    jclass classClass = env->FindClass("java/lang/Class");
    jmethodID getDeclaredField = env->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
    jstring fieldName = env->NewStringUTF(name);
    jobject field = env->CallObjectMethod(clazz, getDeclaredField, fieldName);
    env->DeleteLocalRef(fieldName);
    if (field && !env->ExceptionCheck()) {
        env->DeleteLocalRef(field);
        env->DeleteLocalRef(classClass);
        return true;
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(classClass);
    return false;
}

static jobject GetRenderManagerField(JNIEnv* env, jobject mc) {
    static bool attemptedDirectField = false;
    static bool attemptedReflectField = false;
    if (!env || !mc || !StrayCache::minecraftClass)
        return nullptr;

    if (!attemptedDirectField) {
        attemptedDirectField = true;
        jclass renderManagerClass = MappingResolver::ResolveClass(env, McClassId::RenderManager);
        std::string renderManagerSig = "Lbiu;";
        if (renderManagerClass) {
            std::string className = MappingResolver::ClassName(env, renderManagerClass);
            if (!className.empty()) {
                std::replace(className.begin(), className.end(), '.', '/');
                renderManagerSig = "L" + className + ";";
            }
        }

        const char* names[] = { "field_175616_W", "renderManager", "aa" };
        for (const char* name : names) {
            g_renderManagerField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, renderManagerSig.c_str());
            if (!g_renderManagerField && renderManagerSig != "Lbiu;")
                g_renderManagerField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "Lbiu;");
            if (!g_renderManagerField)
                g_renderManagerField = MappingResolver::Field(env, StrayCache::minecraftClass, { name },
                    "Lnet/minecraft/client/renderer/entity/RenderManager;");
            if (g_renderManagerField) {
                Logger::Success((std::string("WorldToScreen: cached direct RenderManager field '") + name + "'").c_str());
                break;
            }
        }
    }

    if (g_renderManagerField) {
        jobject renderManager = env->GetObjectField(mc, g_renderManagerField);
        if (!env->ExceptionCheck() && renderManager)
            return renderManager;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    if (!g_reflectFieldClass) {
        jclass local = env->FindClass("java/lang/reflect/Field");
        if (local && !env->ExceptionCheck()) {
            g_reflectFieldClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (!g_reflectFieldGet && g_reflectFieldClass) {
        g_reflectFieldGet = env->GetMethodID(g_reflectFieldClass, "get", "(Ljava/lang/Object;)Ljava/lang/Object;");
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    if (!attemptedReflectField && !g_renderManagerReflectField) {
        attemptedReflectField = true;
        jclass classClass = env->FindClass("java/lang/Class");
        jclass fieldClass = env->FindClass("java/lang/reflect/Field");
        jmethodID getDeclaredFields = classClass ? env->GetMethodID(classClass, "getDeclaredFields", "()[Ljava/lang/reflect/Field;") : nullptr;
        jmethodID getName = fieldClass ? env->GetMethodID(fieldClass, "getName", "()Ljava/lang/String;") : nullptr;
        jmethodID getType = fieldClass ? env->GetMethodID(fieldClass, "getType", "()Ljava/lang/Class;") : nullptr;
        jmethodID setAccessible = fieldClass ? env->GetMethodID(fieldClass, "setAccessible", "(Z)V") : nullptr;
        jclass renderManagerClass = MappingResolver::ResolveClass(env, McClassId::RenderManager);

        jobjectArray fields = (classClass && getDeclaredFields) ?
            (jobjectArray)env->CallObjectMethod(StrayCache::minecraftClass, getDeclaredFields) : nullptr;
        if (fields && !env->ExceptionCheck()) {
            jint count = env->GetArrayLength(fields);
            for (jint i = 0; i < count; ++i) {
                jobject field = env->GetObjectArrayElement(fields, i);
                if (!field) continue;

                jclass type = getType ? (jclass)env->CallObjectMethod(field, getType) : nullptr;
                bool renderManagerLike = type &&
                    ((renderManagerClass && env->IsAssignableFrom(type, renderManagerClass)) ||
                     ClassHasField(env, type, "field_78725_b") ||
                     ClassHasField(env, type, "field_78730_l") ||
                     ClassHasField(env, type, "viewerPosX") ||
                     ClassHasField(env, type, "renderPosX") ||
                     ClassHasField(env, type, "o") ||
                     ClassHasField(env, type, "h"));

                if (renderManagerLike) {
                    if (setAccessible)
                        env->CallVoidMethod(field, setAccessible, JNI_TRUE);
                    g_renderManagerReflectField = env->NewGlobalRef(field);

                    std::string name = "unknown";
                    jstring jname = getName ? (jstring)env->CallObjectMethod(field, getName) : nullptr;
                    if (jname) {
                        const char* chars = env->GetStringUTFChars(jname, nullptr);
                        if (chars) name = chars;
                        if (chars) env->ReleaseStringUTFChars(jname, chars);
                        env->DeleteLocalRef(jname);
                    }
                    Logger::Success(("WorldToScreen: cached reflected RenderManager field '" + name + "'").c_str());
                    if (type) env->DeleteLocalRef(type);
                    env->DeleteLocalRef(field);
                    break;
                }

                if (type) env->DeleteLocalRef(type);
                env->DeleteLocalRef(field);
            }
            env->DeleteLocalRef(fields);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }

        if (fieldClass) env->DeleteLocalRef(fieldClass);
        if (classClass) env->DeleteLocalRef(classClass);
    }

    if (g_renderManagerReflectField && g_reflectFieldGet) {
        jobject renderManager = env->CallObjectMethod(g_renderManagerReflectField, g_reflectFieldGet, mc);
        if (!env->ExceptionCheck() && renderManager)
            return renderManager;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    return nullptr;
}

static jobject GetRenderManager(JNIEnv* env) {
    static jmethodID directMethod = nullptr;
    static jobject renderManagerMethod = nullptr;
    static bool attemptedDirect = false;
    if (!env || !StrayCache::minecraftClass) return nullptr;

    jobject mc = Minecraft::GetInstance();
    if (!mc) return nullptr;

    jobject renderManagerFromField = GetRenderManagerField(env, mc);
    if (renderManagerFromField)
        return renderManagerFromField;

    if (!attemptedDirect) {
        attemptedDirect = true;
        jclass renderManagerClass = MappingResolver::ResolveClass(env, McClassId::RenderManager);
        std::string renderManagerSig = "()Lbiu;";
        if (renderManagerClass) {
            std::string className = MappingResolver::ClassName(env, renderManagerClass);
            if (!className.empty()) {
                std::replace(className.begin(), className.end(), '.', '/');
                renderManagerSig = "()L" + className + ";";
            }
        }

        const char* names[] = { "func_175598_ae", "getRenderManager", "af" };
        for (const char* name : names) {
            directMethod = MappingResolver::Method(env, StrayCache::minecraftClass, { name }, renderManagerSig.c_str());
            if (!directMethod && renderManagerSig != "()Lbiu;")
                directMethod = MappingResolver::Method(env, StrayCache::minecraftClass, { name }, "()Lbiu;");
            if (!directMethod)
                directMethod = MappingResolver::Method(env, StrayCache::minecraftClass, { name },
                    "()Lnet/minecraft/client/renderer/entity/RenderManager;");
            if (directMethod) {
                Logger::Success((std::string("WorldToScreen: cached direct RenderManager method '") + name + "'").c_str());
                break;
            }
        }
    }

    if (directMethod) {
        jobject renderManager = env->CallObjectMethod(mc, directMethod);
        if (!env->ExceptionCheck() && renderManager)
            return renderManager;
        if (env->ExceptionCheck()) env->ExceptionClear();
    }

    if (!renderManagerMethod) {
        jclass classClass = env->FindClass("java/lang/Class");
        jclass methodClass = env->FindClass("java/lang/reflect/Method");
        jmethodID getDeclaredMethods = env->GetMethodID(classClass, "getDeclaredMethods", "()[Ljava/lang/reflect/Method;");
        jmethodID getName = env->GetMethodID(methodClass, "getName", "()Ljava/lang/String;");
        jmethodID getParameterTypes = env->GetMethodID(methodClass, "getParameterTypes", "()[Ljava/lang/Class;");
        jmethodID getReturnType = env->GetMethodID(methodClass, "getReturnType", "()Ljava/lang/Class;");
        jmethodID setAccessible = env->GetMethodID(methodClass, "setAccessible", "(Z)V");

        jobjectArray methods = (jobjectArray)env->CallObjectMethod(StrayCache::minecraftClass, getDeclaredMethods);
        if (methods && !env->ExceptionCheck()) {
            jint count = env->GetArrayLength(methods);
            for (jint i = 0; i < count; ++i) {
                jobject method = env->GetObjectArrayElement(methods, i);
                if (!method) continue;

                jstring jname = (jstring)env->CallObjectMethod(method, getName);
                const char* nameChars = jname ? env->GetStringUTFChars(jname, nullptr) : "";
                std::string name = nameChars ? nameChars : "";
                if (jname) env->ReleaseStringUTFChars(jname, nameChars);

                jobjectArray params = (jobjectArray)env->CallObjectMethod(method, getParameterTypes);
                bool noParams = params && env->GetArrayLength(params) == 0;
                if (params) env->DeleteLocalRef(params);

                jclass returnType = (jclass)env->CallObjectMethod(method, getReturnType);
                bool renderManagerLike = returnType &&
                    (ClassHasField(env, returnType, "field_78725_b") ||
                     ClassHasField(env, returnType, "viewerPosX") ||
                     ClassHasField(env, returnType, "renderPosX") ||
                     ClassHasField(env, returnType, "o"));

                bool nameMatch = name == "func_175598_ae" || name == "getRenderManager" || name == "af";
                if (noParams && (renderManagerLike || nameMatch)) {
                    env->CallVoidMethod(method, setAccessible, JNI_TRUE);
                    renderManagerMethod = env->NewGlobalRef(method);
                    Logger::Success(("WorldToScreen: cached RenderManager method '" + name + "'").c_str());
                    if (returnType) env->DeleteLocalRef(returnType);
                    if (jname) env->DeleteLocalRef(jname);
                    env->DeleteLocalRef(method);
                    break;
                }

                if (returnType) env->DeleteLocalRef(returnType);
                if (jname) env->DeleteLocalRef(jname);
                env->DeleteLocalRef(method);
            }
            env->DeleteLocalRef(methods);
        } else if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }

        env->DeleteLocalRef(methodClass);
        env->DeleteLocalRef(classClass);
    }

    if (!renderManagerMethod) return nullptr;

    if (!g_methodClass) {
        jclass local = env->FindClass("java/lang/reflect/Method");
        if (local && !env->ExceptionCheck()) {
            g_methodClass = (jclass)env->NewGlobalRef(local);
            env->DeleteLocalRef(local);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    if (!g_methodInvoke && g_methodClass) {
        g_methodInvoke = env->GetMethodID(g_methodClass, "invoke", "(Ljava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;");
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    jobject renderManager = g_methodInvoke ? env->CallObjectMethod(renderManagerMethod, g_methodInvoke, mc, nullptr) : nullptr;
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    return renderManager;
}

static CameraState GetCameraState(JNIEnv* env) {
    static CameraState cached;
    static int cachedFrame = -1;
    int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : (int)GetTickCount();
    if (cachedFrame == frame)
        return cached;

    CameraState camera;
    if (!env) return camera;

    jobject renderManager = GetRenderManager(env);
    if (renderManager) {
        jclass rmClass = env->GetObjectClass(renderManager);
        const char* xNames[] = { "field_78725_b", "renderPosX", "o", "viewerPosX", "field_78730_l", "h" };
        const char* yNames[] = { "field_78726_c", "renderPosY", "p", "viewerPosY", "field_78731_m", "i" };
        const char* zNames[] = { "field_78723_d", "renderPosZ", "q", "viewerPosZ", "field_78728_n", "j" };
        const char* yawNames[] = { "field_78735_i", "playerViewY", "e" };
        const char* pitchNames[] = { "field_78732_j", "playerViewX", "f" };

        if (!g_renderManagerXField) g_renderManagerXField = FindField(env, rmClass, xNames, 6, "D");
        if (!g_renderManagerYField) g_renderManagerYField = FindField(env, rmClass, yNames, 6, "D");
        if (!g_renderManagerZField) g_renderManagerZField = FindField(env, rmClass, zNames, 6, "D");
        if (!g_renderManagerYawField) g_renderManagerYawField = FindField(env, rmClass, yawNames, 3, "F");
        if (!g_renderManagerPitchField) g_renderManagerPitchField = FindField(env, rmClass, pitchNames, 3, "F");

        if (g_renderManagerXField && g_renderManagerYField && g_renderManagerZField) {
            camera.x = env->GetDoubleField(renderManager, g_renderManagerXField);
            camera.y = env->GetDoubleField(renderManager, g_renderManagerYField);
            camera.z = env->GetDoubleField(renderManager, g_renderManagerZField);
            camera.yaw = g_renderManagerYawField ? env->GetFloatField(renderManager, g_renderManagerYawField) : 0.0f;
            camera.pitch = g_renderManagerPitchField ? env->GetFloatField(renderManager, g_renderManagerPitchField) : 0.0f;
            camera.fov = GetFov(env);
            camera.valid = true;

            static bool logged = false;
            if (!logged) {
                Logger::Info("WorldToScreen: using RenderManager camera fields");
                logged = true;
            }
        }

        env->DeleteLocalRef(rmClass);
        env->DeleteLocalRef(renderManager);
        if (camera.valid) {
            cached = camera;
            cachedFrame = frame;
            return cached;
        }
    }

    jobject player = Minecraft::GetThePlayer();
    if (!player) return camera;

    camera.x = Entity::GetPosX(player);
    camera.y = Entity::GetPosY(player) + Entity::GetEyeHeight(player);
    camera.z = Entity::GetPosZ(player);
    camera.yaw = Entity::GetRotationYaw(player);
    camera.pitch = Entity::GetRotationPitch(player);
    camera.fov = GetFov(env);
    camera.valid = true;
    env->DeleteLocalRef(player);

    static bool loggedFallback = false;
    if (!loggedFallback) {
        Logger::Warn("WorldToScreen: RenderManager unavailable, using local-player camera fallback");
        loggedFallback = true;
    }
    cached = camera;
    cachedFrame = frame;
    return cached;
}

static MatrixProjectionState GetMatrixProjectionState() {
    static MatrixProjectionState cached;
    static int cachedFrame = -1;
    int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : (int)GetTickCount();
    if (cachedFrame == frame)
        return cached;

    MatrixProjectionState state;
    glGetDoublev(GL_MODELVIEW_MATRIX, state.model);
    glGetDoublev(GL_PROJECTION_MATRIX, state.proj);
    GetCachedViewport(state.viewport);

    // Minecraft leaves an orthographic GUI projection active at the end of many
    // frames. Use GL matrices only when they are still perspective matrices.
    state.valid = state.viewport[2] > 0 && state.viewport[3] > 0 && fabs(state.proj[15]) < 0.0001;
    cached = state;
    cachedFrame = frame;
    return cached;
}

static bool ReadFloatBufferMatrix(JNIEnv* env, jobject buffer, GLdouble out[16]) {
    if (!env || !buffer || !g_floatBufferGet) return false;
    for (int i = 0; i < 16; ++i) {
        out[i] = (GLdouble)env->CallFloatMethod(buffer, g_floatBufferGet, i);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return false;
        }
    }
    return true;
}

static MatrixProjectionState GetActiveRenderInfoState(JNIEnv* env) {
    static MatrixProjectionState cached;
    static int cachedFrame = -1;
    int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : (int)GetTickCount();
    if (cachedFrame == frame)
        return cached;

    MatrixProjectionState state;
    if (!FindActiveRenderInfo(env)) {
        cached = state;
        cachedFrame = frame;
        return cached;
    }

    jobject model = env->GetStaticObjectField(g_activeRenderInfoClass, g_activeModelViewField);
    jobject proj = env->GetStaticObjectField(g_activeRenderInfoClass, g_activeProjectionField);
    if (model && proj && !env->ExceptionCheck()) {
        bool ok = ReadFloatBufferMatrix(env, model, state.model) &&
                  ReadFloatBufferMatrix(env, proj, state.proj);
        GetCachedViewport(state.viewport);
        state.tick = GetTickCount();
        state.valid = ok && state.viewport[2] > 0 && state.viewport[3] > 0;
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }

    if (model) env->DeleteLocalRef(model);
    if (proj) env->DeleteLocalRef(proj);
    cached = state;
    cachedFrame = frame;
    return cached;
}

void Math::CaptureWorldMatrices() {
    MatrixProjectionState state;
    glGetDoublev(GL_MODELVIEW_MATRIX, state.model);
    glGetDoublev(GL_PROJECTION_MATRIX, state.proj);
    glGetIntegerv(GL_VIEWPORT, state.viewport);
    state.tick = GetTickCount();
    state.valid = state.viewport[2] > 0 && state.viewport[3] > 0 && fabs(state.proj[15]) < 0.0001;
    if (state.valid) {
        g_capturedWorldMatrices = state;
        static bool logged = false;
        if (!logged) {
            Logger::Info("WorldToScreen: captured 3D matrices from glOrtho boundary");
            logged = true;
        }
    }
}

bool Math::GetWorldRenderMatrices(double model[16], double projection[16]) {
    JNIEnv* env = Java::GetEnv();
    MatrixProjectionState activeInfo = GetActiveRenderInfoState(env);
    MatrixProjectionState state = activeInfo.valid ? activeInfo : g_capturedWorldMatrices;
    if (!state.valid)
        return false;

    for (int i = 0; i < 16; ++i) {
        model[i] = state.model[i];
        projection[i] = state.proj[i];
    }
    return true;
}

bool Math::GetRenderOrigin(double& x, double& y, double& z) {
    CameraState camera = GetCameraState(Java::GetEnv());
    if (!camera.valid)
        return false;
    x = camera.x;
    y = camera.y;
    z = camera.z;
    return true;
}

static bool MatrixProject(const MatrixProjectionState& state, double x, double y, double z,
                          float& screenX, float& screenY) {
    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};

    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * state.model[0 * 4 + i] +
                in[1] * state.model[1 * 4 + i] +
                in[2] * state.model[2 * 4 + i] +
                in[3] * state.model[3 * 4 + i];
    }

    for (int i = 0; i < 4; ++i) {
        clip[i] = mv[0] * state.proj[0 * 4 + i] +
                  mv[1] * state.proj[1 * 4 + i] +
                  mv[2] * state.proj[2 * 4 + i] +
                  mv[3] * state.proj[3 * 4 + i];
    }

    if (clip[3] <= 0.05)
        return false;

    double ndcX = clip[0] / clip[3];
    double ndcY = clip[1] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY))
        return false;

    screenX = (float)(state.viewport[0] + (1.0 + ndcX) * state.viewport[2] * 0.5);
    screenY = (float)(state.viewport[1] + (1.0 - ndcY) * state.viewport[3] * 0.5);
    return true;
}

static bool MatrixProjectMinecraft(const MatrixProjectionState& state, double x, double y, double z,
                                   float& screenX, float& screenY) {
    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};

    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * state.model[0 * 4 + i] +
                in[1] * state.model[1 * 4 + i] +
                in[2] * state.model[2 * 4 + i] +
                in[3] * state.model[3 * 4 + i];
    }

    for (int i = 0; i < 4; ++i) {
        clip[i] = mv[0] * state.proj[0 * 4 + i] +
                  mv[1] * state.proj[1 * 4 + i] +
                  mv[2] * state.proj[2 * 4 + i] +
                  mv[3] * state.proj[3 * 4 + i];
    }

    if (fabs(clip[3]) <= 0.0001)
        return false;

    double ndcX = clip[0] / clip[3];
    double ndcY = clip[1] / clip[3];
    double ndcZ = clip[2] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY) || !std::isfinite(ndcZ))
        return false;

    // ActiveRenderInfo uses Minecraft's camera-relative point convention.
    if (ndcZ <= 1.0 || ndcZ >= 1.25)
        return false;

    screenX = (float)((ndcX + 1.0) * 0.5 * state.viewport[2]);
    screenY = (float)((1.0 - ndcY) * 0.5 * state.viewport[3]);
    return true;
}

bool Math::WorldToScreen(double worldX, double worldY, double worldZ,
                         float& screenX, float& screenY) {
    GLint viewport[4];
    GetCachedViewport(viewport);

    if (viewport[2] == 0 || viewport[3] == 0) {
        static int viewportFailCount = 0;
        if (viewportFailCount++ % 120 == 0)
            Logger::Error("WorldToScreen: Viewport is zero — OpenGL context may not be active");
        return false;
    }

    JNIEnv* env = Java::GetEnv();
    MatrixProjectionState captured = g_capturedWorldMatrices;
    if (captured.valid && GetTickCount() - captured.tick <= 250) {
        static bool loggedCaptured = false;
        if (MatrixProject(captured, worldX, worldY, worldZ, screenX, screenY)) {
            if (!loggedCaptured) {
                Logger::Info("WorldToScreen: using captured OpenGL world matrices");
                loggedCaptured = true;
            }
            return true;
        }
        return false;
    }

    MatrixProjectionState activeInfo = GetActiveRenderInfoState(env);
    if (activeInfo.valid) {
        CameraState renderOrigin = GetCameraState(env);
        if (renderOrigin.valid) {
            float activeX, activeY;
            if (MatrixProjectMinecraft(
                    activeInfo,
                    renderOrigin.x - worldX,
                    renderOrigin.y + 3.4 - worldY,
                    renderOrigin.z - worldZ,
                    activeX,
                    activeY)) {
                screenX = activeX;
                screenY = activeY;
                return true;
            }
            if (MatrixProjectMinecraft(
                    activeInfo,
                    renderOrigin.x - worldX,
                    renderOrigin.y - worldY,
                    renderOrigin.z - worldZ,
                    activeX,
                    activeY)) {
                screenX = activeX;
                screenY = activeY;
                return true;
            }
        }
    }

    MatrixProjectionState matrix = GetMatrixProjectionState();
    if (matrix.valid && MatrixProject(matrix, worldX, worldY, worldZ, screenX, screenY))
        return true;

    CameraState camera = GetCameraState(env);
    if (!camera.valid) {
        static int playerFailCount = 0;
        if (playerFailCount++ % 120 == 0)
            Logger::Warn("WorldToScreen: camera is unavailable");
        return false;
    }

    double dx = worldX - camera.x;
    double dy = worldY - camera.y;
    double dz = worldZ - camera.z;

    float yawRad = DegToRad(camera.yaw);
    float pitchRad = DegToRad(camera.pitch);
    double sinYaw = sin(yawRad);
    double cosYaw = cos(yawRad);
    double sinPitch = sin(pitchRad);
    double cosPitch = cos(pitchRad);

    // Minecraft 1.8 camera: yaw 0 looks down +Z, yaw 90 looks down -X.
    double xCam = dx * cosYaw + dz * sinYaw;
    double zYaw = -dx * sinYaw + dz * cosYaw;
    double yCam = dy * cosPitch + zYaw * sinPitch;
    double zCam = zYaw * cosPitch - dy * sinPitch;

    if (zCam <= 0.05)
        return false;

    double fovRad = DegToRad(camera.fov);
    double focalY = ((double)viewport[3] * 0.5) / tan(fovRad * 0.5);
    double focalX = focalY;

    screenX = (float)(viewport[0] + (double)viewport[2] * 0.5 - xCam * focalX / zCam);
    screenY = (float)(viewport[1] + (double)viewport[3] * 0.5 - yCam * focalY / zCam);

    static bool projectionLogged = false;
    if (!projectionLogged) {
        char buf[256];
        snprintf(buf, sizeof(buf), "WTS camera projection active: viewport=%dx%d yaw=%.1f pitch=%.1f fov=%.1f",
                 viewport[2], viewport[3], camera.yaw, camera.pitch, camera.fov);
        Logger::Info(buf);
        projectionLogged = true;
    }

    if (!std::isfinite(screenX) || !std::isfinite(screenY))
        return false;

    return true;
}
