#pragma once
#include <jni.h>

class World {
public:
    static jobject GetLoadedEntityList(jobject world);
    static jobject GetLoadedTileEntityList(jobject world);
    static jobject RayTraceBlocks(jobject world, jobject start, jobject end,
                                  bool stopOnLiquid = false,
                                  bool ignoreBlockWithoutBoundingBox = true,
                                  bool returnLastUncollidableBlock = false);
};
