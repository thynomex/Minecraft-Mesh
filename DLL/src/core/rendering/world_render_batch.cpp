#include "world_render_batch.h"
#include "render_performance.h"
#include <algorithm>
#include <cmath>

void WorldRenderBatch::Begin(const double model[16], const double projection[16]) {
    Clear();
    std::copy(model, model + 16, m_model);
    std::copy(projection, projection + 16, m_projection);
    m_begun = true;
}

void WorldRenderBatch::AddLine(WorldVec3 a, WorldVec3 b, WorldColor color, float thickness) {
    if (!m_begun) return;
    m_lines.push_back({ a, b, color, thickness });
}

void WorldRenderBatch::AddBox(double x, double y, double z, double w, double h, double d, WorldColor color, float thickness, bool cornerMode) {
    double minX = x, minY = y, minZ = z;
    double maxX = x + w, maxY = y + h, maxZ = z + d;
    double lenX = w * 0.34;
    double lenY = h * 0.22;
    double lenZ = d * 0.34;
    auto l = [&](double ax, double ay, double az, double bx, double by, double bz) {
        AddLine({ ax, ay, az }, { bx, by, bz }, color, thickness);
    };
    if (cornerMode) {
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                for (int iz = 0; iz < 2; ++iz) {
                    double cx = ix ? maxX : minX;
                    double cy = iy ? maxY : minY;
                    double cz = iz ? maxZ : minZ;
                    l(cx, cy, cz, cx + (ix ? -lenX : lenX), cy, cz);
                    l(cx, cy, cz, cx, cy + (iy ? -lenY : lenY), cz);
                    l(cx, cy, cz, cx, cy, cz + (iz ? -lenZ : lenZ));
                }
            }
        }
        return;
    }
    l(minX,minY,minZ,maxX,minY,minZ); l(maxX,minY,minZ,maxX,minY,maxZ);
    l(maxX,minY,maxZ,minX,minY,maxZ); l(minX,minY,maxZ,minX,minY,minZ);
    l(minX,maxY,minZ,maxX,maxY,minZ); l(maxX,maxY,minZ,maxX,maxY,maxZ);
    l(maxX,maxY,maxZ,minX,maxY,maxZ); l(minX,maxY,maxZ,minX,maxY,minZ);
    l(minX,minY,minZ,minX,maxY,minZ); l(maxX,minY,minZ,maxX,maxY,minZ);
    l(maxX,minY,maxZ,maxX,maxY,maxZ); l(minX,minY,maxZ,minX,maxY,maxZ);
}

void WorldRenderBatch::AddFilledBox(double x, double y, double z, double w, double h, double d, WorldColor color) {
    if (!m_begun) return;
    m_filledBoxes.push_back({ x, y, z, w, h, d, color });
}

void WorldRenderBatch::AddLineStrip(const std::vector<WorldVec3>& points, WorldColor color, float thickness) {
    if (points.size() < 2) return;
    for (size_t i = 1; i < points.size(); ++i)
        AddLine(points[i - 1], points[i], color, thickness);
}

void WorldRenderBatch::Flush() {
    if (!m_begun) return;
    double startMs = RenderPerformance::NowMs();

    GLint previousMatrixMode = GL_MODELVIEW;
    glGetIntegerv(GL_MATRIX_MODE, &previousMatrixMode);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadMatrixd(m_projection);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadMatrixd(m_model);

    GLboolean texture = glIsEnabled(GL_TEXTURE_2D);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean lineSmooth = glIsEnabled(GL_LINE_SMOOTH);
    GLboolean cull = glIsEnabled(GL_CULL_FACE);
    GLboolean depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);

    bool filling = false;
    WorldColor currentFill{ 0, 0, 0, 0 };
    for (const QuadBox& b : m_filledBoxes) {
        bool stateChange = !filling ||
            b.color.r != currentFill.r || b.color.g != currentFill.g ||
            b.color.b != currentFill.b || b.color.a != currentFill.a;
        if (stateChange) {
            if (filling) glEnd();
            filling = true;
            currentFill = b.color;
            glColor4ub(b.color.r, b.color.g, b.color.b, b.color.a);
            glBegin(GL_QUADS);
        }
        double minX = b.x, minY = b.y, minZ = b.z;
        double maxX = b.x + b.w, maxY = b.y + b.h, maxZ = b.z + b.d;
        glVertex3d(minX,minY,minZ); glVertex3d(maxX,minY,minZ); glVertex3d(maxX,maxY,minZ); glVertex3d(minX,maxY,minZ);
        glVertex3d(minX,minY,maxZ); glVertex3d(maxX,minY,maxZ); glVertex3d(maxX,maxY,maxZ); glVertex3d(minX,maxY,maxZ);
        glVertex3d(minX,minY,minZ); glVertex3d(minX,minY,maxZ); glVertex3d(minX,maxY,maxZ); glVertex3d(minX,maxY,minZ);
        glVertex3d(maxX,minY,minZ); glVertex3d(maxX,minY,maxZ); glVertex3d(maxX,maxY,maxZ); glVertex3d(maxX,maxY,minZ);
        glVertex3d(minX,maxY,minZ); glVertex3d(maxX,maxY,minZ); glVertex3d(maxX,maxY,maxZ); glVertex3d(minX,maxY,maxZ);
        glVertex3d(minX,minY,minZ); glVertex3d(maxX,minY,minZ); glVertex3d(maxX,minY,maxZ); glVertex3d(minX,minY,maxZ);
    }
    if (filling) glEnd();

    struct LineGroup {
        WorldColor color;
        float thickness;
        std::vector<const Line*> lines;
    };
    std::vector<LineGroup> groups;
    groups.reserve(8);
    for (const Line& line : m_lines) {
        LineGroup* group = nullptr;
        for (LineGroup& candidate : groups) {
            if (std::fabs(candidate.thickness - line.thickness) <= 0.01f &&
                candidate.color.r == line.color.r && candidate.color.g == line.color.g &&
                candidate.color.b == line.color.b && candidate.color.a == line.color.a) {
                group = &candidate;
                break;
            }
        }
        if (!group) {
            groups.push_back({ line.color, line.thickness, {} });
            group = &groups.back();
        }
        group->lines.push_back(&line);
    }

    for (const LineGroup& group : groups) {
        glLineWidth(group.thickness);
        glColor4ub(group.color.r, group.color.g, group.color.b, group.color.a);
        glBegin(GL_LINES);
        for (const Line* line : group.lines) {
            glVertex3d(line->a.x, line->a.y, line->a.z);
            glVertex3d(line->b.x, line->b.y, line->b.z);
        }
        glEnd();
    }

    if (texture) glEnable(GL_TEXTURE_2D); else glDisable(GL_TEXTURE_2D);
    if (depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    if (lineSmooth) glEnable(GL_LINE_SMOOTH); else glDisable(GL_LINE_SMOOTH);
    if (cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    glDepthMask(depthMask);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(previousMatrixMode);
    RenderPerformance::AddBatchFlush(RenderPerformance::NowMs() - startMs,
        (int)m_lines.size(), (int)m_filledBoxes.size(), (int)groups.size());
}

void WorldRenderBatch::Clear() {
    m_lines.clear();
    m_filledBoxes.clear();
    m_begun = false;
}
