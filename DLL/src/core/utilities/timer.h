#pragma once
#include <chrono>

// ═══════════════════════════════════════════════════════════════════════════════
// Precise Sleep — Sub-millisecond timing for click automation
// ═══════════════════════════════════════════════════════════════════════════════
// Windows Sleep() has ~15.6ms resolution by default (timer granularity).
// This utility uses adaptive spin-lock: Sleep(1) for coarse waiting,
// then busy-waits the final fraction for exact sub-ms precision.
//
// Usage:
//   PreciseSleep(0.035);  // sleep exactly 35ms
//   PreciseSleepMs(35);   // same thing, in milliseconds
// ═══════════════════════════════════════════════════════════════════════════════

namespace Timing {

inline void PreciseSleep(double seconds) {
    using namespace std::chrono;

    if (seconds <= 0.0) return;

    auto target = high_resolution_clock::now() + duration_cast<high_resolution_clock::duration>(
        duration<double>(seconds));

    // Phase 1: Coarse sleep with Sleep(1) until ~2ms remaining
    // This saves CPU while getting close to target
    constexpr double COARSE_THRESHOLD = 0.002; // 2ms
    while (true) {
        double remaining = duration<double>(target - high_resolution_clock::now()).count();
        if (remaining <= COARSE_THRESHOLD) break;
        Sleep(1);
    }

    // Phase 2: Spin-lock for exact timing (sub-ms precision)
    while (high_resolution_clock::now() < target) {
        // Busy wait — yields nothing, but guarantees precision
    }
}

inline void PreciseSleepMs(double milliseconds) {
    PreciseSleep(milliseconds / 1000.0);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Timer — Simple high-resolution stopwatch
// ═══════════════════════════════════════════════════════════════════════════════
class Timer {
public:
    Timer() { Start(); }

    void Start() {
        m_start = std::chrono::high_resolution_clock::now();
    }

    // Returns elapsed time in milliseconds (default)
    template<typename DurationT = std::chrono::milliseconds>
    float Elapsed() const {
        return (float)std::chrono::duration_cast<DurationT>(
            std::chrono::high_resolution_clock::now() - m_start).count();
    }

    float ElapsedMs() const { return Elapsed<std::chrono::milliseconds>(); }
    float ElapsedUs() const { return Elapsed<std::chrono::microseconds>(); }
    float ElapsedSec() const { return Elapsed<std::chrono::seconds>(); }

private:
    std::chrono::high_resolution_clock::time_point m_start;
};

} // namespace Timing
