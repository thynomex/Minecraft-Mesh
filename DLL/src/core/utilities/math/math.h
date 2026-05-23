#pragma once
#include <cmath>
#include <Windows.h>

constexpr float MESH_PI = 3.14159265358979323846f;

class Math {
public:
    static float DegToRad(float deg) {
        return deg * MESH_PI / 180.0f;
    }
    
    static float RadToDeg(float rad) {
        return rad * 180.0f / MESH_PI;
    }
    
    static float Clamp(float value, float min, float max) {
        if (value < min) return min;
        if (value > max) return max;
        return value;
    }
    
    // World to Screen projection for Minecraft 1.8.9
    // Returns true if point is on screen, false if behind camera or off-screen
    static bool WorldToScreen(double worldX, double worldY, double worldZ, 
                              float& screenX, float& screenY);
    static void CaptureWorldMatrices();
    static bool GetWorldRenderMatrices(double model[16], double projection[16]);
    static bool GetRenderOrigin(double& x, double& y, double& z);
};
