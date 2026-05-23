#pragma once
#include <Windows.h>

class Render {
public:
    static void DrawRect(float x, float y, float w, float h, unsigned int color);
    static void DrawString(float x, float y, unsigned int color, const char* text);
};
