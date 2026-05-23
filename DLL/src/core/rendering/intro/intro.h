#pragma once
#include <windows.h>

class Intro {
public:
    void Init();
    bool IsDone();
    void Render(int screenWidth, int screenHeight);
};

Intro& GetIntroAnim();
