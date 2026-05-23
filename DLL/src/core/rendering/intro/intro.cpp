#include "intro.h"
#include "../../utilities/logger.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>

enum IntroPhase {
    PHASE_DRAW_IN,
    PHASE_ACCENT_IN,
    PHASE_TEXT_IN,
    PHASE_HOLD,
    PHASE_FADE_OUT,
    PHASE_DONE
};

static IntroPhase g_phase = PHASE_DRAW_IN;
static float g_phaseTime = 0.0f;
static float g_totalTime = 0.0f;
static bool g_initialized = false;
static LARGE_INTEGER g_prevTime = {};
static LARGE_INTEGER g_frequency = {};

static const float DRAW_IN_DURATION   = 0.65f;
static const float ACCENT_IN_DURATION = 0.30f;
static const float TEXT_IN_DURATION   = 0.28f;
static const float HOLD_DURATION      = 0.45f;
static const float FADE_OUT_DURATION  = 0.32f;

static float Clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static int ClampByte(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

static float MinFloat(float a, float b) {
    return a < b ? a : b;
}

static float MaxFloat(float a, float b) {
    return a > b ? a : b;
}

static float EaseOutCubic(float t) {
    t = Clamp01(t);
    float p = 1.0f - t;
    return 1.0f - p * p * p;
}

static float EaseInOutCubic(float t) {
    t = Clamp01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

static float Lerp(float a, float b, float t) {
    return a + (b - a) * Clamp01(t);
}

static ImVec2 Lerp(const ImVec2& a, const ImVec2& b, float t) {
    return ImVec2(Lerp(a.x, b.x, t), Lerp(a.y, b.y, t));
}

static ImU32 Color(int r, int g, int b, int a) {
    return IM_COL32(r, g, b, ClampByte(a));
}

static void DrawSoftGlow(ImDrawList* dl, ImVec2 center, float radius, ImU32 color, int rings) {
    for (int i = rings; i >= 1; --i) {
        float t = (float)i / (float)rings;
        int alpha = (int)(28.0f * (1.0f - t) * (1.0f - t));
        dl->AddCircleFilled(center, radius * t, (color & 0x00FFFFFF) | ((ImU32)alpha << 24), 96);
    }
}

static void DrawMeshMark(ImDrawList* dl, ImVec2 center, float scale, float progress, float alpha, float glow, float shimmer) {
    float appear = EaseOutCubic(progress);
    float pulse = 1.0f + sinf(shimmer * 3.2f) * 0.018f * glow;
    float side = scale * 1.55f * (0.84f + 0.16f * appear) * pulse;
    float stroke = MaxFloat(4.5f, side * 0.115f);

    ImVec2 p0(center.x - side * 0.78f, center.y + side * 0.62f);
    ImVec2 p1(center.x - side * 0.47f, center.y - side * 0.62f);
    ImVec2 p2(center.x,              center.y + side * 0.22f);
    ImVec2 p3(center.x + side * 0.47f, center.y - side * 0.62f);
    ImVec2 p4(center.x + side * 0.78f, center.y + side * 0.62f);
    ImVec2 pts[] = { p0, p1, p2, p3, p4 };
    const int segmentCount = 4;

    if (glow > 0.01f) {
        dl->AddCircleFilled(center, side * 0.88f, Color(155, 231, 183, (int)(22.0f * alpha * glow)), 96);
        dl->AddCircle(center, side * 0.74f, Color(155, 231, 183, (int)(70.0f * alpha * glow)), 96, 1.2f);
    }

    for (int i = 0; i < segmentCount; ++i) {
        float start = (float)i / (float)segmentCount;
        float end = (float)(i + 1) / (float)segmentCount;
        float local = Clamp01((appear - start) / (end - start));
        if (local <= 0.0f) continue;

        ImVec2 a = pts[i];
        ImVec2 b = pts[i + 1];
        ImVec2 e = Lerp(a, b, EaseOutCubic(local));

        dl->AddLine(a, e, Color(0, 0, 0, (int)(160.0f * alpha)), stroke + 3.2f);
        dl->AddLine(a, e, Color(155, 231, 183, (int)(66.0f * alpha * glow)), stroke + 7.0f);
        dl->AddLine(a, e, Color(155, 231, 183, (int)(245.0f * alpha)), stroke);
        dl->AddLine(a, e, Color(242, 255, 248, (int)(170.0f * alpha)), MaxFloat(1.2f, stroke * 0.23f));
    }

    float sweep = fmodf(shimmer * 0.75f, 1.0f);
    if (appear > 0.98f) {
        float x = Lerp(p0.x, p4.x, sweep);
        dl->AddLine(ImVec2(x, center.y - side * 0.70f), ImVec2(x + side * 0.22f, center.y + side * 0.70f),
            Color(255, 255, 255, (int)(34.0f * alpha * glow)), 2.0f);
    }
}

static void DrawWordmark(ImDrawList* dl, ImVec2 center, float alpha, float offsetY) {
    const char* title = "MESH Injectable Shit";
    ImFont* font = ImGui::GetFont();
    float titleSize = 23.0f;
    ImVec2 titleText = ImGui::CalcTextSize(title);
    float titleWidth = titleText.x * (titleSize / ImGui::GetFontSize());
    ImVec2 titlePos(center.x - titleWidth * 0.5f, center.y + offsetY);

    dl->AddText(font, titleSize, ImVec2(titlePos.x + 1.0f, titlePos.y + 1.0f), Color(0, 0, 0, (int)(180.0f * alpha)), title);
    dl->AddText(font, titleSize, titlePos, Color(244, 248, 246, (int)(245.0f * alpha)), title);

    const char* sub = "Who was in Paris?";
    float subSize = 11.0f;
    ImVec2 subText = ImGui::CalcTextSize(sub);
    float subWidth = subText.x * (subSize / ImGui::GetFontSize());
    ImVec2 subPos(center.x - subWidth * 0.5f, titlePos.y + 28.0f);
    dl->AddText(font, subSize, subPos, Color(142, 166, 154, (int)(170.0f * alpha)), sub);
}

static Intro g_introInstance;
Intro& GetIntroAnim() { return g_introInstance; }

void Intro::Init() {
    QueryPerformanceFrequency(&g_frequency);
    QueryPerformanceCounter(&g_prevTime);
    g_phase = PHASE_DRAW_IN;
    g_phaseTime = 0.0f;
    g_totalTime = 0.0f;
    g_initialized = true;
    Logger::Info("Intro animation started");
}

bool Intro::IsDone() {
    return g_phase == PHASE_DONE;
}

void Intro::Render(int screenWidth, int screenHeight) {
    if (!g_initialized) Init();
    if (screenWidth <= 0 || screenHeight <= 0) return;

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = (float)(now.QuadPart - g_prevTime.QuadPart) / (float)g_frequency.QuadPart;
    g_prevTime = now;
    if (dt > 0.1f) dt = 0.016f;
    g_totalTime += dt;
    g_phaseTime += dt;

    switch (g_phase) {
        case PHASE_DRAW_IN:   if (g_phaseTime >= DRAW_IN_DURATION)   { g_phase = PHASE_ACCENT_IN; g_phaseTime = 0.0f; } break;
        case PHASE_ACCENT_IN: if (g_phaseTime >= ACCENT_IN_DURATION) { g_phase = PHASE_TEXT_IN;   g_phaseTime = 0.0f; } break;
        case PHASE_TEXT_IN:   if (g_phaseTime >= TEXT_IN_DURATION)   { g_phase = PHASE_HOLD;      g_phaseTime = 0.0f; } break;
        case PHASE_HOLD:      if (g_phaseTime >= HOLD_DURATION)      { g_phase = PHASE_FADE_OUT;  g_phaseTime = 0.0f; } break;
        case PHASE_FADE_OUT:  if (g_phaseTime >= FADE_OUT_DURATION)  { g_phase = PHASE_DONE; Logger::Info("Intro complete"); } break;
        case PHASE_DONE:      return;
    }

    float logoProgress = 0.0f;
    float accent = 0.0f;
    float textAlpha = 0.0f;
    float alpha = 1.0f;

    switch (g_phase) {
        case PHASE_DRAW_IN:
            logoProgress = EaseOutCubic(g_phaseTime / DRAW_IN_DURATION);
            accent = logoProgress * 0.35f;
            break;
        case PHASE_ACCENT_IN:
            logoProgress = 1.0f;
            accent = EaseOutCubic(g_phaseTime / ACCENT_IN_DURATION);
            break;
        case PHASE_TEXT_IN:
            logoProgress = 1.0f;
            accent = 1.0f;
            textAlpha = EaseOutCubic(g_phaseTime / TEXT_IN_DURATION);
            break;
        case PHASE_HOLD:
            logoProgress = 1.0f;
            accent = 1.0f;
            textAlpha = 1.0f;
            break;
        case PHASE_FADE_OUT: {
            float t = EaseInOutCubic(g_phaseTime / FADE_OUT_DURATION);
            logoProgress = 1.0f;
            accent = 1.0f - t;
            textAlpha = 1.0f - t;
            alpha = 1.0f - t;
            break;
        }
        default:
            break;
    }

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 screen((float)screenWidth, (float)screenHeight);
    ImVec2 center(screen.x * 0.5f, screen.y * 0.45f);
    float scale = MinFloat(screen.x, screen.y) * 0.085f;
    float cardW = MaxFloat(360.0f, scale * 5.0f);
    float cardH = 245.0f;
    ImVec2 cardMin(center.x - cardW * 0.5f, center.y - cardH * 0.42f);
    ImVec2 cardMax(center.x + cardW * 0.5f, center.y + cardH * 0.58f);

    dl->AddRectFilled(ImVec2(0, 0), screen, Color(1, 3, 3, (int)(205.0f * alpha)));
    dl->AddRectFilledMultiColor(
        ImVec2(0, 0), screen,
        Color(2, 8, 7, (int)(130.0f * alpha)),
        Color(2, 12, 10, (int)(160.0f * alpha)),
        Color(0, 0, 0, (int)(230.0f * alpha)),
        Color(0, 0, 0, (int)(210.0f * alpha))
    );

    DrawSoftGlow(dl, center, scale * 2.95f * (0.70f + accent * 0.35f), Color(155, 231, 183, 255), 16);
    dl->AddRectFilled(cardMin, cardMax, Color(5, 8, 8, (int)(136.0f * alpha)), 8.0f);
    dl->AddRect(cardMin, cardMax, Color(155, 231, 183, (int)(42.0f * alpha)), 8.0f, 0, 1.0f);

    float railW = cardW * (0.40f + 0.42f * accent);
    float railY = center.y + scale * 0.92f;
    dl->AddRectFilled(ImVec2(center.x - railW * 0.5f, railY), ImVec2(center.x + railW * 0.5f, railY + 1.0f),
        Color(155, 231, 183, (int)(120.0f * alpha * accent)), 1.0f);

    float sweep = fmodf(g_totalTime * 0.33f, 1.0f);
    float sweepX = Lerp(cardMin.x - 80.0f, cardMax.x + 80.0f, sweep);
    dl->AddRectFilledMultiColor(
        ImVec2(sweepX - 32.0f, cardMin.y), ImVec2(sweepX + 32.0f, cardMax.y),
        Color(155, 231, 183, 0), Color(155, 231, 183, (int)(18.0f * alpha * accent)),
        Color(155, 231, 183, (int)(18.0f * alpha * accent)), Color(155, 231, 183, 0)
    );

    DrawMeshMark(dl, center, scale, logoProgress, alpha, accent, g_totalTime);

    if (textAlpha > 0.01f) {
        DrawWordmark(dl, center, textAlpha * alpha, scale * 1.08f + (1.0f - textAlpha) * 10.0f);
    }

    float tickAlpha = alpha * accent;
    for (int i = 0; i < 4; ++i) {
        float side = (i < 2) ? cardMin.x : cardMax.x;
        float y = (i % 2 == 0) ? cardMin.y : cardMax.y;
        float dir = (i < 2) ? 1.0f : -1.0f;
        dl->AddLine(ImVec2(side, y), ImVec2(side + dir * 34.0f, y), Color(155, 231, 183, (int)(95.0f * tickAlpha)), 1.0f);
        dl->AddLine(ImVec2(side, y), ImVec2(side, y + ((i % 2 == 0) ? 1.0f : -1.0f) * 18.0f), Color(155, 231, 183, (int)(95.0f * tickAlpha)), 1.0f);
    }
}
