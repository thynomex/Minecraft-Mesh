#include "String.h"
#include "../../../java/java.h"
#include "../../strayCache.h"

std::string JString::GetString(jobject jstr) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !jstr) return "";
    
    const char* str = env->GetStringUTFChars((jstring)jstr, nullptr);
    std::string result(str);
    env->ReleaseStringUTFChars((jstring)jstr, str);
    
    return result;
}

jstring JString::CreateString(const char* str) {
    JNIEnv* env = Java::GetEnv();
    if (!env) return nullptr;
    
    return env->NewStringUTF(str);
}
