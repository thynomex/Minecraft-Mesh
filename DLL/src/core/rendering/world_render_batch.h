#pragma once

#include <Windows.h>
#include <gl/GL.h>
#include <vector>

struct WorldVec3 {
    double x;
    double y;
    double z;
};

struct WorldColor {
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
};

class WorldRenderBatch {
public:
    void Begin(const double model[16], const double projection[16]);
    void AddLine(WorldVec3 a, WorldVec3 b, WorldColor color, float thickness);
    void AddDepthLine(WorldVec3 a, WorldVec3 b, WorldColor color, float thickness);
    void AddTracer(double x, double y, double z, WorldColor color, float thickness);
    void AddBox(double x, double y, double z, double w, double h, double d, WorldColor color, float thickness, bool cornerMode);
    void AddFilledBox(double x, double y, double z, double w, double h, double d, WorldColor color);
    void AddLineStrip(const std::vector<WorldVec3>& points, WorldColor color, float thickness);
    void Flush();
    void Clear();

private:
    struct Line {
        WorldVec3 a;
        WorldVec3 b;
        WorldColor color;
        float thickness;
        bool depthTest;
    };
    struct QuadBox {
        double x, y, z, w, h, d;
        WorldColor color;
    };

    double m_model[16] = {};
    double m_projection[16] = {};
    std::vector<Line> m_lines;
    std::vector<QuadBox> m_filledBoxes;
    bool m_begun = false;
};
