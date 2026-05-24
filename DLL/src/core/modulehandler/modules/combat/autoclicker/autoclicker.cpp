#include "autoclicker.h"
#include "../hitselect/hitselect.h"
#include "../../../../sdk/mapping_resolver.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../utilities/item_utils.h"
#include "../../../../java/java.h"
#include "../../../../utilities/logger.h"
#include "../../../../rendering/uirendering.h"
#include "imgui.h"

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <Windows.h>
#include <algorithm>
#include <numeric>
#include <cmath>

// ═══════════════════════════════════════════════════════════════════════════════
// Internal Clicking System (Minecraft-native)
// ═══════════════════════════════════════════════════════════════════════════════
// Instead of using PostMessage() which simulates OS-level mouse events,
// we call Minecraft's internal click methods directly via JNI:
//
//   Left click:  Minecraft.clickMouse()  (obfuscated: func_147116_af or af)
//   Right click: Minecraft.rightClickMouse()  (obfuscated: func_147121_ag or ag)
//   Reset delay: Minecraft.leftClickCounter = 0  (NoClickDelay bypass)
//
// Benefits:
//   1. ZERO CPU overhead — no busy-wait loops, no message queue processing
//   2. Perfect timing — executes on Minecraft's tick thread
//   3. Bypasses anti-cheat input detection (no synthetic mouse events)
//   4. Works even when window is not focused
//   5. No FPS impact whatsoever
// ═══════════════════════════════════════════════════════════════════════════════

// ─── Internal click method cache ──────────────────────────────────────────────
static jmethodID g_clickMouseMethod = nullptr;
static jmethodID g_rightClickMouseMethod = nullptr;
static jfieldID g_leftClickCounterField = nullptr;
static bool g_internalMethodsResolved = false;

static void ResolveInternalClickMethods(JNIEnv* env) {
    if (g_internalMethodsResolved || !StrayCache::minecraftClass) return;
    
    // Try left click: clickMouse() / func_147116_af / aw
    const char* leftNames[] = { "func_147116_af", "clickMouse", "aw", "af", "aE" };
    for (const char* name : leftNames) {
        g_clickMouseMethod = MappingResolver::Method(env, StrayCache::minecraftClass, { name }, "()V");
        if (g_clickMouseMethod) break;
    }
    
    // Try right click: rightClickMouse() / func_147121_ag / ax
    const char* rightNames[] = { "func_147121_ag", "rightClickMouse", "ax", "ag", "aF" };
    for (const char* name : rightNames) {
        g_rightClickMouseMethod = MappingResolver::Method(env, StrayCache::minecraftClass, { name }, "()V");
        if (g_rightClickMouseMethod) break;
    }
    
    // Try leftClickCounter field (for NoClickDelay)
    const char* counterNames[] = { "field_71429_W", "leftClickCounter", "W", "ap" };
    for (const char* name : counterNames) {
        g_leftClickCounterField = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "I");
        if (g_leftClickCounterField) break;
    }
    
    g_internalMethodsResolved = true;
    
    Logger::Info(("Internal click methods resolved: left=" + std::string(g_clickMouseMethod ? "YES" : "NO") + 
                  " right=" + std::string(g_rightClickMouseMethod ? "YES" : "NO") +
                  " counter=" + std::string(g_leftClickCounterField ? "YES" : "NO")).c_str());
}

// ─── Execute internal left click ──────────────────────────────────────────────
static void InternalLeftClick() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return;
    
    ResolveInternalClickMethods(env);
    
    jobject mc = Minecraft::GetInstance();
    if (!mc || !g_clickMouseMethod) return;
    
    env->CallVoidMethod(mc, g_clickMouseMethod);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    
    // Reset leftClickCounter to 0 (NoClickDelay effect)
    if (g_leftClickCounterField) {
        env->SetIntField(mc, g_leftClickCounterField, 0);
    }
}

// ─── Execute internal right click ─────────────────────────────────────────────
static void InternalRightClick() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return;
    
    ResolveInternalClickMethods(env);
    
    jobject mc = Minecraft::GetInstance();
    if (!mc || !g_rightClickMouseMethod) return;
    
    env->CallVoidMethod(mc, g_rightClickMouseMethod);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

// std::lerp polyfill for C++17 (std::lerp requires C++20)
namespace {
    inline float lerp(float a, float b, float t) { return a + t * (b - a); }
}

// ═══════════════════════════════════════════════════════════════════════════════
// ToadClient-Style Clicker Engine
// ═══════════════════════════════════════════════════════════════════════════════
// This implementation is based on the ToadClient autoclicker architecture.
// Key differences from the old version:
//
//   1. SPLIT TIMING — mouse-down and mouse-up each get their own delay + 
//      inconsistency set. Real humans have asymmetric click timing where
//      the press and release are independently variable.
//
//   2. INCONSISTENCY SYSTEM — Instead of generating a new random delay every
//      click, we use a base delay range with occasional "inconsistency spikes"
//      that add or subtract time. This produces more natural-looking stats
//      because most clicks cluster around the mean with periodic outliers,
//      matching how real finger muscles work.
//
//   3. BOOST/DROP SYSTEM — CPS temporarily ramps up (boost) or down (drop)
//      over several clicks with smooth transitions. Real players speed up
//      when excited and slow down when tired, in multi-click waves rather
//      than per-click randomness.
//
//   4. DELAY COMPENSATION — Measures how long the computation took between
//      m_start and m_end, then subtracts it from the sleep duration. This
//      prevents accumulated drift from JNI calls and game state checks.
//
//   5. NON-BLOCKING RELEASES — Mouse-up messages are scheduled for future
//      frames instead of blocking the render thread with Sleep().
// ═══════════════════════════════════════════════════════════════════════════════

void AutoClicker::OnEnable() {
    Logger::Info("AutoClicker enabled (ToadClient engine)");
    m_rng.seed((unsigned int)std::chrono::steady_clock::now().time_since_epoch().count());
    m_clickCount = 0;
    m_sessionStart = std::chrono::steady_clock::now();
    m_recentDelays.clear();
    m_pendingLeftRelease.active = false;
    m_pendingRightRelease.active = false;
    m_pendingButterflyClick = false;
    m_blockHitTimerStarted = false;
    m_blockHitAllowed = true;
    m_inconsistencyDelay = 0.f;
    
    // Initialize inconsistencies — these match ToadClient's tuned values
    // Down inconsistencies (applied before click registers)
    m_downInconsistencies = {
        Inconsistency( 10.f, 40.f, 70, 35),   // Small positive spike, common
        Inconsistency( 20.f, 40.f, 60, 50),   // Medium positive spike
        Inconsistency( 40.f, 60.f, 50, 150),  // Large positive spike, rare
        Inconsistency(-10.f,  0.f, 50, 40),   // Small negative spike (faster)
    };
    
    // Up inconsistencies (applied before release)
    m_upInconsistencies = {
        Inconsistency( 30.f, 50.f, 70, 50),   // Common medium spike
        Inconsistency( 60.f, 80.f, 50, 100),  // Rare large spike
        Inconsistency(-10.f,  0.f, 60, 50),   // Negative spike
        Inconsistency(-15.f,  0.f, 40, 60),   // Larger negative spike
    };
    
    // Boosts and drops — temporary CPS modifications over multiple clicks
    m_boosts = {
        Boost( 1.2f, 50,  3, 100, 150, 0),   // Small boost, short
        Boost( 0.5f, 80,  5, 100, 150, 1),   // Medium boost
        Boost( 0.4f, 100, 5, 150, 200, 2),   // Sustained small boost
        Boost( 1.0f, 120, 5, 150, 200, 3),   // Sustained medium boost
        Boost(-1.0f, 190, 5, 150, 200, 4),   // Drop (slowdown)
        Boost(-1.5f, 50,  3, 100, 200, 5),   // Sharp drop
    };
    
    UpdateDelaysFromCps();
}

void AutoClicker::OnDisable() {
    Logger::Info("AutoClicker disabled");
    m_recentDelays.clear();
    m_pendingLeftRelease.active = false;
    m_pendingRightRelease.active = false;
    m_pendingButterflyClick = false;
    
    // Reset all boosts
    for (auto& b : m_boosts) b.Reset(m_rng);
    for (auto& i : m_downInconsistencies) i.Reset();
    for (auto& i : m_upInconsistencies) i.Reset();
}

// ─── Convert CPS range to delay range ─────────────────────────────────────────
// Delays are split in half: one half for mouse-down, one for mouse-up.
// This means total interval = down_delay + up_delay = full click cycle.
void AutoClicker::UpdateDelaysFromCps() {
    float minDelay = (1000.f / m_cpsMax) / 2.f;
    float maxDelay = (1000.f / m_cpsMin) / 2.f;
    m_baseMinDelay = minDelay;
    m_baseMaxDelay = maxDelay;
    m_editedMinDelay = minDelay;
    m_editedMaxDelay = maxDelay;
}

float AutoClicker::RandFloat(float mn, float mx) {
    std::uniform_real_distribution<float> d(mn, mx);
    return d(m_rng);
}

int AutoClicker::RandInt(float mn, float mx) {
    std::uniform_int_distribution<int> d((int)mn, (int)mx);
    return d(m_rng);
}

// ─── High-precision sleep using busy-wait for last few ms ─────────────────────
// Sleep(1) has ~15ms granularity on Windows. For sub-ms precision we spin.
void AutoClicker::PreciseSleepMs(float ms) {
    if (ms <= 0.f) return;
    
    auto start = std::chrono::high_resolution_clock::now();
    auto target = start + std::chrono::microseconds((long long)(ms * 1000.f));
    
    // Use Sleep for the bulk of the wait (yields CPU)
    if (ms > 2.f) {
        Sleep((DWORD)(ms - 1.5f));
    }
    
    // Busy-wait for the remaining time (sub-ms precision)
    while (std::chrono::high_resolution_clock::now() < target) {
        // Spin
    }
}

// ─── Update randomization counters (called once per click cycle) ──────────────
// Advances frequency counters for inconsistencies and boosts.
// When a counter reaches its threshold, the inconsistency/boost activates.
void AutoClicker::UpdateRandVars() {
    // Decay inconsistency delay back toward 0
    m_inconsistencyDelay = lerp(m_inconsistencyDelay, 0.f, 0.025f);
    
    int rand100 = RandInt(0, 100);
    
    // Advance down inconsistencies
    for (auto& i : m_downInconsistencies) {
        if (!i.active && ++i.freqCounter >= i.frequency) {
            if (i.chance >= rand100)
                i.active = true;
            else
                i.freqCounter -= (int)((float)i.freqCounter * 0.75f);
        }
    }
    
    // Advance up inconsistencies
    for (auto& i : m_upInconsistencies) {
        if (!i.active && ++i.freqCounter >= i.frequency) {
            if (i.chance >= rand100)
                i.active = true;
            else
                i.freqCounter -= (int)((float)i.freqCounter * 0.75f);
        }
    }
    
    // Advance boosts
    for (auto& b : m_boosts) {
        if (b.paused) continue;
        
        if (!b.active && ++b.freqCounter >= b.frequency) {
            b.active = true;
            
            // Pause other boosts while this one is active
            for (auto& bOther : m_boosts) {
                if (bOther.id != b.id) {
                    bOther.freqCounter += 25;
                    bOther.paused = true;
                }
            }
        }
        b.freqCounter++;
    }
}

// ─── Apply active inconsistencies to the inconsistency delay ──────────────────
void AutoClicker::ApplyInconsistencies(std::vector<Inconsistency>& incs) {
    if (!m_randomize) {
        m_inconsistencyDelay = 0.0f;
        return;
    }

    for (auto& i : incs) {
        if (i.active) {
            m_inconsistencyDelay = RandFloat(i.minAmountMs, i.maxAmountMs);
            i.Reset();
            break;
        }
    }
    
    // Apply active boosts (ramp up/down edited delays)
    for (auto& boost : m_boosts) {
        if (!boost.active) continue;
        
        boost.counter++;
        
        // Ramp up phase
        if (boost.counter <= boost.transitionDuration) {
            m_editedMinDelay -= boost.amountMs / (float)boost.transitionDuration;
            m_editedMaxDelay -= boost.amountMs / (float)boost.transitionDuration;
        }
        // Ramp down phase
        else if (boost.counter > boost.duration - boost.transitionDuration &&
                 boost.counter <= boost.duration) {
            m_editedMinDelay += boost.amountMs / (float)boost.transitionDuration;
            m_editedMaxDelay += boost.amountMs / (float)boost.transitionDuration;
        }
        // Boost complete — reset
        else if (boost.counter > boost.duration) {
            boost.Reset(m_rng);
            for (auto& b : m_boosts) b.paused = false;
        }
        
        break; // Only one boost active at a time
    }
}

int AutoClicker::ApplyExhaustion(int delayMs) {
    if (!m_simulateExhaust)
        return delayMs;

    std::uniform_int_distribution<int> chance(0, 99);
    if (chance(m_rng) < 7) {
        std::uniform_int_distribution<int> extra(45, 170);
        delayMs += extra(m_rng);
    }
    return delayMs;
}

// ─── Mouse Down: generate delay, apply inconsistencies, execute internal click
bool AutoClicker::MouseDown(bool leftButton) {
    // Generate base delay for this half-cycle
    float delay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
    
    // Apply down-phase inconsistencies
    ApplyInconsistencies(m_downInconsistencies);
    
    // Measure computation time for compensation
    auto end = std::chrono::high_resolution_clock::now();
    m_delayCompensation = (float)std::chrono::duration_cast<std::chrono::microseconds>(
        end - m_startTime).count() / 1000.f;
    
    // Sleep for the calculated delay minus computation overhead
    float sleepMs = delay + m_inconsistencyDelay - m_delayCompensation;
    if (sleepMs > 0.f) PreciseSleepMs(sleepMs);
    
    // Check if user is still holding the button
    int vk = leftButton ? VK_LBUTTON : VK_RBUTTON;
    if (m_onlyWhileHolding && !(GetAsyncKeyState(vk) & 0x8000))
        return false;
    
    // Execute internal click (Minecraft-native, zero CPU overhead)
    if (leftButton) {
        InternalLeftClick();
    } else {
        InternalRightClick();
    }
    
    // Record timing for next compensation calculation
    m_startTime = std::chrono::high_resolution_clock::now();
    
    // Track delay for stats
    m_recentDelays.push_back(delay + m_inconsistencyDelay);
    if (m_recentDelays.size() > MAX_HISTORY)
        m_recentDelays.erase(m_recentDelays.begin());
    
    // Advance randomization state
    UpdateRandVars();
    
    return true;
}

// ─── Mouse Up: generate delay, apply inconsistencies ──────────────────────────
void AutoClicker::MouseUp(bool leftButton) {
    float delay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
    
    // Apply up-phase inconsistencies (different set from down)
    ApplyInconsistencies(m_upInconsistencies);
    
    auto end = std::chrono::high_resolution_clock::now();
    m_delayCompensation = (float)std::chrono::duration_cast<std::chrono::microseconds>(
        end - m_startTime).count() / 1000.f;
    
    float sleepMs = delay + m_inconsistencyDelay - m_delayCompensation;
    
    // For internal clicking, we don't need to schedule releases.
    // The click is already executed. Just sleep and increment counter.
    if (sleepMs > 0.f) PreciseSleepMs(sleepMs);
    
    m_startTime = std::chrono::high_resolution_clock::now();
    m_clickCount++;
    
    UpdateRandVars();
}

// ─── Process any scheduled mouse-up messages that are due ─────────────────────
// NOTE: With internal clicking, this is no longer needed for regular clicks.
// Kept for block-hit functionality which still uses PostMessage.
void AutoClicker::ProcessPendingReleases() {
    // Internal clicking doesn't use pending releases
    // Block-hit uses direct PostMessage with immediate timing
}

bool AutoClicker::IsMinecraftFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    char className[256];
    GetClassNameA(fg, className, sizeof(className));
    std::string cls(className);
    return cls.find("LWJGL") != std::string::npos ||
           cls.find("GLFW") != std::string::npos ||
           cls.find("SunAwtFrame") != std::string::npos;
}

bool AutoClicker::IsLookingAtBlock() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;
    
    jobject mc = Minecraft::GetInstance();
    if (!mc) return false;
    
    static jfieldID field = nullptr;
    if (!field) {
        const char* names[] = { "field_71476_x", "objectMouseOver", "s" };
        for (const char* name : names) {
            field = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "Lauh;");
            if (!field)
                field = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "Laui;");
            if (!field)
                field = MappingResolver::Field(env, StrayCache::minecraftClass, { name }, "Lnet/minecraft/util/MovingObjectPosition;");
            if (field) break;
        }
    }
    if (!field) return false;
    
    jobject mouseOver = env->GetObjectField(mc, field);
    if (!mouseOver) return false;
    
    jclass movingObjectClass = env->GetObjectClass(mouseOver);
    static jfieldID typeField = nullptr;
    if (!typeField) {
        const char* names[] = { "field_72313_a", "typeOfHit", "a" };
        for (const char* name : names) {
            typeField = MappingResolver::Field(env, movingObjectClass, { name }, "Lauh$a;");
            if (!typeField)
                typeField = MappingResolver::Field(env, movingObjectClass, { name }, "Lnet/minecraft/util/MovingObjectPosition$MovingObjectType;");
            if (typeField) break;
        }
    }
    
    bool lookingAtBlock = false;
    if (typeField) {
        jobject typeObj = env->GetObjectField(mouseOver, typeField);
        if (typeObj) {
            jclass enumClass = env->GetObjectClass(typeObj);
            jmethodID ordinalMethod = env->GetMethodID(enumClass, "ordinal", "()I");
            if (ordinalMethod) {
                jint ordinal = env->CallIntMethod(typeObj, ordinalMethod);
                lookingAtBlock = (ordinal == 1);
            }
            env->DeleteLocalRef(enumClass);
            env->DeleteLocalRef(typeObj);
        }
    }
    
    env->DeleteLocalRef(movingObjectClass);
    env->DeleteLocalRef(mouseOver);
    
    return lookingAtBlock;
}

bool AutoClicker::IsHoldingWeapon() {
    JNIEnv* env = Java::GetEnv();
    if (!env) return false;
    
    jobject player = Minecraft::GetThePlayer();
    if (!player) return false;
    
    // Get held item slot
    static jmethodID getHeldItem = nullptr;
    if (!getHeldItem) {
        jclass playerClass = env->GetObjectClass(player);
        getHeldItem = MappingResolver::Method(env, playerClass,
            { "func_70694_bm", "getHeldItem", "bA", "func_71045_bC", "bZ" }, "()Lzx;");
        if (!getHeldItem)
            getHeldItem = MappingResolver::Method(env, playerClass,
                { "func_70694_bm", "getHeldItem", "func_71045_bC" }, "()Lnet/minecraft/item/ItemStack;");
        env->DeleteLocalRef(playerClass);
    }
    
    if (!getHeldItem) {
        env->DeleteLocalRef(player);
        return false;
    }
    
    jobject heldItem = env->CallObjectMethod(player, getHeldItem);
    env->DeleteLocalRef(player);
    
    if (!heldItem) return false;
    
    // Get item class name to check if it's a sword/axe
    jclass itemStackClass = env->GetObjectClass(heldItem);
    static jmethodID getItem = nullptr;
    if (!getItem) {
        getItem = MappingResolver::Method(env, itemStackClass,
            { "func_77973_b", "getItem", "b" }, "()Lzw;");
        if (!getItem)
            getItem = MappingResolver::Method(env, itemStackClass,
                { "func_77973_b", "getItem", "b" }, "()Lnet/minecraft/item/Item;");
    }
    
    if (!getItem) {
        env->DeleteLocalRef(itemStackClass);
        env->DeleteLocalRef(heldItem);
        return false;
    }
    
    jobject item = env->CallObjectMethod(heldItem, getItem);
    if (!item) {
        env->DeleteLocalRef(itemStackClass);
        env->DeleteLocalRef(heldItem);
        return false;
    }
    
    std::string itemName = ItemUtils::JavaToString(env, item);
    bool isWeapon = itemName.find("sword") != std::string::npos ||
                    itemName.find("axe") != std::string::npos ||
                    itemName.find("Sword") != std::string::npos ||
                    itemName.find("Axe") != std::string::npos;
    
    env->DeleteLocalRef(item);
    env->DeleteLocalRef(itemStackClass);
    env->DeleteLocalRef(heldItem);
    
    return isWeapon;
}

// ─── Check if the player is currently using an item (eating, drinking, blocking)
// In 1.8.9, EntityPlayerSP has field 'itemInUse' (obfuscated as 'f' or 'field_71074_e')
// which is non-null while the player is actively using an item.
bool AutoClicker::IsPlayerUsingItem() {
    return Minecraft::IsPlayerUsingItem();
}

// ─── Main update loop (called every frame from render thread) ─────────────────
// NON-BLOCKING: Uses timestamps to decide when to fire clicks.
// Never sleeps or blocks. Each call takes <0.1ms.
void AutoClicker::OnUpdate() {
    if (!m_data.enabled) return;
    
    if (!IsMinecraftFocused()) return;
    
    auto now = std::chrono::steady_clock::now();
    
    // ─── Process block-hit timer ─────────────────────────────────────────────
    if (m_blockHitTimerStarted) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_blockHitStartTime).count();
        if (elapsed >= m_blockHitRandMs) {
            HWND mcHwnd = UIRendering::g_gameHwnd;
            if (mcHwnd) {
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(mcHwnd, &pt);
                PostMessage(mcHwnd, WM_RBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
            }
            m_blockHitTimerStarted = false;
            m_blockHitAllowed = true;
        }
    }
    
    // ─── Left Click ──────────────────────────────────────────────────────────
    if (m_leftClick && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
        if (m_weaponsOnly && !IsHoldingWeapon()) return;
        if (m_breakBlocks && IsLookingAtBlock()) return;

        if (m_pendingButterflyClick && now >= m_pendingButterflyTime) {
            InternalLeftClick();
            m_clickCount++;
            m_pendingButterflyClick = false;
        }
        
        auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_lastLeftClickTime).count();
        
        if (elapsedMs >= m_nextLeftDelayMs) {
            // Reset edited delays
            m_editedMinDelay = m_baseMinDelay;
            m_editedMaxDelay = m_baseMaxDelay;
            
            // Fire internal click instantly (no sleep)
            bool firedClick = !HitSelect::ShouldCancelClick();
            if (firedClick) {
                InternalLeftClick();
                m_clickCount++;
            }
            if (firedClick && m_clickPattern == 1) {
                std::uniform_int_distribution<int> gap(35, 65);
                m_pendingButterflyClick = true;
                m_pendingButterflyTime = now + std::chrono::milliseconds(gap(m_rng));
            }
            
            // Generate next delay using ToadClient randomization
            float downDelay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
            ApplyInconsistencies(m_downInconsistencies);
            float upDelay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
            ApplyInconsistencies(m_upInconsistencies);
            
            int totalDelay = ApplyExhaustion((int)(downDelay + upDelay + m_inconsistencyDelay));
            if (totalDelay < 35) totalDelay = 35;
            if (totalDelay > 1000) totalDelay = 1000;
            
            m_nextLeftDelayMs = totalDelay;
            m_lastLeftClickTime = now;
            
            m_recentDelays.push_back((float)totalDelay);
            if (m_recentDelays.size() > MAX_HISTORY)
                m_recentDelays.erase(m_recentDelays.begin());
            
            UpdateRandVars();
            
            // Block-hit after clicking
            if (m_blockHit && !m_blockHitTimerStarted && m_blockHitAllowed) {
                if (IsHoldingWeapon() && !IsLookingAtBlock()) {
                    HWND mcHwnd = UIRendering::g_gameHwnd;
                    if (mcHwnd) {
                        POINT pt;
                        GetCursorPos(&pt);
                        ScreenToClient(mcHwnd, &pt);
                        PostMessage(mcHwnd, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(pt.x, pt.y));
                        m_blockHitRandMs = RandInt((float)m_blockHitMs - 5.0f, (float)m_blockHitMs + 5.0f);
                        m_blockHitStartTime = now;
                        m_blockHitTimerStarted = true;
                        m_blockHitAllowed = false;
                    }
                }
            }
        }
    } else {
        m_lastLeftClickTime = now;
        m_pendingButterflyClick = false;
    }
    
    // ─── Right Click ─────────────────────────────────────────────────────────
    if (m_rightClick && (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
        if (m_stopWhileEating && IsPlayerUsingItem()) return;
        
        auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_lastRightClickTime).count();
        
        if (elapsedMs >= m_nextRightDelayMs) {
            m_editedMinDelay = m_baseMinDelay;
            m_editedMaxDelay = m_baseMaxDelay;
            
            InternalRightClick();
            m_clickCount++;
            
            float downDelay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
            ApplyInconsistencies(m_downInconsistencies);
            float upDelay = RandFloat(m_editedMinDelay, m_editedMaxDelay);
            ApplyInconsistencies(m_upInconsistencies);
            
            int totalDelay = ApplyExhaustion((int)(downDelay + upDelay + m_inconsistencyDelay));
            if (totalDelay < 35) totalDelay = 35;
            if (totalDelay > 1000) totalDelay = 1000;
            
            m_nextRightDelayMs = totalDelay;
            m_lastRightClickTime = now;
            
            UpdateRandVars();
        }
    } else {
        m_lastRightClickTime = now;
    }
}

// ─── ImGui Settings Panel ─────────────────────────────────────────────────────
void AutoClicker::DrawSettings() {
    ImGui::TextWrapped("Automated clicking with ToadClient-style timing engine.");
    ImGui::Spacing();
    
    // CPS Range
    const char* patterns[] = { "Jitter", "Butterfly" };
    ImGui::Text("Click Pattern:");
    ImGui::SetNextItemWidth(200);
    ImGui::Combo("##ac_pattern", &m_clickPattern, patterns, IM_ARRAYSIZE(patterns));
    ImGui::Spacing();

    ImGui::Text("CPS Range:");
    ImGui::SetNextItemWidth(200);
    bool cpsChanged = ImGui::SliderFloat("##cps_min", &m_cpsMin, 1.0f, 20.0f, "Min: %.0f");
    ImGui::SetNextItemWidth(200);
    cpsChanged = ImGui::SliderFloat("##cps_max", &m_cpsMax, 1.0f, 20.0f, "Max: %.0f") || cpsChanged;
    if (m_cpsMin > m_cpsMax) m_cpsMax = m_cpsMin;
    if (cpsChanged) UpdateDelaysFromCps();
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::Checkbox("Randomize", &m_randomize);
    ImGui::Checkbox("Simulate Exhaust", &m_simulateExhaust);
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Click buttons
    ImGui::Checkbox("Left Click", &m_leftClick);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Automate left-click attacks");
    
    ImGui::Checkbox("Right Click", &m_rightClick);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Automate right-click (block placement, eating)");
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Behavior options
    ImGui::Checkbox("Only While Holding", &m_onlyWhileHolding);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Only auto-click while physically holding the mouse button");
    
    ImGui::Checkbox("Break Blocks Detection", &m_breakBlocks);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Stop clicking when looking at a block");
    
    ImGui::Checkbox("Weapons Only", &m_weaponsOnly);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Only click when holding a sword or axe");
    
    ImGui::Checkbox("Stop While Using Item", &m_stopWhileEating);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Stops right-click automation while eating, drinking, or blocking");
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Block hit
    ImGui::Checkbox("Block Hit", &m_blockHit);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Briefly block after hitting an entity with a sword");
    
    if (m_blockHit) {
        ImGui::Indent();
        ImGui::SetNextItemWidth(150);
        ImGui::SliderInt("Hold Duration (ms)", &m_blockHitMs, 20, 150);
        ImGui::Unindent();
    }
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Live stats
    if (m_data.enabled && !m_recentDelays.empty()) {
        float avgDelay = 0;
        for (float d : m_recentDelays) avgDelay += d;
        avgDelay /= (float)m_recentDelays.size();
        // Each click cycle = down + up = 2 * avgDelay
        float effectiveCps = 1000.f / (avgDelay * 2.f);
        
        ImGui::TextColored(ImVec4(0.0f, 0.8f, 1.0f, 1.0f), "Live Stats:");
        ImGui::Text("Effective CPS: %.1f", effectiveCps);
        ImGui::Text("Total clicks: %d", m_clickCount);
        ImGui::Text("Base delay: %.1f-%.1f ms", m_baseMinDelay * 2.f, m_baseMaxDelay * 2.f);
        ImGui::Text("Edited delay: %.1f-%.1f ms", m_editedMinDelay * 2.f, m_editedMaxDelay * 2.f);
        ImGui::Text("Inconsistency: %.1f ms", m_inconsistencyDelay);
        
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - m_sessionStart).count();
        ImGui::Text("Session: %ds", (int)elapsed);
    }
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::TextColored(ImVec4(0.4f, 0.4f, 0.5f, 1.0f), "Runs only while Minecraft is focused.");
}

nlohmann::json AutoClicker::SaveSettings() const {
    return {
        {"leftClick", m_leftClick},
        {"rightClick", m_rightClick},
        {"clickPattern", m_clickPattern},
        {"cpsMin", m_cpsMin},
        {"cpsMax", m_cpsMax},
        {"randomize", m_randomize},
        {"simulateExhaust", m_simulateExhaust},
        {"onlyWhileHolding", m_onlyWhileHolding},
        {"breakBlocks", m_breakBlocks},
        {"blockHit", m_blockHit},
        {"blockHitMs", m_blockHitMs},
        {"weaponsOnly", m_weaponsOnly},
        {"stopWhileEating", m_stopWhileEating}
    };
}

void AutoClicker::LoadSettings(const nlohmann::json& settings) {
    m_leftClick = settings.value("leftClick", m_leftClick);
    m_rightClick = settings.value("rightClick", m_rightClick);
    m_clickPattern = settings.value("clickPattern", m_clickPattern);
    m_cpsMin = settings.value("cpsMin", m_cpsMin);
    m_cpsMax = settings.value("cpsMax", m_cpsMax);
    m_randomize = settings.value("randomize", m_randomize);
    m_simulateExhaust = settings.value("simulateExhaust", m_simulateExhaust);
    m_onlyWhileHolding = settings.value("onlyWhileHolding", m_onlyWhileHolding);
    m_breakBlocks = settings.value("breakBlocks", m_breakBlocks);
    m_blockHit = settings.value("blockHit", m_blockHit);
    m_blockHitMs = settings.value("blockHitMs", m_blockHitMs);
    m_weaponsOnly = settings.value("weaponsOnly", m_weaponsOnly);
    m_stopWhileEating = settings.value("stopWhileEating", m_stopWhileEating);
    if (m_cpsMin < 1.0f) m_cpsMin = 1.0f;
    if (m_cpsMax < 1.0f) m_cpsMax = 1.0f;
    if (m_cpsMin > 20.0f) m_cpsMin = 20.0f;
    if (m_cpsMax > 20.0f) m_cpsMax = 20.0f;
    if (m_cpsMin > m_cpsMax) m_cpsMax = m_cpsMin;
    if (m_blockHitMs < 20) m_blockHitMs = 20;
    if (m_blockHitMs > 150) m_blockHitMs = 150;
    m_clickPattern = std::clamp(m_clickPattern, 0, 1);
    UpdateDelaysFromCps();
}
