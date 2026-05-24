#pragma once

#include "imgui.h"
#include <string>
#include <unordered_map>

class RenderTextCache {
public:
    static ImVec2 Size(const char* text, float scaleKey = 1.0f) {
        if (!text || !*text)
            return ImVec2(0.0f, 0.0f);
        std::string key(text);
        key.push_back('|');
        key += std::to_string((int)(scaleKey * 1000.0f));
        auto it = s_sizes.find(key);
        if (it != s_sizes.end())
            return it->second;
        ImVec2 size = ImGui::CalcTextSize(text);
        if (s_sizes.size() > 1024)
            s_sizes.clear();
        s_sizes.emplace(std::move(key), size);
        return size;
    }

private:
    inline static std::unordered_map<std::string, ImVec2> s_sizes{};
};
