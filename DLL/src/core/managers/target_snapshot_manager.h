#pragma once

#include <jni.h>
#include <string>
#include <vector>

struct TargetQuery {
    float range = 4.5f;
    float fov = 90.0f;
    bool ignoreFriends = true;
    bool ignoreTeams = true;
    bool ignoreInvisible = true;
    int sortMode = 0; // 0 angle, 1 distance, 2 health
};

struct TargetCandidate {
    std::string name;
    std::string normalizedName;
    int entityId = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double eyeY = 0.0;
    double distanceSq = 0.0;
    float width = 0.6f;
    float height = 1.8f;
    float health = 20.0f;
    float maxHealth = 20.0f;
    float yawDelta = 0.0f;
    float pitchDelta = 0.0f;
    float angleScore = 0.0f;
    bool friendPlayer = false;
    bool teamPlayer = false;
    bool bot = false;
    bool invisible = false;
    bool dead = false;
};

class TargetSnapshotManager {
public:
    static void BuildForTick(const TargetQuery& query);
    static bool FindBest(const TargetQuery& query, TargetCandidate& out);
    static const std::vector<TargetCandidate>& Candidates();
    static jobject ResolveEntity(const TargetCandidate& candidate);
};
