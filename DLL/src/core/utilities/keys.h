#pragma once
#include <Windows.h>

class Keys {
public:
    static bool IsKeyPressed(int key) {
        return (GetAsyncKeyState(key) & 0x8000) != 0;
    }
    
    static bool IsKeyJustPressed(int key) {
        if (key < 0 || key >= 256) return false;
        bool currentState = IsKeyPressed(key);
        bool result = currentState && !s_lastStates[key];
        s_lastStates[key] = currentState;
        return result;
    }
    
    static void Update() {
        // Call once per frame to update key states
        for (int i = 0; i < 256; i++) {
            s_lastStates[i] = IsKeyPressed(i);
        }
    }
    
private:
    static bool s_lastStates[256];
};
