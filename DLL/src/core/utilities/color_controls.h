#pragma once

#include "imgui.h"
#include <algorithm>

namespace ColorControls {
struct Preset {
    const char* name;
    int r;
    int g;
    int b;
};

inline float ToFloat(int value) {
    return (float)std::clamp(value, 0, 255) / 255.0f;
}

inline int ToByte(float value) {
    return std::clamp((int)(value * 255.0f + 0.5f), 0, 255);
}

inline void StoreColor3(const float color[3], int out[3]) {
    out[0] = ToByte(color[0]);
    out[1] = ToByte(color[1]);
    out[2] = ToByte(color[2]);
}

inline void StoreColor4(const float color[4], int out[4]) {
    out[0] = ToByte(color[0]);
    out[1] = ToByte(color[1]);
    out[2] = ToByte(color[2]);
    out[3] = ToByte(color[3]);
}

inline bool PresetSwatches(const Preset* presets, int count, float color[4], bool alpha) {
    bool changed = false;
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine();
        ImVec4 preset(ToFloat(presets[i].r), ToFloat(presets[i].g), ToFloat(presets[i].b), alpha ? color[3] : 1.0f);
        ImGui::PushID(i);
        if (ImGui::ColorButton("##preset", preset, ImGuiColorEditFlags_NoTooltip, ImVec2(22.0f, 22.0f))) {
            color[0] = preset.x;
            color[1] = preset.y;
            color[2] = preset.z;
            if (!alpha) color[3] = 1.0f;
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", presets[i].name);
        ImGui::PopID();
    }
    return changed;
}

inline bool ColorControl4(const char* label, int color[4]) {
    static const Preset presets[] = {
        { "Mesh", 155, 231, 183 },
        { "White", 255, 255, 255 },
        { "Red", 255, 45, 45 },
        { "Gold", 255, 205, 75 },
        { "Cyan", 60, 210, 255 },
        { "Purple", 190, 90, 255 },
        { "Pink", 255, 95, 180 }
    };

    float current[4] = { ToFloat(color[0]), ToFloat(color[1]), ToFloat(color[2]), ToFloat(color[3]) };
    bool changed = false;

    ImGui::PushID(label);
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    if (ImGui::ColorButton("##swatch", ImVec4(current[0], current[1], current[2], current[3]),
        ImGuiColorEditFlags_AlphaPreviewHalf, ImVec2(34.0f, 22.0f))) {
        ImGui::OpenPopup("picker");
    }
    if (ImGui::BeginPopup("picker")) {
        changed |= ImGui::ColorPicker4("##picker", current,
            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
        ImGui::Spacing();
        changed |= PresetSwatches(presets, IM_ARRAYSIZE(presets), current, true);
        ImGui::EndPopup();
    }
    ImGui::PopID();

    if (changed)
        StoreColor4(current, color);
    return changed;
}

inline bool ColorControl3(const char* label, int color[3]) {
    static const Preset presets[] = {
        { "Mesh", 155, 231, 183 },
        { "White", 255, 255, 255 },
        { "Red", 255, 45, 45 },
        { "Gold", 255, 205, 75 },
        { "Cyan", 60, 210, 255 },
        { "Purple", 190, 90, 255 },
        { "Pink", 255, 95, 180 }
    };

    float current[4] = { ToFloat(color[0]), ToFloat(color[1]), ToFloat(color[2]), 1.0f };
    bool changed = false;

    ImGui::PushID(label);
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    if (ImGui::ColorButton("##swatch", ImVec4(current[0], current[1], current[2], 1.0f),
        ImGuiColorEditFlags_NoAlpha, ImVec2(34.0f, 22.0f))) {
        ImGui::OpenPopup("picker");
    }
    if (ImGui::BeginPopup("picker")) {
        changed |= ImGui::ColorPicker3("##picker", current, ImGuiColorEditFlags_NoInputs);
        ImGui::Spacing();
        changed |= PresetSwatches(presets, IM_ARRAYSIZE(presets), current, false);
        ImGui::EndPopup();
    }
    ImGui::PopID();

    if (changed)
        StoreColor3(current, color);
    return changed;
}

inline bool ColorControlRGB(const char* label, int& r, int& g, int& b) {
    int color[3] = { r, g, b };
    bool changed = ColorControl3(label, color);
    if (changed) {
        r = color[0];
        g = color[1];
        b = color[2];
    }
    return changed;
}
}
