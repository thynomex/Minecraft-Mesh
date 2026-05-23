#include "esp.h"
#include "../../../../sdk/strayCache.h"
#include "../../../../java/java.h"
#include "../../../../utilities/math/math.h"
#include "../../../../sdk/net/minecraft/entity/Entity.h"
#include "../../../../sdk/net/minecraft/entity/EntityLivingBase.h"
#include "../../../../sdk/net/minecraft/client/Minecraft.h"
#include "../../../../sdk/net/minecraft/world/World.h"
#include "../../../../utilities/logger.h"
#include "imgui.h"
#include <Windows.h>
#include <gl/GL.h>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cfloat>
#include <string>

static int g_espFrameCounter = 0;
static int g_espEntitiesFound = 0;
static int g_espEntitiesDrawn = 0;
static int g_espWorldFrameCounter = 0;

static ImU32 UICol(int r, int g, int b, int a = 255) {
    return IM_COL32(r, g, b, a);
}

static bool ToggleRow(const char* label, bool* value) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    float height = 32.0f;
    ImGui::InvisibleButton(label, ImVec2(width, height));
    bool clicked = ImGui::IsItemClicked();
    if (clicked) *value = !*value;

    bool hovered = ImGui::IsItemHovered();
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), UICol(20, 22, 25, hovered ? 235 : 190), 6.0f);

    ImVec2 sw(p.x + width - 44.0f, p.y + 7.0f);
    ImU32 bg = *value ? UICol(36, 98, 72) : UICol(34, 36, 41);
    dl->AddRectFilled(sw, ImVec2(sw.x + 34.0f, sw.y + 18.0f), bg, 9.0f);
    dl->AddRect(sw, ImVec2(sw.x + 34.0f, sw.y + 18.0f), *value ? UICol(155, 231, 183, 180) : UICol(90, 96, 105, 140), 9.0f);
    float knobX = sw.x + (*value ? 24.0f : 10.0f);
    dl->AddCircleFilled(ImVec2(knobX, sw.y + 9.0f), 6.0f, *value ? UICol(225, 255, 236) : UICol(128, 135, 144), 20);

    dl->AddText(ImVec2(p.x + 10.0f, p.y + 8.0f), *value ? UICol(238, 248, 242) : UICol(176, 184, 181), label);
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height + 6.0f));
    return clicked;
}

static void ColorSliderRow(const char* label, int* value, ImU32 color) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    dl->AddText(ImVec2(p.x, p.y + 2.0f), UICol(170, 178, 176), label);
    dl->AddCircleFilled(ImVec2(p.x + width - 12.0f, p.y + 8.0f), 5.0f, color, 20);
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 20.0f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, color);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, color);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::SliderInt((std::string("##") + label).c_str(), value, 0, 255);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::Spacing();
}

struct ProjectedBounds {
    ImVec2 min;
    ImVec2 max;
    ImVec2 corners[8];
};

struct WorldPoint {
    double x;
    double y;
    double z;
};

static float ClampFloat(float value, float minValue, float maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

static float MaxFloat(float a, float b) {
    return a > b ? a : b;
}

static ImU32 HealthColor(float ratio) {
    ratio = ClampFloat(ratio, 0.0f, 1.0f);
    int r = (int)(235.0f * (1.0f - ratio) + 80.0f * ratio);
    int g = (int)(72.0f * (1.0f - ratio) + 230.0f * ratio);
    return IM_COL32(r, g, 95, 235);
}

static void HealthColorBytes(float ratio, GLubyte& r, GLubyte& g, GLubyte& b) {
    ratio = ClampFloat(ratio, 0.0f, 1.0f);
    r = (GLubyte)(235.0f * (1.0f - ratio) + 80.0f * ratio);
    g = (GLubyte)(72.0f * (1.0f - ratio) + 230.0f * ratio);
    b = 95;
}

static double Interpolate(double last, double current, float partial) {
    if (std::fabs(last) < 0.00001 && std::fabs(current) > 0.00001)
        return current;
    return last + (current - last) * (double)partial;
}

static float InterpolateAngle(float last, float current, float partial) {
    float delta = current - last;
    while (delta < -180.0f) delta += 360.0f;
    while (delta >= 180.0f) delta -= 360.0f;
    return last + delta * partial;
}

static float WrapAngle(float angle) {
    while (angle < -180.0f) angle += 360.0f;
    while (angle >= 180.0f) angle -= 360.0f;
    return angle;
}

static void WorldLine(double ax, double ay, double az, double bx, double by, double bz) {
    glVertex3d(ax, ay, az);
    glVertex3d(bx, by, bz);
}

static void DrawWorldBoxLines(double x, double y, double z, float width, float height,
                              GLubyte r, GLubyte g, GLubyte b, GLubyte a, bool cornerMode) {
    double half = MaxFloat(width * 0.52f, 0.34f);
    double minX = x - half;
    double maxX = x + half;
    double minY = y + 0.02;
    double maxY = y + height + 0.08;
    double minZ = z - half;
    double maxZ = z + half;
    double lenX = (maxX - minX) * 0.34;
    double lenY = (maxY - minY) * 0.18;
    double lenZ = (maxZ - minZ) * 0.34;

    glColor4ub(r, g, b, a);
    glBegin(GL_LINES);
    if (cornerMode) {
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                for (int iz = 0; iz < 2; ++iz) {
                    double cx = ix ? maxX : minX;
                    double cy = iy ? maxY : minY;
                    double cz = iz ? maxZ : minZ;
                    double dx = ix ? -lenX : lenX;
                    double dy = iy ? -lenY : lenY;
                    double dz = iz ? -lenZ : lenZ;
                    WorldLine(cx, cy, cz, cx + dx, cy, cz);
                    WorldLine(cx, cy, cz, cx, cy + dy, cz);
                    WorldLine(cx, cy, cz, cx, cy, cz + dz);
                }
            }
        }
    } else {
        WorldLine(minX, minY, minZ, maxX, minY, minZ);
        WorldLine(maxX, minY, minZ, maxX, minY, maxZ);
        WorldLine(maxX, minY, maxZ, minX, minY, maxZ);
        WorldLine(minX, minY, maxZ, minX, minY, minZ);
        WorldLine(minX, maxY, minZ, maxX, maxY, minZ);
        WorldLine(maxX, maxY, minZ, maxX, maxY, maxZ);
        WorldLine(maxX, maxY, maxZ, minX, maxY, maxZ);
        WorldLine(minX, maxY, maxZ, minX, maxY, minZ);
        WorldLine(minX, minY, minZ, minX, maxY, minZ);
        WorldLine(maxX, minY, minZ, maxX, maxY, minZ);
        WorldLine(maxX, minY, maxZ, maxX, maxY, maxZ);
        WorldLine(minX, minY, maxZ, minX, maxY, maxZ);
    }
    glEnd();
}

static void DrawWorldHealth(double x, double y, double z, float width, float height,
                            float health, float maxHealth) {
    if (maxHealth <= 0.0f) maxHealth = 20.0f;
    float ratio = ClampFloat(health / maxHealth, 0.0f, 1.0f);
    double side = MaxFloat(width * 0.72f, 0.46f);
    double barX = x - side;
    double minY = y + 0.04;
    double maxY = y + height + 0.04;
    double fillY = minY + (maxY - minY) * ratio;

    glLineWidth(4.5f);
    glColor4ub(0, 0, 0, 190);
    glBegin(GL_LINES);
    WorldLine(barX, minY, z, barX, maxY, z);
    glEnd();

    GLubyte r, g, b;
    HealthColorBytes(ratio, r, g, b);
    glLineWidth(2.4f);
    glColor4ub(r, g, b, 235);
    glBegin(GL_LINES);
    WorldLine(barX, minY, z, barX, fillY, z);
    glEnd();
}

static void DrawWorldSkeletonLines(double x, double y, double z, float width, float height,
                                   float bodyYaw, float headYaw, float pitch,
                                   float limbSwing, float limbAmount, float swingProgress,
                                   bool sneaking, GLubyte r, GLubyte g, GLubyte b,
                                   float thickness) {
    (void)headYaw;
    (void)pitch;
    float bodyRad = bodyYaw * MESH_PI / 180.0f;
    // Match Minecraft's player render transform: rotate model by (180 - bodyYaw).
    // Local model +X is the shoulder axis; local +Z is forward/back limb swing.
    double sideX = -std::cos(bodyRad);
    double sideZ = -std::sin(bodyRad);
    double forwardX = std::sin(bodyRad);
    double forwardZ = -std::cos(bodyRad);

    limbAmount = ClampFloat(limbAmount, 0.0f, 1.0f);
    swingProgress = ClampFloat(swingProgress, 0.0f, 1.0f);

    float phase = limbSwing * 0.6662f;
    float rightLegX = std::cos(phase) * 1.4f * limbAmount;
    float leftLegX = std::cos(phase + MESH_PI) * 1.4f * limbAmount;
    float rightArmX = std::cos(phase + MESH_PI) * limbAmount;
    float leftArmX = std::cos(phase) * limbAmount;

    if (swingProgress > 0.0f) {
        float swing = std::sin(std::sqrt(swingProgress) * MESH_PI);
        rightArmX -= swing * 1.15f;
    }

    float crouch = sneaking ? 0.16f : 0.0f;
    double footY = y + 0.06;
    double hipY = y + height * (0.49f - crouch * 0.72f);
    double chestY = y + height * (0.70f - crouch * 0.55f);
    double neckY = y + height * (0.84f - crouch * 0.40f);
    double headY = y + height * (0.94f - crouch * 0.34f);

    double shoulder = MaxFloat(width * 0.55f, 0.30f);
    double hip = MaxFloat(width * 0.28f, 0.17f);
    double upperArm = height * 0.19;
    double lowerArm = height * 0.19;
    double upperLeg = height * 0.24;
    double lowerLeg = height * 0.24;

    auto joint = [&](double side, double yy, double fwd = 0.0) -> WorldPoint {
        return WorldPoint{ x + sideX * side + forwardX * fwd, yy, z + sideZ * side + forwardZ * fwd };
    };
    auto extend = [&](WorldPoint root, double side, float angle, double len) -> WorldPoint {
        double fwd = std::sin(angle) * len * 0.72;
        double down = std::cos(angle) * len;
        return WorldPoint{ root.x + sideX * side + forwardX * fwd, root.y - down, root.z + sideZ * side + forwardZ * fwd };
    };

    auto neck = joint(0.0, neckY);
    auto chest = joint(0.0, chestY, sneaking ? 0.08 : 0.0);
    auto pelvis = joint(0.0, hipY, sneaking ? 0.14 : 0.0);
    auto head = WorldPoint{ neck.x, headY, neck.z };
    auto lShoulder = joint(-shoulder, chestY);
    auto rShoulder = joint(shoulder, chestY);
    auto lElbow = extend(lShoulder, 0.02, leftArmX, upperArm);
    auto rElbow = extend(rShoulder, -0.02, rightArmX, upperArm);
    auto lHand = extend(lElbow, 0.00, leftArmX * 0.75f, lowerArm);
    auto rHand = extend(rElbow, 0.00, rightArmX * 0.75f, lowerArm);
    auto lHip = joint(-hip, hipY);
    auto rHip = joint(hip, hipY);
    auto lKnee = extend(lHip, 0.00, leftLegX, upperLeg);
    auto rKnee = extend(rHip, 0.00, rightLegX, upperLeg);
    auto lFoot = extend(lKnee, 0.00, leftLegX * 0.45f, lowerLeg);
    auto rFoot = extend(rKnee, 0.00, rightLegX * 0.45f, lowerLeg);
    if (lFoot.y < footY) lFoot.y = footY;
    if (rFoot.y < footY) rFoot.y = footY;

    thickness = ClampFloat(thickness, 0.6f, 5.0f);
    glLineWidth(thickness + 1.7f);
    glColor4ub(0, 0, 0, 175);
    glBegin(GL_LINES);
    WorldLine(head.x, head.y, head.z, neck.x, neck.y, neck.z);
    WorldLine(neck.x, neck.y, neck.z, chest.x, chest.y, chest.z);
    WorldLine(chest.x, chest.y, chest.z, pelvis.x, pelvis.y, pelvis.z);
    WorldLine(lShoulder.x, lShoulder.y, lShoulder.z, rShoulder.x, rShoulder.y, rShoulder.z);
    WorldLine(lShoulder.x, lShoulder.y, lShoulder.z, lElbow.x, lElbow.y, lElbow.z);
    WorldLine(lElbow.x, lElbow.y, lElbow.z, lHand.x, lHand.y, lHand.z);
    WorldLine(rShoulder.x, rShoulder.y, rShoulder.z, rElbow.x, rElbow.y, rElbow.z);
    WorldLine(rElbow.x, rElbow.y, rElbow.z, rHand.x, rHand.y, rHand.z);
    WorldLine(lHip.x, lHip.y, lHip.z, rHip.x, rHip.y, rHip.z);
    WorldLine(lHip.x, lHip.y, lHip.z, lKnee.x, lKnee.y, lKnee.z);
    WorldLine(lKnee.x, lKnee.y, lKnee.z, lFoot.x, lFoot.y, lFoot.z);
    WorldLine(rHip.x, rHip.y, rHip.z, rKnee.x, rKnee.y, rKnee.z);
    WorldLine(rKnee.x, rKnee.y, rKnee.z, rFoot.x, rFoot.y, rFoot.z);
    glEnd();

    glLineWidth(thickness);
    glColor4ub(r, g, b, 230);
    glBegin(GL_LINES);
    WorldLine(head.x, head.y, head.z, neck.x, neck.y, neck.z);
    WorldLine(neck.x, neck.y, neck.z, chest.x, chest.y, chest.z);
    WorldLine(chest.x, chest.y, chest.z, pelvis.x, pelvis.y, pelvis.z);
    WorldLine(lShoulder.x, lShoulder.y, lShoulder.z, rShoulder.x, rShoulder.y, rShoulder.z);
    WorldLine(lShoulder.x, lShoulder.y, lShoulder.z, lElbow.x, lElbow.y, lElbow.z);
    WorldLine(lElbow.x, lElbow.y, lElbow.z, lHand.x, lHand.y, lHand.z);
    WorldLine(rShoulder.x, rShoulder.y, rShoulder.z, rElbow.x, rElbow.y, rElbow.z);
    WorldLine(rElbow.x, rElbow.y, rElbow.z, rHand.x, rHand.y, rHand.z);
    WorldLine(lHip.x, lHip.y, lHip.z, rHip.x, rHip.y, rHip.z);
    WorldLine(lHip.x, lHip.y, lHip.z, lKnee.x, lKnee.y, lKnee.z);
    WorldLine(lKnee.x, lKnee.y, lKnee.z, lFoot.x, lFoot.y, lFoot.z);
    WorldLine(rHip.x, rHip.y, rHip.z, rKnee.x, rKnee.y, rKnee.z);
    WorldLine(rKnee.x, rKnee.y, rKnee.z, rFoot.x, rFoot.y, rFoot.z);
    glEnd();
}

static bool ProjectEntityBounds(double x, double y, double z, float width, float height, ProjectedBounds& out) {
    float half = MaxFloat(width * 0.58f, 0.34f);
    double minX = x - half;
    double maxX = x + half;
    double minY = y + 0.02;
    double maxY = y + height + 0.18;
    double minZ = z - half;
    double maxZ = z + half;

    double points[8][3] = {
        { minX, minY, minZ }, { maxX, minY, minZ }, { maxX, minY, maxZ }, { minX, minY, maxZ },
        { minX, maxY, minZ }, { maxX, maxY, minZ }, { maxX, maxY, maxZ }, { minX, maxY, maxZ }
    };

    float minSX = FLT_MAX, minSY = FLT_MAX;
    float maxSX = -FLT_MAX, maxSY = -FLT_MAX;
    for (int i = 0; i < 8; ++i) {
        float sx, sy;
        if (!Math::WorldToScreen(points[i][0], points[i][1], points[i][2], sx, sy))
            return false;
        out.corners[i] = ImVec2(sx, sy);
        minSX = sx < minSX ? sx : minSX;
        minSY = sy < minSY ? sy : minSY;
        maxSX = sx > maxSX ? sx : maxSX;
        maxSY = sy > maxSY ? sy : maxSY;
    }

    if (!std::isfinite(minSX) || !std::isfinite(minSY) || !std::isfinite(maxSX) || !std::isfinite(maxSY))
        return false;
    if ((maxSY - minSY) < 8.0f || (maxSY - minSY) > 1000.0f)
        return false;

    out.min = ImVec2(minSX, minSY);
    out.max = ImVec2(maxSX, maxSY);
    return true;
}

static bool ProjectPoint(double x, double y, double z, ImVec2& out) {
    float sx, sy;
    if (!Math::WorldToScreen(x, y, z, sx, sy))
        return false;
    out = ImVec2(sx, sy);
    return true;
}

void ESP::OnWorldRender() {
    if (!m_show3DBoxes && !m_showSkeleton)
        return;

    double model[16], projection[16];
    double originX, originY, originZ;
    if (!Math::GetWorldRenderMatrices(model, projection) ||
        !Math::GetRenderOrigin(originX, originY, originZ)) {
        if (g_espWorldFrameCounter++ % 120 == 0)
            Logger::Warn("ESP world render: missing world matrices/render origin");
        return;
    }

    JNIEnv* env = Java::GetEnv();
    if (!env || !StrayCache::entityPlayerClass)
        return;

    jobject world = Minecraft::GetTheWorld();
    if (!world)
        return;

    jobject entityList = World::GetLoadedEntityList(world);
    if (!entityList) {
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
        env->DeleteLocalRef(world);
        return;
    }

    jobject localPlayer = Minecraft::GetThePlayer();
    jint size = env->CallIntMethod(entityList, sizeMethod);
    float partial = Minecraft::GetTimer();

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadMatrixd(projection);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadMatrixd(model);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    GLubyte r = (GLubyte)ClampFloat((float)m_colorR, 0.0f, 255.0f);
    GLubyte g = (GLubyte)ClampFloat((float)m_colorG, 0.0f, 255.0f);
    GLubyte b = (GLubyte)ClampFloat((float)m_colorB, 0.0f, 255.0f);

    for (jint i = 0; i < size; ++i) {
        jobject entity = env->CallObjectMethod(entityList, getMethod, i);
        if (!entity)
            continue;

        if (localPlayer && env->IsSameObject(entity, localPlayer)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        if (!env->IsInstanceOf(entity, StrayCache::entityPlayerClass)) {
            env->DeleteLocalRef(entity);
            continue;
        }

        double posX = Entity::GetPosX(entity);
        double posY = Entity::GetPosY(entity);
        double posZ = Entity::GetPosZ(entity);
        if (localPlayer && m_maxDistance > 0.0f) {
            double dist = Entity::GetDistanceTo(localPlayer, posX, posY, posZ);
            if (dist > (double)m_maxDistance) {
                env->DeleteLocalRef(entity);
                continue;
            }
        }

        double renderX = Interpolate(Entity::GetLastTickPosX(entity), posX, partial) - originX;
        double renderY = Interpolate(Entity::GetLastTickPosY(entity), posY, partial) - originY;
        double renderZ = Interpolate(Entity::GetLastTickPosZ(entity), posZ, partial) - originZ;

        float width = Entity::GetWidth(entity);
        float height = Entity::GetHeight(entity);
        if (width <= 0.01f) width = 0.6f;
        if (height <= 0.01f) height = 1.8f;

        if (m_show3DBoxes) {
            glLineWidth(m_boxThickness + 3.2f);
            DrawWorldBoxLines(renderX, renderY, renderZ, width, height, r, g, b, 45, m_cornerMode);
            glLineWidth(m_boxThickness);
            DrawWorldBoxLines(renderX, renderY, renderZ, width, height, r, g, b, 215, m_cornerMode);
        }

        if (m_showSkeleton) {
            float bodyYawNow = EntityLivingBase::GetRenderYawOffset(entity);
            if (std::fabs(bodyYawNow) < 0.001f)
                bodyYawNow = Entity::GetRotationYaw(entity);
            float bodyYaw = InterpolateAngle(
                EntityLivingBase::GetPrevRenderYawOffset(entity),
                bodyYawNow,
                partial);

            float headYawNow = EntityLivingBase::GetRotationYawHead(entity);
            if (std::fabs(headYawNow) < 0.001f)
                headYawNow = bodyYaw;
            float headYaw = InterpolateAngle(
                EntityLivingBase::GetPrevRotationYawHead(entity),
                headYawNow,
                partial);

            float limbAmount = (float)Interpolate(
                EntityLivingBase::GetPrevLimbSwingAmount(entity),
                EntityLivingBase::GetLimbSwingAmount(entity),
                partial);

            DrawWorldSkeletonLines(renderX, renderY, renderZ, width, height,
                bodyYaw,
                headYaw,
                Entity::GetRotationPitch(entity),
                EntityLivingBase::GetLimbSwing(entity),
                limbAmount,
                EntityLivingBase::GetSwingProgress(entity, partial),
                Entity::IsSneaking(entity),
                r, g, b,
                m_skeletonThickness);
        }

        env->DeleteLocalRef(entity);
    }

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();

    if (localPlayer) env->DeleteLocalRef(localPlayer);
    env->DeleteLocalRef(listClass);
    env->DeleteLocalRef(entityList);
    env->DeleteLocalRef(world);

    if (g_espWorldFrameCounter++ % 180 == 0) {
        char buf[128];
        snprintf(buf, sizeof(buf), "ESP world render: native OpenGL pass active, entities=%d", (int)size);
        Logger::Info(buf);
    }
}

static void DrawLineOutlined(ImDrawList* draw, const ImVec2& a, const ImVec2& b, ImU32 color, float thickness) {
    draw->AddLine(a, b, IM_COL32(0, 0, 0, 185), thickness + 1.4f);
    draw->AddLine(a, b, color, thickness);
}

static void DrawProjected3DBox(const ProjectedBounds& bounds, int colorR, int colorG, int colorB, float thickness) {
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 color = IM_COL32(colorR, colorG, colorB, 210);
    ImU32 glow = IM_COL32(colorR, colorG, colorB, 38);
    int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };

    for (int i = 0; i < 12; ++i)
        draw->AddLine(bounds.corners[edges[i][0]], bounds.corners[edges[i][1]], glow, thickness + 3.2f);
    for (int i = 0; i < 12; ++i)
        DrawLineOutlined(draw, bounds.corners[edges[i][0]], bounds.corners[edges[i][1]], color, thickness);
}

static void DrawProjected2DBox(const ProjectedBounds& bounds, ImU32 color, float thickness, bool cornerMode) {
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!cornerMode) {
        draw->AddRect(bounds.min, bounds.max, IM_COL32(0, 0, 0, 205), 0.0f, 0, thickness + 1.2f);
        draw->AddRect(bounds.min, bounds.max, color, 0.0f, 0, thickness);
        return;
    }

    float w = bounds.max.x - bounds.min.x;
    float h = bounds.max.y - bounds.min.y;
    if (w < 8.0f || h < 12.0f) return;

    float rawCorner = (w * 0.28f < h * 0.18f) ? (w * 0.28f) : (h * 0.18f);
    float corner = ClampFloat(rawCorner, 7.0f, 24.0f);
    ImU32 outline = IM_COL32(0, 0, 0, 210);
    float outT = thickness + 1.25f;
    float t = thickness;

    ImVec2 tl = bounds.min;
    ImVec2 tr(bounds.max.x, bounds.min.y);
    ImVec2 bl(bounds.min.x, bounds.max.y);
    ImVec2 br = bounds.max;

    auto cornerLine = [&](const ImVec2& a, const ImVec2& b) {
        draw->AddLine(a, b, outline, outT);
        draw->AddLine(a, b, color, t);
    };

    cornerLine(tl, ImVec2(tl.x + corner, tl.y));
    cornerLine(tl, ImVec2(tl.x, tl.y + corner));
    cornerLine(tr, ImVec2(tr.x - corner, tr.y));
    cornerLine(tr, ImVec2(tr.x, tr.y + corner));
    cornerLine(bl, ImVec2(bl.x + corner, bl.y));
    cornerLine(bl, ImVec2(bl.x, bl.y - corner));
    cornerLine(br, ImVec2(br.x - corner, br.y));
    cornerLine(br, ImVec2(br.x, br.y - corner));
}

static void DrawProjectedHealthBar(const ProjectedBounds& bounds, float health, float maxHealth, bool dotted) {
    if (maxHealth <= 0.0f) maxHealth = 20.0f;
    float ratio = ClampFloat(health / maxHealth, 0.0f, 1.0f);
    float projectedH = bounds.max.y - bounds.min.y;
    float inset = ClampFloat(projectedH * 0.055f, 2.0f, 7.0f);
    float top = bounds.min.y + inset;
    float bottom = bounds.max.y - inset;
    float barH = bottom - top;
    if (barH < 8.0f) return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    float xBar = bounds.min.x - 7.0f;
    ImVec2 bgMin(xBar, top);
    ImVec2 bgMax(xBar + 3.0f, bottom);

    draw->AddRectFilled(ImVec2(bgMin.x - 1.0f, bgMin.y - 1.0f), ImVec2(bgMax.x + 1.0f, bgMax.y + 1.0f), IM_COL32(0, 0, 0, 190), 2.0f);
    if (!dotted) {
        ImVec2 fillMin(xBar, bottom - barH * ratio);
        ImVec2 fillMax(xBar + 3.0f, bottom);
        draw->AddRectFilled(bgMin, bgMax, IM_COL32(25, 28, 30, 230), 2.0f);
        draw->AddRectFilled(fillMin, fillMax, HealthColor(ratio), 2.0f);
        return;
    }

    int segments = 10;
    float gap = 1.25f;
    float segmentH = (barH - gap * (segments - 1)) / (float)segments;
    if (segmentH < 2.0f) {
        segments = 6;
        gap = 1.0f;
        segmentH = (barH - gap * (segments - 1)) / (float)segments;
    }

    float filledPixels = barH * ratio;
    ImU32 fillColor = HealthColor(ratio);
    for (int i = 0; i < segments; ++i) {
        float segBottom = bottom - (float)i * (segmentH + gap);
        float segTop = segBottom - segmentH;
        draw->AddRectFilled(ImVec2(xBar, segTop), ImVec2(xBar + 3.0f, segBottom), IM_COL32(25, 28, 30, 230), 1.4f);

        float visibleBottom = bottom - (float)i * (segmentH + gap);
        float fillTopLimit = bottom - filledPixels;
        if (fillTopLimit < visibleBottom) {
            float visibleTop = fillTopLimit > segTop ? fillTopLimit : segTop;
            draw->AddRectFilled(ImVec2(xBar, visibleTop), ImVec2(xBar + 3.0f, segBottom), fillColor, 1.4f);
        }
    }
}

static void DrawProjectedSkeleton(const ProjectedBounds& bounds, int colorR, int colorG, int colorB, float thickness) {
    float w = bounds.max.x - bounds.min.x;
    float h = bounds.max.y - bounds.min.y;
    if (w < 8.0f || h < 28.0f) return;

    float cx = (bounds.min.x + bounds.max.x) * 0.5f;
    float top = bounds.min.y;
    float bottom = bounds.max.y;
    float t = MaxFloat(1.0f, thickness * 0.72f);
    float shoulder = ClampFloat(w * 0.22f, 5.0f, 14.0f);
    float hip = ClampFloat(w * 0.13f, 3.0f, 9.0f);
    float hand = ClampFloat(w * 0.25f, 6.0f, 16.0f);
    float foot = ClampFloat(w * 0.14f, 4.0f, 10.0f);

    ImVec2 head(cx, top + h * 0.08f);
    ImVec2 neck(cx, top + h * 0.20f);
    ImVec2 chest(cx, top + h * 0.36f);
    ImVec2 pelvis(cx, top + h * 0.55f);
    ImVec2 lShoulder(cx - shoulder, top + h * 0.25f);
    ImVec2 rShoulder(cx + shoulder, top + h * 0.25f);
    ImVec2 lElbow(cx - hand * 0.86f, top + h * 0.40f);
    ImVec2 rElbow(cx + hand * 0.86f, top + h * 0.40f);
    ImVec2 lHand(cx - hand, top + h * 0.55f);
    ImVec2 rHand(cx + hand, top + h * 0.55f);
    ImVec2 lHip(cx - hip, top + h * 0.58f);
    ImVec2 rHip(cx + hip, top + h * 0.58f);
    ImVec2 lKnee(cx - foot * 0.75f, top + h * 0.76f);
    ImVec2 rKnee(cx + foot * 0.75f, top + h * 0.76f);
    ImVec2 lFoot(cx - foot, bottom - 1.0f);
    ImVec2 rFoot(cx + foot, bottom - 1.0f);

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 core = IM_COL32(236, 255, 245, 220);
    ImU32 accent = IM_COL32(colorR, colorG, colorB, 215);

    DrawLineOutlined(draw, head, neck, accent, t);
    DrawLineOutlined(draw, neck, chest, core, t);
    DrawLineOutlined(draw, chest, pelvis, core, t);
    DrawLineOutlined(draw, lShoulder, rShoulder, accent, t);
    DrawLineOutlined(draw, lShoulder, lElbow, core, t);
    DrawLineOutlined(draw, lElbow, lHand, core, t);
    DrawLineOutlined(draw, rShoulder, rElbow, core, t);
    DrawLineOutlined(draw, rElbow, rHand, core, t);
    DrawLineOutlined(draw, lHip, rHip, accent, t);
    DrawLineOutlined(draw, lHip, lKnee, core, t);
    DrawLineOutlined(draw, lKnee, lFoot, core, t);
    DrawLineOutlined(draw, rHip, rKnee, core, t);
    DrawLineOutlined(draw, rKnee, rFoot, core, t);
}

void ESP::OnRender() {
    JNIEnv* env = Java::GetEnv();
    if (!env) {
        if (g_espFrameCounter++ % 60 == 0)
            Logger::Error("ESP: JNIEnv is null");
        return;
    }
    
    if (!StrayCache::worldClass) {
        if (g_espFrameCounter++ % 60 == 0)
            Logger::Error("ESP: worldClass is null");
        return;
    }
    
    // Get world and entity list
    jobject world = Minecraft::GetTheWorld();
    if (!world) {
        if (g_espFrameCounter++ % 60 == 0)
            Logger::Warn("ESP: World is null (not in game?)");
        return;
    }
    
    jobject entityList = World::GetLoadedEntityList(world);
    if (!entityList) {
        if (g_espFrameCounter++ % 60 == 0)
            Logger::Error("ESP: Entity list is null (method/field mapping failed)");
        env->DeleteLocalRef(world);
        return;
    }
    
    // Get list size and iterate
    jclass listClass = env->FindClass("java/util/List");
    jmethodID sizeMethod = env->GetMethodID(listClass, "size", "()I");
    jmethodID getMethod = env->GetMethodID(listClass, "get", "(I)Ljava/lang/Object;");
    
    jint size = env->CallIntMethod(entityList, sizeMethod);
    g_espEntitiesFound = size;
    
    int playersFound = 0;
    g_espEntitiesDrawn = 0;
    jobject localPlayer = Minecraft::GetThePlayer();
    
    for (jint i = 0; i < size; i++) {
        jobject entity = env->CallObjectMethod(entityList, getMethod, i);
        if (!entity) continue;
        
        // Skip if it's the local player
        if (localPlayer && env->IsSameObject(entity, localPlayer)) {
            env->DeleteLocalRef(entity);
            continue;
        }
        
        // Check if entity is a player
        if (!StrayCache::entityPlayerClass) {
            if (g_espFrameCounter % 60 == 0)
                Logger::Error("ESP: entityPlayerClass is null");
            env->DeleteLocalRef(entity);
            continue;
        }
        
        if (!env->IsInstanceOf(entity, StrayCache::entityPlayerClass)) {
            env->DeleteLocalRef(entity);
            continue;
        }
        
        playersFound++;
        
        // Get entity position
        double posX = Entity::GetPosX(entity);
        double posY = Entity::GetPosY(entity);
        double posZ = Entity::GetPosZ(entity);
        if (localPlayer && m_maxDistance > 0.0f) {
            double dist = Entity::GetDistanceTo(localPlayer, posX, posY, posZ);
            if (dist > (double)m_maxDistance) {
                env->DeleteLocalRef(entity);
                continue;
            }
        }
        
        // Log first player found each second
        if (playersFound == 1 && g_espFrameCounter++ % 60 == 0) {
            char buf[128];
            snprintf(buf, sizeof(buf), "ESP: Player at %.1f, %.1f, %.1f", posX, posY, posZ);
            Logger::Info(buf);
        }
        
        // Get entity dimensions
        float width = Entity::GetWidth(entity);
        float height = Entity::GetHeight(entity);
        
        float health = EntityLivingBase::GetHealth(entity);
        float maxHealth = EntityLivingBase::GetMaxHealth(entity);
        ProjectedBounds bounds;
        bool hasBounds = ProjectEntityBounds(posX, posY, posZ, width, height, bounds);
        
        // Draw ESP based on settings
        // 3D boxes and skeleton render in the native world pass.
        // Health stays in screen space so it is always on the left of the box.
        if (hasBounds && m_showBoxes) {
            DrawProjected2DBox(bounds, IM_COL32(m_colorR, m_colorG, m_colorB, 180), m_boxThickness, m_cornerMode);
        }
        if (hasBounds && m_showHealth) {
            DrawProjectedHealthBar(bounds, health, maxHealth, m_dottedHealth);
        }
        g_espEntitiesDrawn++;
        
        env->DeleteLocalRef(entity);
    }
    
    // Log summary every 60 frames
    if (g_espFrameCounter % 60 == 0) {
        char buf[128];
        snprintf(buf, sizeof(buf), "ESP Summary: %d entities total, %d players drawn", g_espEntitiesFound, g_espEntitiesDrawn);
        Logger::Info(buf);
    }
    g_espFrameCounter++;
    
    if (localPlayer) env->DeleteLocalRef(localPlayer);
    env->DeleteLocalRef(entityList);
    env->DeleteLocalRef(listClass);
    env->DeleteLocalRef(world);
}

void ESP::DrawBoxESP(double x, double y, double z, float width, float height) {
    float feetX, feetY;
    
    // Project bottom center
    if (!Math::WorldToScreen(x, y, z, feetX, feetY)) {
        static int failCount = 0;
        if (failCount++ % 60 == 0)
            Logger::Warn("ESP: WorldToScreen failed for bottom");
        return;
    }
    
    // Project a slightly padded head point. Player height is feet-to-head;
    // adding a small pad prevents the box from sitting too low on skins.
    float headX, headY;
    float paddedHeight = height + 0.18f;
    if (!Math::WorldToScreen(x, y + paddedHeight, z, headX, headY)) {
        static int failCount = 0;
        if (failCount++ % 60 == 0)
            Logger::Warn("ESP: WorldToScreen failed for top");
        return;
    }
    
    // Calculate box dimensions
    float boxHeight = fabsf(feetY - headY);
    if (boxHeight < 8.0f || boxHeight > 900.0f) return;

    float boxWidth = boxHeight * 0.36f;
    float centerX = (feetX + headX) * 0.5f;
    
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    
    // Draw box outline
    ImVec2 topLeft(centerX - boxWidth * 0.5f, headY);
    ImVec2 bottomRight(centerX + boxWidth * 0.5f, feetY);
    
    ImU32 boxColor = IM_COL32(m_colorR, m_colorG, m_colorB, 180);
    ImU32 outlineColor = IM_COL32(0, 0, 0, 200);
    
    // Black outline (thicker)
    draw->AddRect(topLeft, bottomRight, outlineColor, 0.0f, 0, m_boxThickness + 1.0f);
    // Colored fill
    draw->AddRect(topLeft, bottomRight, boxColor, 0.0f, 0, m_boxThickness);
}

void ESP::Draw3DBoxESP(double x, double y, double z, float width, float height) {
    ProjectedBounds bounds;
    if (!ProjectEntityBounds(x, y, z, width, height, bounds))
        return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 color = IM_COL32(m_colorR, m_colorG, m_colorB, 210);
    ImU32 glow = IM_COL32(m_colorR, m_colorG, m_colorB, 42);
    int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };

    for (int i = 0; i < 12; ++i)
        draw->AddLine(bounds.corners[edges[i][0]], bounds.corners[edges[i][1]], glow, m_boxThickness + 4.0f);
    for (int i = 0; i < 12; ++i)
        DrawLineOutlined(draw, bounds.corners[edges[i][0]], bounds.corners[edges[i][1]], color, m_boxThickness);
}

void ESP::DrawHealthBar(double x, double y, double z, float width, float height, float health, float maxHealth) {
    ProjectedBounds bounds;
    if (!ProjectEntityBounds(x, y, z, width, height, bounds))
        return;

    if (maxHealth <= 0.0f) maxHealth = 20.0f;
    float ratio = ClampFloat(health / maxHealth, 0.0f, 1.0f);
    float barH = bounds.max.y - bounds.min.y;
    if (barH < 8.0f) return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    float xBar = bounds.min.x - 7.0f;
    ImVec2 bgMin(xBar, bounds.min.y);
    ImVec2 bgMax(xBar + 3.0f, bounds.max.y);
    ImVec2 fillMin(xBar, bounds.max.y - barH * ratio);
    ImVec2 fillMax(xBar + 3.0f, bounds.max.y);

    draw->AddRectFilled(ImVec2(bgMin.x - 1.0f, bgMin.y - 1.0f), ImVec2(bgMax.x + 1.0f, bgMax.y + 1.0f), IM_COL32(0, 0, 0, 190), 2.0f);
    draw->AddRectFilled(bgMin, bgMax, IM_COL32(25, 28, 30, 230), 2.0f);
    draw->AddRectFilled(fillMin, fillMax, HealthColor(ratio), 2.0f);

    if (barH > 42.0f) {
        char hpText[12];
        snprintf(hpText, sizeof(hpText), "%.0f", health);
        ImVec2 textSize = ImGui::CalcTextSize(hpText);
        draw->AddText(ImVec2(xBar - textSize.x * 0.5f + 1.0f, fillMin.y - textSize.y - 2.0f),
            IM_COL32(235, 245, 239, 230), hpText);
    }
}

void ESP::DrawSkeletonESP(double x, double y, double z, float width, float height, float yaw) {
    constexpr float PI = 3.14159265358979323846f;
    float yawRad = (yaw + 90.0f) * PI / 180.0f;
    double sideX = cos(yawRad);
    double sideZ = sin(yawRad);

    float shoulderW = MaxFloat(width * 0.88f, 0.44f);
    float hipW = MaxFloat(width * 0.58f, 0.30f);
    float armW = MaxFloat(width * 1.08f, 0.54f);
    float legW = MaxFloat(width * 0.42f, 0.24f);

    double footY = y + 0.04;
    double kneeY = y + height * 0.46;
    double hipY = y + height * 0.54;
    double chestY = y + height * 0.76;
    double neckY = y + height * 0.88;
    double headY = y + height + 0.06;

    auto joint = [&](double off, double yy, ImVec2& out) -> bool {
        return ProjectPoint(x + sideX * off, yy, z + sideZ * off, out);
    };

    ImVec2 head, neck, chest, hip;
    if (!ProjectPoint(x, headY, z, head) ||
        !ProjectPoint(x, neckY, z, neck) ||
        !ProjectPoint(x, chestY, z, chest) ||
        !ProjectPoint(x, hipY, z, hip))
        return;

    ImVec2 lShoulder, rShoulder, lElbow, rElbow, lHand, rHand, lHip, rHip, lKnee, rKnee, lFoot, rFoot;
    if (!joint(-shoulderW, chestY, lShoulder) ||
        !joint(shoulderW, chestY, rShoulder) ||
        !joint(-armW, y + height * 0.62, lElbow) ||
        !joint(armW, y + height * 0.62, rElbow) ||
        !joint(-armW * 0.92f, y + height * 0.42, lHand) ||
        !joint(armW * 0.92f, y + height * 0.42, rHand) ||
        !joint(-hipW, hipY, lHip) ||
        !joint(hipW, hipY, rHip) ||
        !joint(-legW, kneeY, lKnee) ||
        !joint(legW, kneeY, rKnee) ||
        !joint(-legW * 0.70f, footY, lFoot) ||
        !joint(legW * 0.70f, footY, rFoot))
        return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImU32 color = IM_COL32(235, 255, 244, 220);
    ImU32 accent = IM_COL32(m_colorR, m_colorG, m_colorB, 210);
    float t = MaxFloat(1.1f, m_skeletonThickness);

    DrawLineOutlined(draw, head, neck, accent, t);
    DrawLineOutlined(draw, neck, chest, color, t);
    DrawLineOutlined(draw, chest, hip, color, t);
    DrawLineOutlined(draw, lShoulder, rShoulder, accent, t);
    DrawLineOutlined(draw, lShoulder, lElbow, color, t);
    DrawLineOutlined(draw, lElbow, lHand, color, t);
    DrawLineOutlined(draw, rShoulder, rElbow, color, t);
    DrawLineOutlined(draw, rElbow, rHand, color, t);
    DrawLineOutlined(draw, lHip, rHip, accent, t);
    DrawLineOutlined(draw, lHip, lKnee, color, t);
    DrawLineOutlined(draw, lKnee, lFoot, color, t);
    DrawLineOutlined(draw, rHip, rKnee, color, t);
    DrawLineOutlined(draw, rKnee, rFoot, color, t);
}

void ESP::DrawSettings() {
    ToggleRow("3D Boxes", &m_show3DBoxes);
    ToggleRow("2D Boxes", &m_showBoxes);
    ToggleRow("Corner Mode", &m_cornerMode);
    ToggleRow("Skeleton", &m_showSkeleton);
    ToggleRow("Health Bar", &m_showHealth);
    ToggleRow("Dotted Health", &m_dottedHealth);
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    char thickBuf[32];
    snprintf(thickBuf, sizeof(thickBuf), "Box Thickness: %.1f", m_boxThickness);
    ImGui::SliderFloat("##esp_thick", &m_boxThickness, 0.5f, 5.0f, thickBuf);

    char skeletonBuf[40];
    snprintf(skeletonBuf, sizeof(skeletonBuf), "Skeleton Thickness: %.1f", m_skeletonThickness);
    ImGui::SliderFloat("##esp_skeleton_thick", &m_skeletonThickness, 0.5f, 5.0f, skeletonBuf);

    char distBuf[32];
    snprintf(distBuf, sizeof(distBuf), "Max Distance: %.0f", m_maxDistance);
    ImGui::SliderFloat("##esp_dist", &m_maxDistance, 24.0f, 192.0f, distBuf);
    
    ImGui::Spacing();
    ImGui::TextColored(ImColor(155, 231, 183, 230), "Box Color");
    ColorSliderRow("Red", &m_colorR, UICol(235, 85, 95));
    ColorSliderRow("Green", &m_colorG, UICol(105, 230, 155));
    ColorSliderRow("Blue", &m_colorB, UICol(90, 155, 255));
    
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    
    // Color presets
    ImGui::TextColored(ImColor(118, 128, 126, 255), "PRESETS");
    if (ImGui::Button("Cyan", ImVec2(52, 26))) {
        m_colorR = 0; m_colorG = 200; m_colorB = 255;
    }
    ImGui::SameLine();
    if (ImGui::Button("Green", ImVec2(58, 26))) {
        m_colorR = 0; m_colorG = 255; m_colorB = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("Red", ImVec2(48, 26))) {
        m_colorR = 255; m_colorG = 0; m_colorB = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("White", ImVec2(56, 26))) {
        m_colorR = 255; m_colorG = 255; m_colorB = 255;
    }
}

nlohmann::json ESP::SaveSettings() const {
    return {
        {"showBoxes", m_showBoxes},
        {"show3DBoxes", m_show3DBoxes},
        {"cornerMode", m_cornerMode},
        {"showHealth", m_showHealth},
        {"dottedHealth", m_dottedHealth},
        {"showSkeleton", m_showSkeleton},
        {"maxDistance", m_maxDistance},
        {"boxThickness", m_boxThickness},
        {"skeletonThickness", m_skeletonThickness},
        {"colorR", m_colorR},
        {"colorG", m_colorG},
        {"colorB", m_colorB}
    };
}

void ESP::LoadSettings(const nlohmann::json& settings) {
    m_showBoxes = settings.value("showBoxes", m_showBoxes);
    m_show3DBoxes = settings.value("show3DBoxes", m_show3DBoxes);
    m_cornerMode = settings.value("cornerMode", m_cornerMode);
    m_showHealth = settings.value("showHealth", m_showHealth);
    m_dottedHealth = settings.value("dottedHealth", m_dottedHealth);
    m_showSkeleton = settings.value("showSkeleton", m_showSkeleton);
    m_maxDistance = settings.value("maxDistance", m_maxDistance);
    m_boxThickness = settings.value("boxThickness", m_boxThickness);
    m_skeletonThickness = settings.value("skeletonThickness", m_skeletonThickness);
    m_colorR = settings.value("colorR", m_colorR);
    m_colorG = settings.value("colorG", m_colorG);
    m_colorB = settings.value("colorB", m_colorB);
}
