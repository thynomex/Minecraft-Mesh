#pragma once
#include <jni.h>
#include <string>

class JString {
public:
    static std::string GetString(jobject jstr);
    static jstring CreateString(const char* str);
};
