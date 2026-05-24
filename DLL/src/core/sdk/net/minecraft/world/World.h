#pragma once
#include <jni.h>

class World {
public:
    static jobject GetLoadedEntityList(jobject world);
    static jobject GetLoadedTileEntityList(jobject world);
};
