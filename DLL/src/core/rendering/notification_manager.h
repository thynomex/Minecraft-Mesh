#pragma once

#include <string>

enum class NotificationType {
    Info,
    Success,
    Warning,
    Error
};

class NotificationManager {
public:
    static void Push(NotificationType type, const std::string& title, const std::string& message, float durationSeconds = 3.2f);
    static void Info(const std::string& title, const std::string& message, float durationSeconds = 3.2f);
    static void Success(const std::string& title, const std::string& message, float durationSeconds = 3.2f);
    static void Warning(const std::string& title, const std::string& message, float durationSeconds = 3.6f);
    static void Error(const std::string& title, const std::string& message, float durationSeconds = 4.0f);

    static void Render();
    static void Clear();
};
