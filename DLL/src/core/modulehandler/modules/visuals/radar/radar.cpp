#include "radar.h"
#include "../../../../java/java.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../rendering/menu/menu.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>

static float RadarClamp(float value, float minValue, float maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

static float RadarDegToRad(float deg) {
    return deg * 3.14159265358979323846f / 180.0f;
}

void Radar::OnRender() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f)
        return;

    m_size = RadarClamp(m_size, 86.0f, 360.0f);
    m_x = RadarClamp(m_x, 0.0f, io.DisplaySize.x - m_size);
    m_y = RadarClamp(m_y, 0.0f, io.DisplaySize.y - m_size);

    if (GetMeshMenu().IsVisible()) {
        ImVec2 mouse = io.MousePos;
        bool inside = mouse.x >= m_x && mouse.x <= m_x + m_size &&
                      mouse.y >= m_y && mouse.y <= m_y + m_size;
        bool resizeZone = mouse.x >= m_x + m_size - 48.0f && mouse.x <= m_x + m_size &&
                          mouse.y >= m_y + m_size - 48.0f && mouse.y <= m_y + m_size;
        bool resizeEdge = inside && (mouse.x >= m_x + m_size - 12.0f || mouse.y >= m_y + m_size - 12.0f);

        if (inside && io.MouseWheel != 0.0f) {
            m_size = RadarClamp(m_size + io.MouseWheel * 14.0f, 86.0f, 360.0f);
        }

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && inside) {
            m_resizing = resizeZone || resizeEdge;
            m_dragging = !m_resizing;
            m_dragOffsetX = mouse.x - m_x;
            m_dragOffsetY = mouse.y - m_y;
            m_resizeStartMouseX = mouse.x;
            m_resizeStartMouseY = mouse.y;
            m_resizeStartSize = m_size;
        }

        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            m_dragging = false;
            m_resizing = false;
        }

        if (m_resizing) {
            float dx = mouse.x - m_resizeStartMouseX;
            float dy = mouse.y - m_resizeStartMouseY;
            float delta = dx > dy ? dx : dy;
            m_size = RadarClamp(m_resizeStartSize + delta, 86.0f, 360.0f);
        } else if (m_dragging) {
            m_x = mouse.x - m_dragOffsetX;
            m_y = mouse.y - m_dragOffsetY;
        }

        if (inside && (resizeZone || resizeEdge))
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);

        m_x = RadarClamp(m_x, 0.0f, io.DisplaySize.x - m_size);
        m_y = RadarClamp(m_y, 0.0f, io.DisplaySize.y - m_size);
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImVec2 min(m_x, m_y);
    ImVec2 max(m_x + m_size, m_y + m_size);
    ImVec2 center(m_x + m_size * 0.5f, m_y + m_size * 0.5f);

    draw->AddRectFilled(ImVec2(min.x + 2.0f, min.y + 3.0f), ImVec2(max.x + 2.0f, max.y + 3.0f),
        IM_COL32(0, 0, 0, 95), 6.0f);
    draw->AddRectFilled(min, max, IM_COL32(8, 11, 11, 168), 6.0f);
    draw->AddRect(min, max, IM_COL32(155, 231, 183, 140), 6.0f, 0, 1.2f);
    if (GetMeshMenu().IsVisible()) {
        ImVec2 gripMin(max.x - 25.0f, max.y - 25.0f);
        draw->AddRectFilled(gripMin, max, IM_COL32(155, 231, 183, 26), 6.0f, ImDrawFlags_RoundCornersBottomRight);
        draw->AddLine(ImVec2(max.x - 18.0f, max.y - 7.0f), ImVec2(max.x - 7.0f, max.y - 18.0f), IM_COL32(155, 231, 183, 170), 1.2f);
        draw->AddLine(ImVec2(max.x - 13.0f, max.y - 7.0f), ImVec2(max.x - 7.0f, max.y - 13.0f), IM_COL32(155, 231, 183, 130), 1.2f);
    }

    draw->AddLine(ImVec2(center.x, min.y + 8.0f), ImVec2(center.x, max.y - 8.0f),
        IM_COL32(235, 255, 244, 65), 1.0f);
    draw->AddLine(ImVec2(min.x + 8.0f, center.y), ImVec2(max.x - 8.0f, center.y),
        IM_COL32(235, 255, 244, 65), 1.0f);
    draw->AddCircle(center, m_size * 0.32f, IM_COL32(155, 231, 183, 34), 48, 1.0f);

    ImVec2 nose(center.x, center.y - 6.0f);
    draw->AddTriangleFilled(ImVec2(center.x, center.y - 8.0f), ImVec2(center.x - 4.5f, center.y + 5.0f),
        ImVec2(center.x + 4.5f, center.y + 5.0f), IM_COL32(155, 231, 183, 245));
    draw->AddCircleFilled(nose, 1.6f, IM_COL32(255, 255, 255, 245));

    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass)
        return;

    jobject world = Minecraft::GetTheWorld();
    jobject localPlayer = Minecraft::GetThePlayer();
    if (!world || !localPlayer) {
        if (world) env->DeleteLocalRef(world);
        if (localPlayer) env->DeleteLocalRef(localPlayer);
        return;
    }

    jobject entityList = World::GetLoadedEntityList(world);
    if (!entityList) {
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return;
    }

    jclass listClass = env->FindClass("java/util/List");
    jmethodID sizeMethod = listClass ? env->GetMethodID(listClass, "size", "()I") : nullptr;
    jmethodID getMethod = listClass ? env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;") : nullptr;
    if (!sizeMethod || !getMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (listClass) env->DeleteLocalRef(listClass);
        env->DeleteLocalRef(entityList);
        env->DeleteLocalRef(localPlayer);
        env->DeleteLocalRef(world);
        return;
    }

    double localX = Entity::GetPosX(localPlayer);
    double localZ = Entity::GetPosZ(localPlayer);
    float yaw = m_rotate ? Entity::GetRotationYaw(localPlayer) : 0.0f;
    float yawRad = RadarDegToRad(yaw);
    double rightX = std::cos(yawRad);
    double rightZ = std::sin(yawRad);
    double forwardX = -std::sin(yawRad);
    double forwardZ = std::cos(yawRad);
    float scale = (m_size * 0.42f) / (m_range > 1.0f ? m_range : 1.0f);

    jint count = env->CallIntMethod(entityList, sizeMethod);
    for (jint i = 0; i < count; ++i) {
        jobject entity = env->CallObjectMethod(entityList, getMethod, i);
        if (!entity)
            continue;

        if (env->IsSameObject(entity, localPlayer) ||
            !env->IsInstanceOf(entity, StrayCache::entityPlayerClass)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        double dx = Entity::GetPosX(entity) - localX;
        double dz = Entity::GetPosZ(entity) - localZ;
        double dist = std::sqrt(dx * dx + dz * dz);
        if (dist > (double)m_range) {
            double factor = (double)m_range / (dist > 0.001 ? dist : 1.0);
            dx *= factor;
            dz *= factor;
        }

        float radarX = (float)(-(dx * rightX + dz * rightZ) * scale);
        float radarY = (float)(-(dx * forwardX + dz * forwardZ) * scale);
        ImVec2 p(center.x + radarX, center.y + radarY);

        draw->AddCircleFilled(ImVec2(p.x + 1.0f, p.y + 1.0f), 3.8f, IM_COL32(0, 0, 0, 155), 16);
        draw->AddCircleFilled(p, 3.2f, IM_COL32(255, 85, 105, 245), 16);
        draw->AddCircle(p, 5.0f, IM_COL32(255, 85, 105, 80), 16, 1.0f);

        if (m_showNames) {
            char distText[24];
            snprintf(distText, sizeof(distText), "%.0fm", dist);
            draw->AddText(ImVec2(p.x + 6.0f, p.y - 7.0f), IM_COL32(235, 255, 244, 210), distText);
        }

        env->DeleteLocalRef(entity);
    }

    env->DeleteLocalRef(listClass);
    env->DeleteLocalRef(entityList);
    env->DeleteLocalRef(localPlayer);
    env->DeleteLocalRef(world);
}

void Radar::DrawSettings() {
    ImGui::SliderFloat("Size", &m_size, 86.0f, 360.0f, "%.0f px");
    ImGui::SliderFloat("Range", &m_range, 16.0f, 160.0f, "%.0f blocks");
    ImGui::Checkbox("Rotate with player", &m_rotate);
    ImGui::Checkbox("Show distance labels", &m_showNames);
}

nlohmann::json Radar::SaveSettings() const {
    return {
        {"x", m_x},
        {"y", m_y},
        {"size", m_size},
        {"range", m_range},
        {"rotate", m_rotate},
        {"showNames", m_showNames}
    };
}

void Radar::LoadSettings(const nlohmann::json& settings) {
    m_x = settings.value("x", m_x);
    m_y = settings.value("y", m_y);
    m_size = settings.value("size", m_size);
    m_range = settings.value("range", m_range);
    m_rotate = settings.value("rotate", m_rotate);
    m_showNames = settings.value("showNames", m_showNames);
}
