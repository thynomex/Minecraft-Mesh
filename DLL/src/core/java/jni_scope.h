#pragma once
//
// JNI scope + exception-check helpers.
//
// Two problems this header solves:
//
//   1. JNI guarantees only 16 local refs by default. Reflection-heavy loops
//      (iterating getDeclaredFields, walking superclasses, decoding strings)
//      blow past that easily. JniScope wraps PushLocalFrame/PopLocalFrame so
//      every ref created inside it is released on scope exit, and any pending
//      exception is cleared so it cannot leak out into unsuspecting callers.
//
//   2. The JVM aborts the process on the next non-exception-aware JNI call if
//      a pending exception is left set. JNI_OR_NULL wraps a JNI call,
//      ExceptionCheck()s afterwards, optionally ExceptionDescribe()s under
//      MESH_MAPPING_DEBUG, then ExceptionClear()s and yields nullptr.
//
// Usage:
//
//   JNIEnv* env = Java::GetEnv();
//   if (!env) return;
//   JniScope scope(env, 32);                   // 32 ref slots, auto-pop on dtor
//   jclass cls   = JNI_OR_NULL(env, env->FindClass("foo/Bar"));
//   jobject inst = JNI_OR_NULL(env, env->NewObject(cls, ctor));
//
#include <jni.h>
#include <Windows.h>

class JniScope {
public:
    JniScope(JNIEnv* env, jint capacity = 16) : m_env(env), m_pushed(false) {
        if (m_env && m_env->PushLocalFrame(capacity) == 0) {
            m_pushed = true;
        }
    }

    ~JniScope() {
        if (!m_env) return;
        if (m_env->ExceptionCheck())
            m_env->ExceptionClear();
        if (m_pushed)
            m_env->PopLocalFrame(nullptr);
    }

    JniScope(const JniScope&) = delete;
    JniScope& operator=(const JniScope&) = delete;

    bool ok() const { return m_pushed; }
    JNIEnv* env() const { return m_env; }

private:
    JNIEnv* m_env;
    bool    m_pushed;
};

namespace jni_detail {
    inline bool DebugEnabled() {
        static int enabled = -1;
        if (enabled == -1) {
            char value[8] = {};
            enabled = GetEnvironmentVariableA("MESH_MAPPING_DEBUG", value, sizeof(value)) > 0 ? 1 : 0;
        }
        return enabled == 1;
    }
}

// Run a JNI expression that returns a pointer-like value. If the expression
// leaves a pending exception, optionally describe it (debug builds), clear it,
// and yield nullptr. The macro is statement-expression-free and works in any
// expression position via the comma operator.
#define JNI_OR_NULL(env, expr) ([&]() -> decltype(expr) {                  \
        auto _jni_or_null_result = (expr);                                 \
        if ((env) && (env)->ExceptionCheck()) {                            \
            if (jni_detail::DebugEnabled())                                \
                (env)->ExceptionDescribe();                                \
            (env)->ExceptionClear();                                       \
            return decltype(expr)(nullptr);                                \
        }                                                                  \
        return _jni_or_null_result;                                        \
    }())

// Run a JNI expression whose return value is uninteresting (void or ignorable)
// and clear any pending exception afterwards.
#define JNI_CHECKED(env, expr) do {                                        \
        (expr);                                                            \
        if ((env) && (env)->ExceptionCheck()) {                            \
            if (jni_detail::DebugEnabled())                                \
                (env)->ExceptionDescribe();                                \
            (env)->ExceptionClear();                                       \
        }                                                                  \
    } while (0)
