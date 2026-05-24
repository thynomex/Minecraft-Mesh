#pragma once
#include <jni.h>

class Vec3 {
public:
    static jobject New(double x, double y, double z);
    static double GetX(jobject vec);
    static double GetY(jobject vec);
    static double GetZ(jobject vec);
};
