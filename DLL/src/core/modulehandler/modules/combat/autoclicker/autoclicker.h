#pragma once
#include "../../../modulebase.h"
#include <string>
#include <chrono>
#include <random>
#include <vector>
#include <deque>
#include <cstdint>
#include <Windows.h>

class AutoClicker : public ModuleBase {
public:
    AutoClicker() : ModuleBase("AutoClicker", "Automated clicking", ModuleCategory::COMBAT, 0) {}
    
    void OnEnable() override;
    void OnDisable() override;
    void OnUpdate() override;
    void DrawSettings() override;
    nlohmann::json SaveSettings() const override;
    void LoadSettings(const nlohmann::json& settings) override;
    bool HasSettings() const override { return true; }
    
    // ─── Settings ──────────────────────────────────────────────────────────────
    bool m_leftClick = true;
    bool m_rightClick = false;
    int m_clickPattern = 0; // 0 = Jitter, 1 = Butterfly
    float m_cpsMin = 8.0f;
    float m_cpsMax = 12.0f;
    bool m_randomize = true;
    bool m_simulateExhaust = true;
    bool m_onlyWhileHolding = true;
    bool m_breakBlocks = true;
    bool m_weaponsOnly = false;
    bool m_stopWhileEating = true;   // Stop right-clicking while eating/drinking
    
private:
    std::mt19937 m_rng;
    
    // ─── Timing state ──────────────────────────────────────────────────────────
    std::chrono::high_resolution_clock::time_point m_startTime;
    float m_delayCompensation = 0.f;
    
    // Non-blocking timestamp-based timing
    std::chrono::steady_clock::time_point m_lastLeftClickTime;
    std::chrono::steady_clock::time_point m_lastRightClickTime;
    int m_nextLeftDelayMs = 0;
    int m_nextRightDelayMs = 0;
    bool m_pendingButterflyClick = false;
    std::chrono::steady_clock::time_point m_pendingButterflyTime;
    bool m_leftWasHeld = false;
    bool m_rightWasHeld = false;
    std::deque<std::chrono::steady_clock::time_point> m_leftClickWindow;
    std::deque<std::chrono::steady_clock::time_point> m_rightClickWindow;
    bool m_hasLastRecordedClick = false;
    std::chrono::steady_clock::time_point m_lastRecordedClickTime;
    
    // ─── Randomization system (ToadClient-style) ───────────────────────────────
    // Delays are split into mouse-down delay and mouse-up delay.
    // Each half gets its own inconsistency set, producing asymmetric timing
    // that matches real human click patterns far better than symmetric delays.
    struct Inconsistency {
        float minAmountMs, maxAmountMs;
        int frequency;       // every N clicks, try to trigger
        int chance;          // % chance when frequency reached
        bool active = false;
        int freqCounter = 0;
        
        Inconsistency(float mn, float mx, int ch, int freq)
            : minAmountMs(mn), maxAmountMs(mx), chance(ch), frequency(freq) {
            Reset();
        }
        void Reset() {
            active = false;
            freqCounter = frequency > 4 ? (frequency / 5) : 0;
        }
    };
    
    struct Boost {
        int id;
        float amountMs;          // ms to subtract from delay per transition step
        int duration;            // total clicks the boost lasts
        int transitionDuration;  // clicks to ramp up/down
        int frequency;           // how often to attempt
        int freqMin, freqMax;
        bool active = false;
        bool paused = false;
        int counter = 0;
        int freqCounter = 0;
        
        Boost(float amt, int dur, int transDur, int fmin, int fmax, int _id)
            : id(_id), amountMs(amt), duration(dur), transitionDuration(transDur),
              freqMin(fmin), freqMax(fmax) {
            frequency = RandInt(fmin, fmax);
        }
        void Reset(std::mt19937& rng) {
            active = false;
            paused = false;
            counter = 0;
            freqCounter -= (int)((float)freqCounter * 0.75f);
            if (freqCounter < 0) freqCounter = 0;
            frequency = RandInt(freqMin, freqMax);
        }
        static int RandInt(int mn, int mx) {
            static std::mt19937 s_rng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
            std::uniform_int_distribution<int> d(mn, mx);
            return d(s_rng);
        }
    };
    
    // Mouse-down inconsistencies (applied before the click registers)
    std::vector<Inconsistency> m_downInconsistencies;
    // Mouse-up inconsistencies (applied before the release)
    std::vector<Inconsistency> m_upInconsistencies;
    // CPS boosts/drops (ramp up/down over multiple clicks)
    std::vector<Boost> m_boosts;
    
    // Current edited delays (modified by boosts and targeting)
    float m_editedMinDelay = 0.f;
    float m_editedMaxDelay = 0.f;
    float m_baseMinDelay = 0.f;
    float m_baseMaxDelay = 0.f;
    float m_inconsistencyDelay = 0.f;
    
    // ─── Non-blocking click hold system ────────────────────────────────────────
    struct PendingRelease {
        bool active = false;
        bool leftButton = false;
        LPARAM lParamValue = 0;
        std::chrono::steady_clock::time_point releaseTime;
    };
    PendingRelease m_pendingLeftRelease;
    PendingRelease m_pendingRightRelease;
    
    // Session stats
    int m_clickCount = 0;
    std::chrono::steady_clock::time_point m_sessionStart;
    std::vector<float> m_recentDelays;
    static constexpr size_t MAX_HISTORY = 30;
    
    // ─── Helpers ───────────────────────────────────────────────────────────────
    float RandFloat(float mn, float mx);
    int   RandInt(float mn, float mx);
    
    void UpdateDelaysFromCps();
    void UpdateRandVars();
    void ApplyInconsistencies(std::vector<Inconsistency>& incs);
    int ApplyExhaustion(int delayMs);
    int GenerateCycleDelayMs(int clicksInCycle);
    int GenerateButterflyGapMs(int cycleDelayMs);
    bool TryFireInternalClick(bool leftButton, std::chrono::steady_clock::time_point now);
    int CountRecentClicks(bool leftButton, std::chrono::steady_clock::time_point now) const;
    void TrimClickWindow(std::deque<std::chrono::steady_clock::time_point>& window,
                         std::chrono::steady_clock::time_point now) const;
    
    bool MouseDown(bool leftButton);
    void MouseUp(bool leftButton);
    void ProcessPendingReleases();
    
    bool IsMinecraftFocused();
    bool IsLookingAtBlock();
    bool IsHoldingWeapon();
    bool IsPlayerUsingItem();  // True if eating, drinking, blocking, etc.
    
    void PreciseSleepMs(float ms);
};
