#include "hitselect.h"
#include "imgui.h"
#include <algorithm>
#include <random>
#include <Windows.h>

static bool s_active = false;
static int s_pauseMs = 120;
static int s_cancelRate = 35;
static unsigned long s_pauseUntil = 0;
static std::mt19937 s_rng((unsigned int)GetTickCount());

void HitSelect::OnUpdate() {
    s_active = IsEnabled();
    s_pauseMs = m_pauseMs;
    s_cancelRate = m_cancelRate;
}

bool HitSelect::ShouldCancelClick() {
    if (!s_active) return false;
    unsigned long now = GetTickCount();
    if (s_pauseUntil && now < s_pauseUntil)
        return true;
    if (s_pauseUntil && now >= s_pauseUntil)
        s_pauseUntil = 0;
    std::uniform_int_distribution<int> chance(1, 100);
    if (chance(s_rng) <= s_cancelRate) {
        s_pauseUntil = now + (DWORD)s_pauseMs;
        return true;
    }
    return false;
}

void HitSelect::DrawSettings() {
    const char* modes[] = { "Burst", "Criticals" };
    ImGui::Combo("Mode", &m_mode, modes, IM_ARRAYSIZE(modes));
    ImGui::SliderInt("Pause Duration", &m_pauseMs, 20, 400, "%d ms");
    ImGui::Checkbox("Wait First Hit", &m_waitFirstHit);
    ImGui::Checkbox("Fake Swing", &m_fakeSwing);
    ImGui::SliderInt("Cancel Rate", &m_cancelRate, 0, 100, "%d%%");
    ImGui::TextWrapped("Affects AutoClicker click timing.");
}

nlohmann::json HitSelect::SaveSettings() const {
    return {{"mode", m_mode}, {"pauseMs", m_pauseMs}, {"waitFirstHit", m_waitFirstHit}, {"fakeSwing", m_fakeSwing}, {"cancelRate", m_cancelRate}};
}

void HitSelect::LoadSettings(const nlohmann::json& settings) {
    m_mode = std::clamp(settings.value("mode", m_mode), 0, 1);
    m_pauseMs = std::clamp(settings.value("pauseMs", m_pauseMs), 20, 400);
    m_waitFirstHit = settings.value("waitFirstHit", m_waitFirstHit);
    m_fakeSwing = settings.value("fakeSwing", m_fakeSwing);
    m_cancelRate = std::clamp(settings.value("cancelRate", m_cancelRate), 0, 100);
}
