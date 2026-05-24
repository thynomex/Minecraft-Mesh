#include "projection_helper.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
float MaxF(float a, float b) {
    return a > b ? a : b;
}

bool ProjectBoxPoints(const RenderFrameContext& context, const double points[8][3], RenderProjectedBounds& out,
                      float minHeight, float maxHeight) {
    float minSX = FLT_MAX;
    float minSY = FLT_MAX;
    float maxSX = -FLT_MAX;
    float maxSY = -FLT_MAX;

    for (int i = 0; i < 8; ++i) {
        ImVec2 projected;
        if (!ProjectionHelper::ProjectPoint(context, points[i][0], points[i][1], points[i][2], projected))
            return false;
        out.corners[i] = projected;
        minSX = (std::min)(minSX, projected.x);
        minSY = (std::min)(minSY, projected.y);
        maxSX = (std::max)(maxSX, projected.x);
        maxSY = (std::max)(maxSY, projected.y);
    }

    if (!std::isfinite(minSX) || !std::isfinite(minSY) || !std::isfinite(maxSX) || !std::isfinite(maxSY))
        return false;
    float h = maxSY - minSY;
    if (h < minHeight || h > maxHeight)
        return false;

    out.min = ImVec2(minSX, minSY);
    out.max = ImVec2(maxSX, maxSY);
    return true;
}
}

bool ProjectionHelper::ProjectPoint(const RenderFrameContext& context, double x, double y, double z, ImVec2& out) {
    if (!context.valid || context.viewport[2] <= 0 || context.viewport[3] <= 0)
        return false;

    double in[4] = { x, y, z, 1.0 };
    double mv[4] = {};
    double clip[4] = {};

    for (int i = 0; i < 4; ++i) {
        mv[i] = in[0] * context.model[0 * 4 + i] +
                in[1] * context.model[1 * 4 + i] +
                in[2] * context.model[2 * 4 + i] +
                in[3] * context.model[3 * 4 + i];
    }

    for (int i = 0; i < 4; ++i) {
        clip[i] = mv[0] * context.projection[0 * 4 + i] +
                  mv[1] * context.projection[1 * 4 + i] +
                  mv[2] * context.projection[2 * 4 + i] +
                  mv[3] * context.projection[3 * 4 + i];
    }

    if (clip[3] <= 0.05)
        return false;

    double ndcX = clip[0] / clip[3];
    double ndcY = clip[1] / clip[3];
    if (!std::isfinite(ndcX) || !std::isfinite(ndcY))
        return false;

    out.x = (float)(context.viewport[0] + (1.0 + ndcX) * context.viewport[2] * 0.5);
    out.y = (float)(context.viewport[1] + (1.0 - ndcY) * context.viewport[3] * 0.5);
    return std::isfinite(out.x) && std::isfinite(out.y);
}

bool ProjectionHelper::ProjectEntityBounds(const RenderFrameContext& context, double x, double y, double z,
                                           float width, float height, RenderProjectedBounds& out) {
    float half = MaxF(width * 0.52f, 0.34f);
    double minX = x - half;
    double maxX = x + half;
    double minY = y + 0.02;
    double maxY = y + height + 0.08;
    double minZ = z - half;
    double maxZ = z + half;

    double points[8][3] = {
        { minX, minY, minZ }, { maxX, minY, minZ }, { maxX, minY, maxZ }, { minX, minY, maxZ },
        { minX, maxY, minZ }, { maxX, maxY, minZ }, { maxX, maxY, maxZ }, { minX, maxY, maxZ }
    };
    return ProjectBoxPoints(context, points, out, 8.0f, 1000.0f);
}

bool ProjectionHelper::ProjectBlockBounds(const RenderFrameContext& context, double x, double y, double z,
                                          double w, double h, double d, RenderProjectedBounds& out) {
    double points[8][3] = {
        { x, y, z }, { x + w, y, z }, { x + w, y, z + d }, { x, y, z + d },
        { x, y + h, z }, { x + w, y + h, z }, { x + w, y + h, z + d }, { x, y + h, z + d }
    };
    return ProjectBoxPoints(context, points, out, 5.0f, 900.0f);
}
