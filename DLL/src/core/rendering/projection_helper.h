#pragma once

#include "render_context.h"
#include "imgui.h"

struct RenderProjectedBounds {
    ImVec2 min;
    ImVec2 max;
    ImVec2 corners[8];
};

class ProjectionHelper {
public:
    static bool ProjectPoint(const RenderFrameContext& context, double x, double y, double z, ImVec2& out);
    static bool ProjectEntityBounds(const RenderFrameContext& context, double x, double y, double z,
                                    float width, float height, RenderProjectedBounds& out);
    static bool ProjectBlockBounds(const RenderFrameContext& context, double x, double y, double z,
                                   double w, double h, double d, RenderProjectedBounds& out);
};
