#include "sprintreset.h"
#include "../../../../utilities/item_utils.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>

void SprintReset::Key(int vk, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = (WORD)vk;
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

void SprintReset::OnUpdate() {
    bool click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    unsigned long now = GetTickCount();
    if (m_actionUntil && now >= m_actionUntil) {
        Key(m_mode == 1 ? VK_LSHIFT : 'W', true);
        m_actionUntil = 0;
    }
    if (m_mousePressed && (!click || m_lastClick)) {
        m_lastClick = click;
        return;
    }
    m_lastClick = click;
    if (m_weaponOnly) {
        std::string held = ItemUtils::GetHotbarItemName(ItemUtils::GetCurrentSlot());
        std::transform(held.begin(), held.end(), held.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (held.find("sword") == std::string::npos && held.find("axe") == std::string::npos) return;
    }
    Sleep((DWORD)m_delayMs);
    if (m_mode == 0 || m_mode == 2) Key('W', false);
    if (m_mode == 1) Key(VK_LSHIFT, true);
    m_actionUntil = GetTickCount() + (DWORD)m_durationMs;
}

void SprintReset::DrawSettings() {
    const char* modes[] = { "WTap", "Sneak", "NoStop" };
    ImGui::Combo("Mode", &m_mode, modes, IM_ARRAYSIZE(modes));
    ImGui::SliderInt("Delay", &m_delayMs, 0, 180, "%d ms");
    ImGui::SliderInt("Duration", &m_durationMs, 10, 180, "%d ms");
    ImGui::Checkbox("Mouse Pressed", &m_mousePressed);
    ImGui::Checkbox("Weapon Only", &m_weaponOnly);
}

nlohmann::json SprintReset::SaveSettings() const {
    return {{"mode", m_mode}, {"delayMs", m_delayMs}, {"durationMs", m_durationMs}, {"mousePressed", m_mousePressed}, {"weaponOnly", m_weaponOnly}};
}

void SprintReset::LoadSettings(const nlohmann::json& settings) {
    m_mode = std::clamp(settings.value("mode", m_mode), 0, 2);
    m_delayMs = std::clamp(settings.value("delayMs", m_delayMs), 0, 180);
    m_durationMs = std::clamp(settings.value("durationMs", m_durationMs), 10, 180);
    m_mousePressed = settings.value("mousePressed", m_mousePressed);
    m_weaponOnly = settings.value("weaponOnly", m_weaponOnly);
}
