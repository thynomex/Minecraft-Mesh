#include "notification_manager.h"
#include "menu/menu.h"
#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {
struct Notification {
    unsigned long long id = 0;
    NotificationType type = NotificationType::Info;
    std::string title;
    std::string message;
    double created = 0.0;
    float duration = 3.2f;
};

std::deque<Notification> g_notifications;
std::mutex g_notificationsMutex;
unsigned long long g_nextId = 1;

double NowSeconds() {
    using Clock = std::chrono::steady_clock;
    static const auto start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

ImU32 Col(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

float EaseOutCubic(float t) {
    t = (std::max)(0.0f, (std::min)(1.0f, t));
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

std::string FitText(ImFont* font, float size, const std::string& text, float maxWidth) {
    if (!font || text.empty() || maxWidth <= 8.0f)
        return "";
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth)
        return text;

    const char* suffix = "...";
    float suffixWidth = font->CalcTextSizeA(size, FLT_MAX, 0.0f, suffix).x;
    if (suffixWidth >= maxWidth)
        return "";

    size_t lo = 0;
    size_t hi = text.size();
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        std::string candidate = text.substr(0, mid);
        float width = font->CalcTextSizeA(size, FLT_MAX, 0.0f, candidate.c_str()).x + suffixWidth;
        if (width <= maxWidth)
            lo = mid;
        else
            hi = mid - 1;
    }
    return text.substr(0, lo) + suffix;
}

void TypeColors(NotificationType type, ImU32& accent, ImU32& iconBg, const char*& icon) {
    switch (type) {
        case NotificationType::Success:
            accent = Col(155, 231, 183, 255);
            iconBg = Col(28, 71, 53, 235);
            icon = "+";
            break;
        case NotificationType::Warning:
            accent = Col(248, 203, 105, 255);
            iconBg = Col(86, 62, 24, 235);
            icon = "!";
            break;
        case NotificationType::Error:
            accent = Col(255, 105, 105, 255);
            iconBg = Col(84, 32, 34, 235);
            icon = "x";
            break;
        case NotificationType::Info:
        default:
            accent = Col(120, 200, 255, 255);
            iconBg = Col(26, 52, 75, 235);
            icon = "i";
            break;
    }
}
}

void NotificationManager::Push(NotificationType type, const std::string& title, const std::string& message, float durationSeconds) {
    Notification notification;
    notification.type = type;
    notification.title = title.empty() ? "Mesh" : title;
    notification.message = message;
    notification.created = NowSeconds();
    notification.duration = (std::max)(1.2f, (std::min)(8.0f, durationSeconds));

    std::lock_guard<std::mutex> lock(g_notificationsMutex);
    notification.id = g_nextId++;
    g_notifications.push_back(notification);
    while (g_notifications.size() > 6)
        g_notifications.pop_front();
}

void NotificationManager::Info(const std::string& title, const std::string& message, float durationSeconds) {
    Push(NotificationType::Info, title, message, durationSeconds);
}

void NotificationManager::Success(const std::string& title, const std::string& message, float durationSeconds) {
    Push(NotificationType::Success, title, message, durationSeconds);
}

void NotificationManager::Warning(const std::string& title, const std::string& message, float durationSeconds) {
    Push(NotificationType::Warning, title, message, durationSeconds);
}

void NotificationManager::Error(const std::string& title, const std::string& message, float durationSeconds) {
    Push(NotificationType::Error, title, message, durationSeconds);
}

void NotificationManager::Clear() {
    std::lock_guard<std::mutex> lock(g_notificationsMutex);
    g_notifications.clear();
}

void NotificationManager::Render() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f)
        return;

    const double now = NowSeconds();
    std::vector<Notification> active;
    {
        std::lock_guard<std::mutex> lock(g_notificationsMutex);
        g_notifications.erase(std::remove_if(g_notifications.begin(), g_notifications.end(),
            [now](const Notification& n) {
                return now - n.created > (double)n.duration + 0.35;
            }), g_notifications.end());
        active.assign(g_notifications.begin(), g_notifications.end());
    }

    if (active.empty())
        return;

    Menu& menu = GetMeshMenu();
    ImFont* titleFont = menu.generalTable ? menu.generalTable : ImGui::GetFont();
    ImFont* bodyFont = menu.smallFont ? menu.smallFont : ImGui::GetFont();
    ImDrawList* dl = ImGui::GetForegroundDrawList();

    float width = (std::min)(322.0f, (std::max)(220.0f, io.DisplaySize.x - 24.0f));
    float height = 74.0f;
    float margin = 18.0f;
    float gap = 9.0f;
    float y = io.DisplaySize.y - margin - height;

    int drawn = 0;
    for (int i = (int)active.size() - 1; i >= 0 && drawn < 5; --i, ++drawn) {
        const Notification& n = active[i];
        float age = (float)(now - n.created);
        float fadeIn = EaseOutCubic(age / 0.20f);
        float fadeOut = 1.0f;
        if (age > n.duration)
            fadeOut = 1.0f - EaseOutCubic((age - n.duration) / 0.35f);
        float alpha = (std::max)(0.0f, (std::min)(1.0f, fadeIn * fadeOut));
        if (alpha <= 0.01f) {
            y -= height + gap;
            continue;
        }

        float slide = (1.0f - fadeIn) * 34.0f + (1.0f - fadeOut) * 18.0f;
        float x = io.DisplaySize.x - margin - width + slide;
        ImVec2 min(x, y);
        ImVec2 max(x + width, y + height);
        int a = (int)(alpha * 255.0f);

        ImU32 accent, iconBg;
        const char* icon = "";
        TypeColors(n.type, accent, iconBg, icon);

        dl->AddRectFilled(ImVec2(min.x + 3.0f, min.y + 5.0f), ImVec2(max.x + 3.0f, max.y + 5.0f),
            Col(0, 0, 0, (int)(72.0f * alpha)), 7.0f);
        dl->AddRectFilled(min, max, Col(12, 15, 16, (int)(235.0f * alpha)), 7.0f);
        dl->AddRect(min, max, Col(155, 231, 183, (int)(42.0f * alpha)), 7.0f, 0, 1.0f);
        dl->AddRectFilled(ImVec2(min.x, min.y + 9.0f), ImVec2(min.x + 3.0f, max.y - 9.0f),
            (accent & IM_COL32(255, 255, 255, a)), 2.0f);

        ImVec2 iconCenter(min.x + 26.0f, min.y + 26.0f);
        dl->AddCircleFilled(iconCenter, 12.0f, (iconBg & IM_COL32(255, 255, 255, a)), 28);
        ImVec2 iconSize = titleFont->CalcTextSizeA(14.0f, FLT_MAX, 0.0f, icon);
        dl->AddText(titleFont, 14.0f, ImVec2(iconCenter.x - iconSize.x * 0.5f, iconCenter.y - iconSize.y * 0.5f - 1.0f),
            (accent & IM_COL32(255, 255, 255, a)), icon);

        float textX = min.x + 49.0f;
        float textW = width - 66.0f;
        std::string title = FitText(titleFont, 14.0f, n.title, textW);
        std::string message = FitText(bodyFont, 12.0f, n.message, textW);
        dl->AddText(titleFont, 14.0f, ImVec2(textX, min.y + 15.0f),
            Col(238, 249, 244, (int)(245.0f * alpha)), title.c_str());
        if (!message.empty()) {
            dl->AddText(bodyFont, 12.0f, ImVec2(textX, min.y + 38.0f),
                Col(147, 160, 156, (int)(225.0f * alpha)), message.c_str());
        }

        float progress = (std::max)(0.0f, (std::min)(1.0f, age / n.duration));
        float progressW = (width - 22.0f) * (1.0f - progress);
        dl->AddRectFilled(ImVec2(min.x + 11.0f, max.y - 5.0f),
            ImVec2(min.x + 11.0f + progressW, max.y - 3.0f),
            (accent & IM_COL32(255, 255, 255, (int)(170.0f * alpha))), 2.0f);

        y -= height + gap;
    }
}
