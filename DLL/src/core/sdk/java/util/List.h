#pragma once
#include <jni.h>

class JList {
public:
    static int Size(jobject list);
    static jobject Get(jobject list, int index);
};
