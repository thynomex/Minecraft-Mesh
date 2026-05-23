#include "List.h"
#include "../../../java/java.h"
#include "../../strayCache.h"

int JList::Size(jobject list) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !list) return 0;
    
    jmethodID method = env->GetMethodID(StrayCache::listClass, "size", "()I");
    if (method) {
        return env->CallIntMethod(list, method);
    }
    return 0;
}

jobject JList::Get(jobject list, int index) {
    JNIEnv* env = Java::GetEnv();
    if (!env || !list) return nullptr;
    
    jmethodID method = env->GetMethodID(StrayCache::listClass, "get", "(I)Ljava/lang/Object;");
    if (method) {
        return env->CallObjectMethod(list, method, index);
    }
    return nullptr;
}
