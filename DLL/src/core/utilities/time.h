#pragma once
#include <chrono>

class Time {
public:
    static long long GetCurrentTimeMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
    }
    
    static double GetDeltaTime() {
        static auto lastTime = std::chrono::high_resolution_clock::now();
        auto currentTime = std::chrono::high_resolution_clock::now();
        double delta = std::chrono::duration<double>(currentTime - lastTime).count();
        lastTime = currentTime;
        return delta;
    }
};
