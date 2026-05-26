#pragma once

#include <string>

class SilentAttackManager {
public:
    static void SetTarget(int entityId, const std::string& name, double hitX, double hitY, double hitZ);
    static void ClearTarget();
    static bool HasTarget();
    static bool HasPendingClick();
    static bool RequestClick();
    static void Pump();
    static bool TryClick();
};
