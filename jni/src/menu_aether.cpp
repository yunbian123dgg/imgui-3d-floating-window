// ============================================================
//  AETHER 菜单框架（整合版）
//  原版：AETHER-ImguiGameMenu / menu_ui.cpp
//  移植：LS开源3 内核菜单，OpenGL ES3 + ImGui 1.90.1
// ============================================================

#include "menu_aether_internal.h"
#include "menu_aether.h"
#include "menu_fx.h"
#include "menu_glyphs.h"

#include <atomic>
#include <fstream>
#include <string>
#include <unordered_map>

extern int native_window_screen_x;
extern int native_window_screen_y;

namespace ma {

// ---------------- 主题 / 导航 ----------------
const Theme kThemes[kBackgroundCount] = {
    {"晴绿", "SUNLIT", IM_COL32(14, 143, 255, 255), IM_COL32(111, 205, 255, 255),
     IM_COL32(116, 75, 39, 245), IM_COL32(32, 66, 45, 245)},
    {"薄雾", "MIST", IM_COL32(21, 165, 255, 255), IM_COL32(139, 218, 255, 255),
     IM_COL32(53, 81, 96, 245), IM_COL32(61, 62, 83, 245)},
    {"樱白", "SAKURA", IM_COL32(9, 120, 244, 255), IM_COL32(111, 194, 255, 255),
     IM_COL32(118, 66, 72, 245), IM_COL32(91, 76, 82, 245)},
};

const char* kNavCn[kPageCount] = {"视觉", "设置", "主题"};
const char* kNavEn[kPageCount] = {"VISUAL", "SETTINGS", "THEME"};
const char* kPageSubtitle[kPageCount] = {
    "ESP 绘制、雷达与配色。",
    "程序操作、数据状态与关于。",
    "为整个菜单选择一层新的气质。",
};

const char* kSkinCn[kSkinCount] = {"浅雾", "暗夜全息"};
const char* kSkinEn[kSkinCount] = {"MIST GLASS", "NEO HOLOGRAM"};

// 暗夜全息皮肤用浅绿主色（浅雾仍用主题自带的蓝）
static const ImU32 kNeoAccent[kBackgroundCount] = {
    IM_COL32(82, 190, 255, 255),
    IM_COL32(100, 202, 255, 255),
    IM_COL32(120, 212, 255, 255),
};
static const ImU32 kNeoAccent2[kBackgroundCount] = {
    IM_COL32(190, 236, 255, 255),
    IM_COL32(206, 242, 255, 255),
    IM_COL32(224, 247, 255, 255),
};

ImU32 ThemeAccent(int index) {
    const int i = std::clamp(index, 0, kBackgroundCount - 1);
    return NeoSkin() ? kNeoAccent[i] : kThemes[i].accent;
}

ImU32 ThemeAccent2(int index) {
    const int i = std::clamp(index, 0, kBackgroundCount - 1);
    return NeoSkin() ? kNeoAccent2[i] : kThemes[i].accent2;
}

// ---------------- 全局状态 ----------------
BackgroundTexture gBackgroundTextures[kBackgroundCount];
ImTextureID gLogoTexture = 0;
int gLogoWidth = 0;
int gLogoHeight = 0;
State gState;

ImFont* gUiFont = nullptr;
ImFont* gDisplayFont = nullptr;
float gScale = 1.0f;
float gPanelX = 0.0f;
float gPanelY = 0.0f;
float gPanelW = 0.0f;
float gPanelH = 0.0f;
float gBaseW = 1100.0f;
float gBaseH = 700.0f;
bool gPortrait = false;
bool gLaidOut = false;
int gLastScreenW = 0;
int gLastScreenH = 0;
float gLastMenuSize = 0.0f;
float gTime = 0.0f;
float gNavPosition = 0.0f;
float gPageReveal = 1.0f;
float gMenuTransition = 1.0f;
ImU32 gAccent = IM_COL32(14, 143, 255, 255);
ImU32 gAccent2 = IM_COL32(111, 205, 255, 255);
bool gMenuInputEnabled = true;

static std::unordered_map<ImGuiID, float> gSmooth;
static bool gDragging = false;
static bool* gVisiblePtr = nullptr;
static bool gWasVisible = false;

static constexpr const char* kConfigPath = "/data/LSAETHER菜单.conf";

// ---------------- 皮肤调色板 ----------------
// 两套皮肤共用同一份绘制代码，只换调色板：
//   0 = 浅雾（原版玻璃拟态，浅色底 + 深色字）
//   1 = 暗夜全息（深色玻璃 + 霓虹描边，浅色字）
void ApplySkinPalette() {
    if (gState.skin == 1) {
        C_TEXT = IM_COL32(234, 244, 255, 255);
        C_TEXT_SOFT = IM_COL32(199, 217, 240, 255);
        C_MUTED = IM_COL32(139, 159, 189, 255);
        C_PANEL_TOP = IM_COL32(10, 16, 28, 238);
        C_PANEL_BOTTOM = IM_COL32(5, 9, 18, 246);
        // 侧栏/卡片都做半透明，能透出后面的游戏画面（原来是接近纯黑的一整块）
        C_SIDEBAR_TOP = IM_COL32(22, 32, 52, 126);
        C_SIDEBAR_BOTTOM = IM_COL32(9, 15, 28, 158);
        C_CARD_TOP = IM_COL32(20, 30, 50, 190);
        C_CARD_BOTTOM = IM_COL32(10, 16, 28, 214);
        C_CARD_HOVER = IM_COL32(38, 53, 82, 214);
        C_BORDER = IM_COL32(176, 224, 255, 46);
        C_TRACK = IM_COL32(255, 255, 255, 30);
        C_KNOB = IM_COL32(245, 251, 255, 255);
        C_GOOD = IM_COL32(62, 236, 186, 255);
        C_CORAL = IM_COL32(255, 96, 132, 255);
        C_AMBER = IM_COL32(255, 190, 96, 255);
        C_SEL_FILL = IM_COL32(255, 255, 255, 30);
        C_HOVER_FILL = IM_COL32(120, 190, 255, 26);
        C_BTN_FILL = IM_COL32(255, 255, 255, 14);
        C_GRID_LINE = IM_COL32(176, 224, 255, 13);
        C_SCAN_LINE = IM_COL32(206, 236, 255, 8);
        C_TOAST_FILL = IM_COL32(10, 16, 28, 238);
        C_SWATCH_EDGE = IM_COL32(255, 255, 255, 46);
        C_GLASS_TOP = IM_COL32(6, 10, 20, 255);
        C_GLASS_BOTTOM = IM_COL32(3, 6, 14, 255);
        C_INNER_HL = IM_COL32(255, 255, 255, 22);
    } else {
        C_TEXT = IM_COL32(22, 28, 37, 255);
        C_TEXT_SOFT = IM_COL32(54, 65, 79, 255);
        C_MUTED = IM_COL32(102, 114, 130, 255);
        C_PANEL_TOP = IM_COL32(250, 252, 255, 226);
        C_PANEL_BOTTOM = IM_COL32(237, 242, 249, 236);
        C_SIDEBAR_TOP = IM_COL32(250, 252, 255, 184);
        C_SIDEBAR_BOTTOM = IM_COL32(235, 240, 247, 210);
        C_CARD_TOP = IM_COL32(255, 255, 255, 168);
        C_CARD_BOTTOM = IM_COL32(244, 248, 253, 196);
        C_CARD_HOVER = IM_COL32(255, 255, 255, 224);
        C_BORDER = IM_COL32(77, 102, 133, 42);
        C_TRACK = IM_COL32(62, 80, 104, 38);
        C_KNOB = IM_COL32(255, 255, 255, 255);
        C_GOOD = IM_COL32(89, 228, 178, 255);
        C_CORAL = IM_COL32(255, 118, 151, 255);
        C_AMBER = IM_COL32(255, 190, 102, 255);
        C_SEL_FILL = IM_COL32(255, 255, 255, 232);
        C_HOVER_FILL = IM_COL32(255, 255, 255, 108);
        C_BTN_FILL = IM_COL32(255, 255, 255, 128);
        C_GRID_LINE = IM_COL32(69, 91, 118, 13);
        C_SCAN_LINE = IM_COL32(255, 255, 255, 7);
        C_TOAST_FILL = IM_COL32(248, 250, 253, 242);
        C_SWATCH_EDGE = IM_COL32(0, 0, 0, 28);
        C_GLASS_TOP = IM_COL32(249, 251, 254, 255);
        C_GLASS_BOTTOM = IM_COL32(234, 239, 246, 255);
        C_INNER_HL = IM_COL32(255, 255, 255, 28);
    }
}

// ---------------- 基础工具 ----------------
float D(float value) { return value * gScale; }

ImVec2 V(float x, float y) { return ImVec2(x, y); }

ImVec2 P(float x, float y) { return ImVec2(gPanelX + x * gScale, gPanelY + y * gScale); }

ImU32 Alpha(ImU32 color, float alpha) {
    const unsigned int a = (color >> IM_COL32_A_SHIFT) & 0xFFu;
    const unsigned int result =
        static_cast<unsigned int>(a * std::clamp(alpha, 0.0f, 1.0f) + 0.5f);
    return (color & ~IM_COL32_A_MASK) | (result << IM_COL32_A_SHIFT);
}

ImU32 MixColor(ImU32 a, ImU32 b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const auto channel = [&](int shift) {
        const float ca = static_cast<float>((a >> shift) & 0xFFu);
        const float cb = static_cast<float>((b >> shift) & 0xFFu);
        return static_cast<unsigned int>(ca + (cb - ca) * t + 0.5f);
    };
    return (channel(IM_COL32_R_SHIFT) << IM_COL32_R_SHIFT) |
           (channel(IM_COL32_G_SHIFT) << IM_COL32_G_SHIFT) |
           (channel(IM_COL32_B_SHIFT) << IM_COL32_B_SHIFT) |
           (channel(IM_COL32_A_SHIFT) << IM_COL32_A_SHIFT);
}

float SmoothTo(const char* id, float target, float rate) {
    const ImGuiID key = ImGui::GetID(id);
    auto found = gSmooth.find(key);
    if (found == gSmooth.end()) {
        gSmooth[key] = target;
        return target;
    }
    const float step = std::min(1.0f, ImGui::GetIO().DeltaTime * rate);
    found->second += (target - found->second) * step;
    return found->second;
}

// ---------------- 文本 ----------------
ImVec2 TextSize(ImFont* font, float sizeDp, const char* text) {
    if (font == nullptr) font = gUiFont;
    return font->CalcTextSizeA(D(sizeDp * gState.fontScale * 1.34f), FLT_MAX, 0.0f, text);
}

void Text(ImDrawList* draw, ImFont* font, float sizeDp, ImVec2 pos, ImU32 color,
          const char* text) {
    if (font == nullptr) font = gUiFont;
    draw->AddText(font, D(sizeDp * gState.fontScale * 1.34f), pos, color, text);
}

void TextR(ImDrawList* draw, ImFont* font, float sizeDp, float rightDp, float yDp,
           ImU32 color, const char* text) {
    const ImVec2 size = TextSize(font, sizeDp, text);
    Text(draw, font, sizeDp, V(P(rightDp, yDp).x - size.x, P(0, yDp).y), color, text);
}

void TextC(ImDrawList* draw, ImFont* font, float sizeDp, ImVec2 center, ImU32 color,
           const char* text) {
    const ImVec2 size = TextSize(font, sizeDp, text);
    Text(draw, font, sizeDp, V(center.x - size.x * 0.5f, center.y - size.y * 0.5f), color,
         text);
}

void TextCenterY(ImDrawList* draw, ImFont* font, float sizeDp, float xDp, float centerYDp,
                 ImU32 color, const char* text) {
    const ImVec2 size = TextSize(font, sizeDp, text);
    Text(draw, font, sizeDp, V(P(xDp, 0).x, P(0, centerYDp).y - size.y * 0.5f), color, text);
}

// ---------------- 命中 / 绘制块 ----------------
bool ButtonState(const char* id, ImVec2 min, ImVec2 max, bool* hovered, bool* active) {
    *hovered = false;
    *active = false;
    if (!gMenuInputEnabled) {
        return false;
    }
    ImGui::SetCursorScreenPos(min);
    ImGui::InvisibleButton(id, V(max.x - min.x, max.y - min.y));
    *hovered = ImGui::IsItemHovered();
    *active = ImGui::IsItemActive();
    return ImGui::IsItemClicked(ImGuiMouseButton_Left);
}

bool Hit(const char* id, ImVec2 min, ImVec2 max) {
    bool hovered = false;
    bool active = false;
    return ButtonState(id, min, max, &hovered, &active);
}

void RoundedGradient(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, ImU32 top,
                     ImU32 bottom, ImU32 border, ImU32 hairline) {
    const float h = std::max(1.0f, max.y - min.y);
    const int start = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, IM_COL32_WHITE, radius);
    for (int i = start; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.y - min.y) / h, 0.0f, 1.0f);
        const ImU32 color = MixColor(top, bottom, t);
        const int edgeAlpha = static_cast<int>((vertex.col >> IM_COL32_A_SHIFT) & 0xFFu);
        const int fillAlpha = static_cast<int>((color >> IM_COL32_A_SHIFT) & 0xFFu);
        const int alpha = edgeAlpha * fillAlpha / 255;
        vertex.col = (color & ~IM_COL32_A_MASK) | (ImU32(alpha) << IM_COL32_A_SHIFT);
    }
    draw->AddRect(min, max, border ? border : Alpha(C_BORDER, 0.88f), radius, 0,
                  std::max(1.0f, D(0.7f)));
    draw->AddLine(V(min.x + radius, min.y + D(0.6f)), V(max.x - radius, min.y + D(0.6f)),
                  hairline ? hairline : IM_COL32(255, 255, 255, 28),
                  std::max(1.0f, D(0.7f)));
}

// ---------------- 苹果风液态玻璃基础绘制 ----------------
static void GlassBlockShadow(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius,
                             float spreadDp, float offsetYDp, float alpha) {
    for (int i = 3; i >= 1; --i) {
        const float e = D(spreadDp * (0.35f + 0.65f * static_cast<float>(i) / 3.0f));
        const float oy = D(offsetYDp * (0.45f + 0.55f * static_cast<float>(i) / 3.0f));
        const int a = static_cast<int>(255.0f * alpha * (0.40f / static_cast<float>(i)));
        draw->AddRectFilled(V(min.x - e, min.y - e + oy), V(max.x + e, max.y + e + oy),
                            IM_COL32(0, 5, 14, std::clamp(a, 0, 255)), radius + e);
    }
}

static void GlassFill(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, ImU32 top,
                      ImU32 bottom) {
    const float h = std::max(1.0f, max.y - min.y);
    const int start = draw->VtxBuffer.Size;
    draw->AddRectFilled(min, max, IM_COL32_WHITE, radius);
    for (int i = start; i < draw->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = draw->VtxBuffer[i];
        const float t = std::clamp((vertex.pos.y - min.y) / h, 0.0f, 1.0f);
        const ImU32 color = MixColor(top, bottom, t);
        const int edgeAlpha = static_cast<int>((vertex.col >> IM_COL32_A_SHIFT) & 0xFFu);
        const int fillAlpha = static_cast<int>((color >> IM_COL32_A_SHIFT) & 0xFFu);
        const int alpha = edgeAlpha * fillAlpha / 255;
        vertex.col = (color & ~IM_COL32_A_MASK) | (ImU32(alpha) << IM_COL32_A_SHIFT);
    }
}

static void GlassSheen(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, float strength) {
    FxRoundedFade(draw, min, max, radius,
                  IM_COL32(255, 255, 255, static_cast<int>(34 * strength)), D(82.0f));
    FxRoundedQuadGradient(draw, min, max, radius,
                          IM_COL32(255, 255, 255, static_cast<int>(25 * strength)),
                          IM_COL32(255, 255, 255, static_cast<int>(6 * strength)),
                          IM_COL32(255, 255, 255, 0),
                          IM_COL32(255, 255, 255, static_cast<int>(8 * strength)));
}

static void GlassRim(ImDrawList* draw, ImVec2 min, ImVec2 max, float radius, float strength,
                     bool accentCorner) {
    const auto a = [&](float v) { return std::clamp(static_cast<int>(v * strength), 0, 255); };
    draw->AddRect(min, max, IM_COL32(255, 255, 255, a(50)), radius, 0, std::max(1.0f, D(0.85f)));
    if (radius > D(3.0f)) {
        draw->AddRect(V(min.x + D(1.1f), min.y + D(1.1f)), V(max.x - D(1.1f), max.y - D(1.1f)),
                      IM_COL32(255, 255, 255, a(20)), std::max(0.0f, radius - D(1.1f)), 0,
                      std::max(1.0f, D(0.6f)));
    }
    // 顶部镜面高光（居中偏左，像玻璃受光面）
    const float w = max.x - min.x;
    const float x0 = min.x + std::min(w * 0.26f, radius + D(30.0f));
    const float x1 = min.x + w * 0.58f;
    draw->AddLine(V(x0, min.y + D(1.25f)), V(x1, min.y + D(1.25f)),
                  IM_COL32(255, 255, 255, a(128)), std::max(1.0f, D(1.2f)));
    // 左上角弧形高光
    if (radius > D(4.0f)) {
        const float rr = std::max(1.0f, radius - D(1.6f));
        draw->PathClear();
        draw->PathArcTo(V(min.x + radius, min.y + radius), rr, 3.14159265f, 4.30f, 16);
        draw->PathStroke(IM_COL32(255, 255, 255, a(96)), 0, std::max(1.0f, D(1.05f)));
        if (accentCorner) {
            draw->PathClear();
            draw->PathArcTo(V(max.x - radius, max.y - radius), rr, 0.0f, 1.25f, 16);
            draw->PathStroke(Alpha(gAccent, 0.42f * strength), 0, std::max(1.2f, D(1.6f)));
        }
    }
}

// iOS 风格玻璃开关：42×24dp 胶囊轨道 + 带投影的白色圆钮
static void GlassSwitch(ImDrawList* draw, ImVec2 mn, ImVec2 mx, float t, bool hovered,
                        bool active) {
    (void)active;
    const float w = mx.x - mn.x;
    const float h = mx.y - mn.y;
    const float r = h * 0.5f;
    t = std::clamp(t, 0.0f, 1.0f);
    GlassBlockShadow(draw, mn, mx, r, 2.2f, 1.2f, 0.35f);

    const ImU32 onTop = MixColor(gAccent, IM_COL32_WHITE, 0.28f);
    const ImU32 onBot = MixColor(gAccent, IM_COL32(8, 30, 62, 255), 0.24f);
    const ImU32 offTop = IM_COL32(255, 255, 255, hovered ? 54 : 40);
    const ImU32 offBot = IM_COL32(255, 255, 255, hovered ? 26 : 16);
    const ImU32 top = MixColor(offTop, onTop, t);
    const ImU32 bottom = MixColor(offBot, onBot, t);
    GlassFill(draw, mn, mx, r, top, bottom);

    if (t > 0.02f) {
        const float e = D(1.4f);
        draw->AddRect(V(mn.x - e, mn.y - e), V(mx.x + e, mx.y + e),
                      Alpha(gAccent2, 0.26f * t), r + e, 0, std::max(1.0f, D(1.2f)));
    }
    draw->AddRect(mn, mx, IM_COL32(255, 255, 255, hovered ? 74 : 46), r, 0,
                  std::max(1.0f, D(0.85f)));
    draw->AddLine(V(mn.x + h * 0.42f, mn.y + D(1.35f)), V(mx.x - h * 0.42f, mn.y + D(1.35f)),
                  IM_COL32(255, 255, 255, static_cast<int>(70 + 50 * t)), std::max(1.0f, D(1.0f)));

    const float pad = D(2.6f);
    const float kr = std::max(1.0f, (h - pad * 2.0f) * 0.5f);
    const float cx = mn.x + pad + kr + (w - pad * 2.0f - kr * 2.0f) * t;
    const float cy = (mn.y + mx.y) * 0.5f;
    draw->AddCircleFilled(V(cx, cy + D(1.5f)), kr + D(1.5f), IM_COL32(0, 4, 12, 86), 28);
    draw->AddCircleFilled(V(cx, cy), kr, IM_COL32(250, 252, 255, 255), 32);
    draw->AddCircleFilled(V(cx - kr * 0.26f, cy - kr * 0.30f), kr * 0.32f,
                          IM_COL32(255, 255, 255, 255), 14);
    draw->AddCircle(V(cx, cy), kr, IM_COL32(255, 255, 255, 245), 32, std::max(1.0f, D(0.8f)));
    draw->AddCircle(V(cx, cy), kr * 0.96f, Alpha(gAccent, 0.10f + 0.10f * t), 28,
                    std::max(1.0f, D(0.7f)));
}

void Card(ImDrawList* draw, float x, float y, float w, float h, float radius, ImU32 top,
          ImU32 bottom) {
    const ImVec2 min = P(x, y);
    const ImVec2 max = P(x + w, y + h);
    const float r = D(radius);
    const float opacity = std::clamp(gState.menuOpacity, 0.35f, 1.0f);
    if (NeoSkin()) {
        GlassBlockShadow(draw, min, max, r, 7.0f, 5.0f, 0.46f * opacity);
        const ImU32 cTop = IM_COL32(30, 42, 66, static_cast<int>(142 + 44 * opacity));
        const ImU32 cBottom = IM_COL32(9, 15, 29, static_cast<int>(178 + 44 * opacity));
        GlassFill(draw, min, max, r, cTop, cBottom);
        GlassSheen(draw, min, max, r, 1.0f);
        GlassRim(draw, min, max, r, 1.0f, true);
    } else {
        const float cardAlpha = 0.56f + 0.38f * opacity;
        GlassBlockShadow(draw, min, max, r, 6.0f, 4.0f, 0.14f * opacity);
        GlassFill(draw, min, max, r, Alpha(top, cardAlpha), Alpha(bottom, cardAlpha));
        GlassSheen(draw, min, max, r, 0.85f);
        GlassRim(draw, min, max, r, 0.9f, false);
    }
}

void SectionTitle(ImDrawList* draw, float x, float y, const char* english, const char* chinese) {
    Text(draw, gUiFont, 8.0f, P(x, y), Alpha(C_MUTED, 0.95f), english);
    const ImVec2 ts = TextSize(gUiFont, 8.0f, english);
    const float lineX = P(x, y).x + ts.x + D(10);
    draw->AddLine(V(lineX, P(0, y).y + D(4)), V(P(x + 182, y).x, P(0, y).y + D(4)),
                  Alpha(C_BORDER, 0.75f), std::max(1.0f, D(0.6f)));
    if (chinese && chinese[0]) {
        TextR(draw, gUiFont, 8.6f, x + 182, y - 1, C_MUTED, chinese);
    }
}

void Divider(ImDrawList* draw, float x, float y, float w, float alpha) {
    draw->AddLine(P(x, y), P(x + w, y), Alpha(C_BORDER, alpha), std::max(1.0f, D(0.65f)));
}

void Pill(ImDrawList* draw, float x, float y, float w, float h, ImU32 fill, const char* text,
          ImU32 textColor) {
    const ImVec2 mn = P(x, y);
    const ImVec2 mx = P(x + w, y + h);
    const float r = D(h * 0.5f);
    GlassBlockShadow(draw, mn, mx, r, 2.5f, 1.5f, 0.22f);
    GlassFill(draw, mn, mx, r, fill, Alpha(fill, 0.78f));
    draw->AddRect(mn, mx, IM_COL32(255, 255, 255, 72), r, 0, std::max(1.0f, D(0.8f)));
    draw->AddLine(V(mn.x + r * 0.7f, mn.y + D(1.3f)), V(mx.x - r * 0.7f, mn.y + D(1.3f)),
                  IM_COL32(255, 255, 255, 110), std::max(1.0f, D(0.9f)));
    TextC(draw, gUiFont, 8.2f, V((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f), textColor, text);
}

// ---------------- 背景图 ----------------
bool HasBackgroundTexture(int index) {
    return index >= 0 && index < kBackgroundCount &&
           gBackgroundTextures[index].id != 0 && gBackgroundTextures[index].width > 0 &&
           gBackgroundTextures[index].height > 0;
}

static ImVec2 CoverUv(int imageWidth, int imageHeight, float targetAspect, bool* cropHorizontal) {
    const float imageAspect =
        static_cast<float>(imageWidth) / static_cast<float>(std::max(1, imageHeight));
    if (imageAspect > targetAspect) {
        const float visible = targetAspect / imageAspect;
        *cropHorizontal = true;
        return V((1.0f - visible) * 0.5f, 0.0f);
    }
    *cropHorizontal = false;
    return V(0.0f, 0.0f);
}

static ImVec2 CoverUvEnd(int imageWidth, int imageHeight, float targetAspect,
                         bool cropHorizontal) {
    const float imageAspect =
        static_cast<float>(imageWidth) / static_cast<float>(std::max(1, imageHeight));
    if (cropHorizontal) {
        const float visible = targetAspect / imageAspect;
        return V(1.0f - (1.0f - visible) * 0.5f, 1.0f);
    }
    const float visible = imageAspect / targetAspect;
    return V(1.0f, 1.0f - (1.0f - visible) * 0.5f);
}

static void ImageCoverRoundedTexture(ImDrawList* draw, ImTextureID id, int imageWidth,
                                     int imageHeight, ImVec2 min, ImVec2 max, float rounding,
                                     ImU32 tint) {
    if (id == 0 || imageWidth <= 0 || imageHeight <= 0) return;
    const float targetAspect =
        static_cast<float>(max.x - min.x) / std::max(1.0f, max.y - min.y);
    bool cropHorizontal = false;
    const ImVec2 uv0 = CoverUv(imageWidth, imageHeight, targetAspect, &cropHorizontal);
    const ImVec2 uv1 = CoverUvEnd(imageWidth, imageHeight, targetAspect, cropHorizontal);
    draw->AddImageRounded(id, min, max, uv0, uv1, tint, rounding);
}

void ImageCoverRounded(ImDrawList* draw, int index, ImVec2 min, ImVec2 max, float rounding,
                       ImU32 tint) {
    if (!HasBackgroundTexture(index)) return;
    const auto& texture = gBackgroundTextures[index];
    ImageCoverRoundedTexture(draw, texture.id, texture.width, texture.height, min, max,
                             rounding, tint);
}

// 完整显示整张图（不裁切、不拉伸）；比例不一致时用底色补齐
void ImageContainRounded(ImDrawList* draw, int index, ImVec2 min, ImVec2 max, float rounding,
                         ImU32 tint, ImU32 backdrop) {
    if (!HasBackgroundTexture(index)) return;
    const auto& texture = gBackgroundTextures[index];
    const float targetAspect =
        static_cast<float>(max.x - min.x) / std::max(1.0f, max.y - min.y);
    const float imageAspect =
        static_cast<float>(texture.width) / static_cast<float>(std::max(1, texture.height));
    ImVec2 fitMin = min;
    ImVec2 fitMax = max;
    if (imageAspect > targetAspect) {
        const float h = (max.x - min.x) / imageAspect;
        fitMin.y = min.y + (max.y - min.y - h) * 0.5f;
        fitMax.y = fitMin.y + h;
    } else {
        const float w = (max.y - min.y) * imageAspect;
        fitMin.x = min.x + (max.x - min.x - w) * 0.5f;
        fitMax.x = fitMin.x + w;
    }
    draw->AddRectFilled(min, max, backdrop, rounding);
    draw->AddImageRounded(texture.id, fitMin, fitMax, V(0, 0), V(1, 1), tint, rounding);
}

// ---------------- 控件 ----------------
bool Toggle(ImDrawList* draw, const char* id, float x, float y, bool value, const char* label,
            const char* detail) {
    const ImVec2 min = P(x, y);
    const ImVec2 max = P(x + 42, y + 24);
    bool hovered = false;
    bool active = false;
    if (ButtonState(id, min, max, &hovered, &active)) {
        value = !value;
        FxClickPulse(id);
    }
    const float slider = SmoothTo(id, value ? 1.0f : 0.0f, 18.0f);
    GlassSwitch(draw, min, max, slider, hovered, active);
    FxDrawRipple(draw, id, 28.0f, 1.0f);
    if (label) {
        Text(draw, gUiFont, 10.3f, P(x, y - 25), C_TEXT_SOFT, label);
    }
    if (detail) {
        Text(draw, gUiFont, 7.4f, P(x, y + 30), C_MUTED, detail);
    }
    return value;
}

float Slider(ImDrawList* draw, const char* id, float x, float y, float width, float value,
             float minValue, float maxValue, const char* label, const char* suffix,
             int precision) {
    const ImVec2 hitMin = P(x, y - 9);
    const ImVec2 hitMax = P(x + width, y + 16);
    if (gMenuInputEnabled) {
        ImGui::SetCursorScreenPos(hitMin);
        ImGui::InvisibleButton(id, V(hitMax.x - hitMin.x, hitMax.y - hitMin.y));
        if (ImGui::IsItemActive()) {
            const float ratio =
                std::clamp((ImGui::GetIO().MousePos.x - hitMin.x) / D(width), 0.0f, 1.0f);
            value = minValue + (maxValue - minValue) * ratio;
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            FxClickPulse(id);
        }
    }
    const float ratio = std::clamp((value - minValue) / (maxValue - minValue), 0.0f, 1.0f);
    char display[48];
    if (std::strcmp(suffix, "%%") == 0) {
        std::snprintf(display, sizeof(display), "%d%%",
                      static_cast<int>(std::round(value * 100.0f)));
    } else if (precision > 0) {
        std::snprintf(display, sizeof(display), "%.*f %s", precision, value, suffix);
    } else {
        std::snprintf(display, sizeof(display), "%d %s",
                      static_cast<int>(std::round(value)), suffix);
    }

    Text(draw, gUiFont, 9.2f, P(x, y - 25), C_TEXT_SOFT, label);

    // 右侧数值胶囊（液态玻璃小药丸）
    const ImVec2 valueSize = TextSize(gUiFont, 8.8f, display);
    const float pillW = valueSize.x + D(16.0f);
    const float pillH = D(20.0f);
    const float pillRight = P(x + width, 0).x;
    const float pillX = pillRight - pillW;
    const float pillY = P(0, y - 29).y;
    const ImVec2 pmn(pillX, pillY);
    const ImVec2 pmx(pillRight, pillY + pillH);
    GlassFill(draw, pmn, pmx, pillH * 0.5f, Alpha(gAccent, 0.20f), Alpha(gAccent, 0.10f));
    draw->AddRect(pmn, pmx, Alpha(gAccent2, 0.34f), pillH * 0.5f, 0, std::max(1.0f, D(0.8f)));
    draw->AddLine(V(pmn.x + pillH * 0.35f, pmn.y + D(1.3f)),
                  V(pmx.x - pillH * 0.35f, pmn.y + D(1.3f)), IM_COL32(255, 255, 255, 86),
                  std::max(1.0f, D(0.9f)));
    TextC(draw, gUiFont, 8.8f, V((pmn.x + pmx.x) * 0.5f, (pmn.y + pmx.y) * 0.5f),
          NeoSkin() ? C_TEXT : gAccent, display);

    // 轨道
    const float trackH = 8.0f;
    const ImVec2 tmn = P(x, y);
    const ImVec2 tmx = P(x + width, y + trackH);
    const float tr = D(trackH * 0.5f);
    const bool neo = NeoSkin();
    GlassBlockShadow(draw, tmn, tmx, tr, 2.0f, 1.0f, neo ? 0.28f : 0.12f);
    GlassFill(draw, tmn, tmx, tr,
              neo ? IM_COL32(255, 255, 255, 26) : IM_COL32(96, 116, 146, 52),
              neo ? IM_COL32(255, 255, 255, 10) : IM_COL32(96, 116, 146, 26));
    draw->AddRect(tmn, tmx, neo ? IM_COL32(255, 255, 255, 30) : Alpha(C_BORDER, 1.1f), tr, 0,
                  std::max(1.0f, D(0.75f)));
    draw->AddLine(V(tmn.x + tr, tmn.y + D(1.2f)), V(tmx.x - tr, tmn.y + D(1.2f)),
                  IM_COL32(0, 6, 16, 42), std::max(1.0f, D(0.8f)));

    if (ratio > 0.002f) {
        const ImVec2 fmx = P(x + std::max(width * ratio, 7.0f), y + trackH);
        const ImU32 fTop = MixColor(gAccent, IM_COL32_WHITE, 0.34f);
        const ImU32 fBot = MixColor(gAccent, gAccent2, 0.42f);
        GlassFill(draw, tmn, fmx, tr, fTop, fBot);
        draw->AddRect(V(tmn.x - D(1.0f), tmn.y - D(1.0f)), V(fmx.x + D(1.0f), fmx.y + D(1.0f)),
                      Alpha(gAccent2, 0.22f), tr + D(1.0f), 0, std::max(1.2f, D(1.4f)));
        draw->AddLine(V(tmn.x + tr * 0.8f, tmn.y + D(1.35f)), V(fmx.x - tr * 0.6f, tmn.y + D(1.35f)),
                      IM_COL32(255, 255, 255, 118), std::max(1.0f, D(1.0f)));
    }

    // 玻璃圆钮
    const ImVec2 knob = P(x + width * ratio, y + trackH * 0.5f);
    const float kr = D(10.2f);
    draw->AddCircleFilled(V(knob.x, knob.y + D(2.0f)), kr + D(1.6f), IM_COL32(0, 5, 14, 92), 30);
    draw->AddCircleFilled(knob, kr, IM_COL32(250, 252, 255, 255), 32);
    draw->AddCircle(knob, kr, IM_COL32(255, 255, 255, 245), 32, std::max(1.0f, D(0.9f)));
    draw->AddCircleFilled(V(knob.x - kr * 0.28f, knob.y - kr * 0.30f), kr * 0.30f,
                          IM_COL32(255, 255, 255, 255), 14);
    draw->AddCircle(knob, kr - D(1.2f), Alpha(gAccent, 0.16f), 30, std::max(1.0f, D(0.8f)));
    FxDrawRipple(draw, id, 34.0f, 0.9f);
    return value;
}

void Segment(ImDrawList* draw, const char* id, float x, float y, float width,
             const char* const* items, int count, int* selected) {
    const bool neo = NeoSkin();
    const float h = 32.0f;
    const ImVec2 cmn = P(x, y);
    const ImVec2 cmx = P(x + width, y + h);
    const float cr = D(h * 0.5f);
    GlassBlockShadow(draw, cmn, cmx, cr, 3.0f, 2.0f, neo ? 0.32f : 0.12f);
    GlassFill(draw, cmn, cmx, cr,
              neo ? IM_COL32(255, 255, 255, 22) : IM_COL32(96, 116, 146, 46),
              neo ? IM_COL32(255, 255, 255, 8) : IM_COL32(96, 116, 146, 22));
    draw->AddRect(cmn, cmx, neo ? IM_COL32(255, 255, 255, 34) : Alpha(C_BORDER, 1.1f), cr, 0,
                  std::max(1.0f, D(0.8f)));
    draw->AddLine(V(cmn.x + cr, cmn.y + D(1.3f)), V(cmx.x - cr, cmn.y + D(1.3f)),
                  IM_COL32(255, 255, 255, 46), std::max(1.0f, D(0.85f)));

    const float pad = 3.0f;
    const float gap = 2.0f;
    const float cellW = (width - pad * 2.0f - gap * (count - 1)) / std::max(1, count);
    for (int i = 0; i < count; ++i) {
        char buttonId[64];
        std::snprintf(buttonId, sizeof(buttonId), "%s_%d", id, i);
        const float bx = x + pad + i * (cellW + gap);
        bool hovered = false;
        bool active = false;
        const ImVec2 bmn = P(bx, y + pad);
        const ImVec2 bmx = P(bx + cellW, y + h - pad);
        if (ButtonState(buttonId, bmn, bmx, &hovered, &active)) {
            *selected = i;
            FxClickPulse(buttonId);
        }
        if (*selected == i) {
            const float br = (bmx.y - bmn.y) * 0.5f;
            GlassBlockShadow(draw, bmn, bmx, br, 2.6f, 1.6f, neo ? 0.38f : 0.24f);
            GlassFill(draw, bmn, bmx, br, IM_COL32(255, 255, 255, 246),
                      IM_COL32(219, 231, 246, 240));
            draw->AddRect(bmn, bmx, IM_COL32(255, 255, 255, 250), br, 0,
                          std::max(1.0f, D(0.9f)));
            draw->AddLine(V(bmn.x + br * 0.7f, bmn.y + D(1.4f)),
                          V(bmx.x - br * 0.7f, bmn.y + D(1.4f)),
                          IM_COL32(255, 255, 255, 255), std::max(1.0f, D(1.1f)));
            TextC(draw, gUiFont, 8.4f, V((bmn.x + bmx.x) * 0.5f, (bmn.y + bmx.y) * 0.5f),
                  IM_COL32(12, 26, 46, 255), items[i]);
        } else {
            if (hovered || active) {
                GlassFill(draw, bmn, bmx, (bmx.y - bmn.y) * 0.5f,
                          IM_COL32(255, 255, 255, 28), IM_COL32(255, 255, 255, 10));
            }
            TextC(draw, gUiFont, 8.2f, V((bmn.x + bmx.x) * 0.5f, (bmn.y + bmx.y) * 0.5f),
                  Alpha(C_TEXT_SOFT, 0.88f), items[i]);
        }
    }
}

bool TextButton(ImDrawList* draw, const char* id, float x, float y, float w, float h,
                const char* text, bool emphasized) {
    bool hovered = false;
    bool active = false;
    const bool clicked = ButtonState(id, P(x, y), P(x + w, y + h), &hovered, &active);
    if (clicked) {
        FxClickPulse(id);
    }
    const bool destructive = text && std::strstr(text, "退出") != nullptr;
    const ImVec2 mn = P(x, y);
    const ImVec2 mx = P(x + w, y + h);
    const float r = (mx.y - mn.y) * 0.5f;
    const bool neo = NeoSkin();
    const float hoverBoost = active ? 1.0f : (hovered ? 0.6f : 0.0f);

    GlassBlockShadow(draw, mn, mx, r, 3.2f, 2.2f,
                     (destructive ? 0.26f : (emphasized ? 0.42f : 0.20f)) * (1.0f + 0.35f * hoverBoost));

    if (emphasized && !destructive) {
        const ImU32 base = MixColor(gAccent, IM_COL32(8, 30, 62, 255), neo ? 0.42f : 0.12f);
        const ImU32 top = MixColor(base, IM_COL32_WHITE, 0.22f + 0.12f * hoverBoost);
        const ImU32 bottom = MixColor(base, IM_COL32(4, 18, 40, 255), 0.25f);
        GlassFill(draw, mn, mx, r, Alpha(top, 242), Alpha(bottom, 236));
        draw->AddRect(V(mn.x - D(1.2f), mn.y - D(1.2f)), V(mx.x + D(1.2f), mx.y + D(1.2f)),
                      Alpha(gAccent2, 0.34f + 0.20f * hoverBoost), r + D(1.2f), 0,
                      std::max(1.0f, D(1.4f)));
        GlassRim(draw, mn, mx, r, 1.15f, false);
        draw->AddLine(V(mn.x + r * 0.9f, mn.y + D(1.6f)), V(mx.x - r * 0.9f, mn.y + D(1.6f)),
                      IM_COL32(255, 255, 255, 150), std::max(1.0f, D(1.25f)));
        TextC(draw, gUiFont, 8.8f, V((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f),
              IM_COL32(250, 253, 255, 255), text);
    } else {
        const ImU32 tint = destructive ? IM_COL32(255, 92, 122, 255)
                                       : (neo ? gAccent : gAccent);
        const ImU32 baseTop = IM_COL32(255, 255, 255, static_cast<int>(18 + 22 * hoverBoost));
        const ImU32 baseBot = IM_COL32(255, 255, 255, static_cast<int>(8 + 10 * hoverBoost));
        const ImU32 cTop = MixColor(baseTop, tint, destructive ? 0.24f : 0.06f + 0.05f * hoverBoost);
        const ImU32 cBot = MixColor(baseBot, tint, destructive ? 0.18f : 0.03f);
        GlassFill(draw, mn, mx, r, cTop, cBot);
        draw->AddRect(mn, mx, destructive ? Alpha(IM_COL32(255, 110, 135, 255), 0.34f + 0.22f * hoverBoost)
                                          : IM_COL32(255, 255, 255, static_cast<int>(42 + 34 * hoverBoost)),
                      r, 0, std::max(1.0f, D(0.85f)));
        draw->AddLine(V(mn.x + r * 0.85f, mn.y + D(1.35f)), V(mx.x - r * 0.85f, mn.y + D(1.35f)),
                      IM_COL32(255, 255, 255, 104), std::max(1.0f, D(1.0f)));
        TextC(draw, gUiFont, 8.6f, V((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f),
              destructive ? IM_COL32(255, 205, 214, 255) : C_TEXT_SOFT, text);
    }
    FxDrawRipple(draw, id, std::min(w, h) * 0.9f, 1.0f);
    return clicked;
}

void ToggleRow(ImDrawList* draw, const char* id, float x, float y, float w, const char* label,
               bool* value, const char* detail) {
    const ImVec2 rmn = P(x - 6, y - 2);
    const ImVec2 rmx = P(x + w - 2, y + 30);
    const float rr = D(12.0f);
    GlassFill(draw, rmn, rmx, rr, IM_COL32(255, 255, 255, 16), IM_COL32(255, 255, 255, 6));
    draw->AddRect(rmn, rmx, IM_COL32(255, 255, 255, 26), rr, 0, std::max(1.0f, D(0.75f)));
    draw->AddLine(V(rmn.x + rr, rmn.y + D(1.2f)), V(rmx.x - rr, rmn.y + D(1.2f)),
                  IM_COL32(255, 255, 255, 42), std::max(1.0f, D(0.8f)));

    if (detail) {
        TextCenterY(draw, gUiFont, 9.2f, x, y + 8.0f, C_TEXT_SOFT, label);
        TextCenterY(draw, gUiFont, 7.1f, x, y + 23.0f, C_MUTED, detail);
    } else {
        TextCenterY(draw, gUiFont, 9.2f, x, y + 14.0f, C_TEXT_SOFT, label);
    }
    *value = Toggle(draw, id, x + w - 48, y + 2, *value);
}

void ToggleCell(ImDrawList* draw, const char* id, float x, float y, float w, const char* label,
                bool* value) {
    const ImVec2 mn = P(x - 5, y - 1);
    const ImVec2 mx = P(x + w - 3, y + 29);
    const float rr = D(12.0f);
    bool hovered = false;
    bool active = false;
    if (ButtonState(id, mn, mx, &hovered, &active)) {
        *value = !*value;
        FxClickPulse(id);
    }
    GlassBlockShadow(draw, mn, mx, rr, 2.0f, 1.2f, hovered || active ? 0.22f : 0.12f);
    ImU32 top = IM_COL32(255, 255, 255, hovered || active ? 34 : 16);
    ImU32 bottom = IM_COL32(255, 255, 255, hovered || active ? 15 : 5);
    if (*value) {
        top = MixColor(top, Alpha(gAccent, 1.0f), 0.16f);
        bottom = MixColor(bottom, Alpha(gAccent, 1.0f), 0.11f);
    }
    GlassFill(draw, mn, mx, rr, top, bottom);
    draw->AddRect(mn, mx, *value ? Alpha(gAccent2, hovered ? 0.48f : 0.34f)
                                 : IM_COL32(255, 255, 255, hovered || active ? 56 : 24),
                  rr, 0, std::max(1.0f, D(0.8f)));
    draw->AddLine(V(mn.x + rr, mn.y + D(1.25f)), V(mx.x - rr, mn.y + D(1.25f)),
                  IM_COL32(255, 255, 255, 52), std::max(1.0f, D(0.85f)));

    TextCenterY(draw, gUiFont, 8.8f, x, y + 14.5f, *value ? C_TEXT : C_TEXT_SOFT, label);
    const float switchX = x + w - 53.0f;
    const ImVec2 smn = P(switchX, y + 2);
    const ImVec2 smx = P(switchX + 42, y + 26);
    const float slider = SmoothTo(id, *value ? 1.0f : 0.0f, 18.0f);
    GlassSwitch(draw, smn, smx, slider, hovered, active);
    FxDrawRipple(draw, id, w * 0.55f, 0.9f);
}

void ColorRow(ImDrawList* draw, const char* id, float x, float y, float w, const char* label,
              float col[4]) {
    TextCenterY(draw, gUiFont, 8.4f, x, y + 9.0f, C_TEXT_SOFT, label);
    static const ImU32 presets[] = {
        IM_COL32(255, 255, 255, 255), IM_COL32(255, 78, 78, 255),
        IM_COL32(84, 232, 142, 255),  IM_COL32(255, 206, 84, 255),
        IM_COL32(84, 208, 255, 255),  IM_COL32(226, 120, 255, 255),
        IM_COL32(255, 146, 64, 255),  IM_COL32(120, 150, 255, 255),
    };
    const float swatch = 15.0f;
    const float gap = 19.0f;
    const float startX = x + w - gap * 8 + 6.0f;
    for (int i = 0; i < 8; ++i) {
        const float cx = startX + i * gap;
        const float cy = y + swatch * 0.5f;
        char sid[64];
        std::snprintf(sid, sizeof(sid), "%s_sw%d", id, i);
        bool hovered = false;
        bool active = false;
        if (ButtonState(sid, P(cx - swatch * 0.5f, y), P(cx + swatch * 0.5f, y + swatch),
                        &hovered, &active)) {
            col[0] = ((presets[i] >> IM_COL32_R_SHIFT) & 0xFFu) / 255.0f;
            col[1] = ((presets[i] >> IM_COL32_G_SHIFT) & 0xFFu) / 255.0f;
            col[2] = ((presets[i] >> IM_COL32_B_SHIFT) & 0xFFu) / 255.0f;
            col[3] = 1.0f;
            FxClickPulse(sid);
            FxDrawRipple(draw, sid, swatch * 1.6f, 1.0f);
        }
        const ImVec2 center = P(cx, cy);
        const float r = D(swatch * 0.5f);
        const float rOuter = D(9.2f);
        const bool selected =
            std::abs((static_cast<int>(col[0] * 255.0f) & 0xFF) - static_cast<int>((presets[i] >> 16) & 0xFF)) < 8 &&
            std::abs((static_cast<int>(col[1] * 255.0f) & 0xFF) - static_cast<int>((presets[i] >> 8) & 0xFF)) < 8 &&
            std::abs((static_cast<int>(col[2] * 255.0f) & 0xFF) - static_cast<int>(presets[i] & 0xFF)) < 8;
        if (hovered || active) {
            draw->AddCircleFilled(center, rOuter + D(2.0f), IM_COL32(255, 255, 255, 32), 24);
        }
        GlassBlockShadow(draw, V(center.x - rOuter, center.y - rOuter),
                         V(center.x + rOuter, center.y + rOuter), rOuter, 1.6f, 1.2f, 0.30f);
        draw->AddCircleFilled(center, rOuter, IM_COL32(255, 255, 255, 26), 24);
        draw->AddCircle(center, rOuter, IM_COL32(255, 255, 255, selected ? 210 : 92), 24,
                        std::max(1.0f, D(selected ? 1.25f : 0.8f)));
        draw->AddCircleFilled(center, r * 0.80f, presets[i], 24);
        draw->AddCircleFilled(V(center.x - r * 0.22f, center.y - r * 0.26f), r * 0.22f,
                              IM_COL32(255, 255, 255, 150), 12);
        if (selected) {
            draw->AddCircle(center, rOuter + D(1.4f), Alpha(gAccent2, 0.78f), 24,
                            std::max(1.0f, D(1.2f)));
        }
    }
}

void LabelRow(ImDrawList* draw, float x, float y, const char* label, const char* value,
              ImU32 valueColor) {
    TextCenterY(draw, gUiFont, 8.6f, x, y, C_MUTED, label);
    TextR(draw, gUiFont, 8.6f, x + 176, y - 5.0f, valueColor, value);
}

void Chip(ImDrawList* draw, float x, float y, const char* text, ImU32 fill, ImU32 textColor) {
    const ImVec2 size = TextSize(gUiFont, 7.6f, text);
    const float w = size.x / gScale + 18.0f;
    const float h = 20.0f;
    draw->AddRectFilled(P(x, y), P(x + w, y + h), fill, D(h * 0.5f));
    TextCenterY(draw, gUiFont, 7.6f, x + 9.0f, y + h * 0.5f, textColor, text);
}

void ShowToast(const char* text) {
    std::snprintf(gState.toast, sizeof(gState.toast), "%s", text);
    gState.toastTime = 2.0f;
}

// ---------------- 背景 / 面板 ----------------
void DrawBackground(ImDrawList* draw, int screenW, int screenH) {
    const ImVec2 panelCenter(gPanelX + gPanelW * 0.5f, gPanelY + gPanelH * 0.5f);
    if (NeoSkin()) {
#ifndef LSAETHER_WHITE_BG
        // 全屏暗场：菜单打开时压暗游戏画面，让全息面板更“亮”
        draw->AddRectFilled(V(0.0f, 0.0f),
                            V(static_cast<float>(screenW), static_cast<float>(screenH)),
                            IM_COL32(2, 4, 10, 122), 0);
#endif
    }
    const float haloStrength = NeoSkin() ? 2.4f : 1.0f;
    for (int i = 16; i >= 1; --i) {
        draw->AddCircleFilled(panelCenter, gPanelW * (0.24f + i * 0.025f),
                              Alpha(gAccent, 0.008f * haloStrength), 80);
    }
    const float motionTime = gState.motion ? gTime : 0.0f;
    for (int i = 0; i < 28; ++i) {
        const float seed = static_cast<float>(i * 37 + 11);
        const float x = gPanelX + std::fmod(seed * 83.1f + motionTime * (7.0f + i * 0.25f),
                                            std::max(1.0f, gPanelW));
        const float y = gPanelY + std::fmod(seed * 41.7f + motionTime * (3.0f + i * 0.18f),
                                            std::max(1.0f, gPanelH));
        const float radius = D(0.7f + (i % 4) * 0.38f);
        const float alpha = (0.10f + (i % 5) * 0.025f) * gState.atmosphere;
        draw->AddCircleFilled(V(x, y), radius, Alpha(i % 3 == 0 ? gAccent : C_TEXT_SOFT, alpha),
                              8);
    }
}

void DrawPanelFrame(ImDrawList* draw) {
    const bool neo = NeoSkin();
    const ImVec2 min = P(0, 0);
    const ImVec2 max = P(gBaseW, gBaseH);
    const float radius = D(neo ? 34.0f : 30.0f);
    const float opacity = std::clamp(gState.menuOpacity, 0.35f, 1.0f);

    // 面板外侧暗场：让菜单从游戏画面里浮出来（全息皮肤）
    if (neo) {
        FxScreenVignette(draw, min, max, radius, 1.0f);
    }

    if (HasBackgroundTexture(gState.theme)) {
        const float imgAlpha = neo ? (0.50f + opacity * 0.30f) : (0.50f + opacity * 0.50f);
        ImageCoverRounded(draw, gState.theme, min, max, radius,
                          Alpha(IM_COL32_WHITE, imgAlpha));
        if (neo) {
            // 玻璃折射：把同一张图放大 6% 再叠一层，做出毛玻璃后面的“水感”
            const auto& texture = gBackgroundTextures[gState.theme];
            const float zoomX = (max.x - min.x) * 0.03f;
            const float zoomY = (max.y - min.y) * 0.03f;
            draw->PushClipRect(min, max, true);
            draw->AddImageRounded(texture.id, V(min.x - zoomX, min.y - zoomY),
                                  V(max.x + zoomX, max.y + zoomY), V(0.02f, 0.02f),
                                  V(0.98f, 0.98f), Alpha(IM_COL32_WHITE, 0.10f + opacity * 0.16f),
                                  radius);
            draw->PopClipRect();
        }
        const float washTop = neo ? (0.28f + opacity * 0.18f)
                                  : (84.0f + opacity * 70.0f) / 255.0f;
        const float washBottom = neo ? (0.34f + opacity * 0.20f)
                                     : (76.0f + opacity * 64.0f) / 255.0f;
        RoundedGradient(draw, min, max, radius, Alpha(C_GLASS_TOP, washTop),
                        Alpha(C_GLASS_BOTTOM, washBottom));
    } else {
        RoundedGradient(draw, min, max, radius, Alpha(C_PANEL_TOP, gState.menuOpacity),
                        Alpha(C_PANEL_BOTTOM, gState.menuOpacity));
    }

    draw->PushClipRect(min, max, true);

    if (neo) {
        // 顶部压暗（圆角内淡出，不会把四角盖成直角）
        FxRoundedFade(draw, min, max, radius, IM_COL32(4, 7, 16, 176), D(150.0f));
        // 全息对角光泽：左上偏青、右下偏紫（同样按圆角裁）
        FxRoundedQuadGradient(draw, min, max, radius, IM_COL32(120, 255, 205, 26),
                              IM_COL32(190, 255, 226, 14), IM_COL32(150, 255, 212, 30),
                              IM_COL32(60, 220, 170, 10));
        // 极光底噪 + 上浮粒子
        FxAurora(draw, min, max, 1.0f);
        FxParticles(draw, min, max, 1.0f);
        // 顶部柔光
        draw->AddCircleFilled(V(max.x - D(18), min.y + D(8)), D(420), Alpha(gAccent, 0.013f), 64);
        draw->AddCircleFilled(V(min.x + D(140), max.y - D(60)), D(360), Alpha(gAccent2, 0.016f),
                              64);
    } else {
        for (int i = 12; i >= 1; --i) {
            draw->AddCircleFilled(V(max.x - D(18), min.y + D(8)), D(i * 35),
                                  Alpha(gAccent, 0.004f + i * 0.0007f), 64);
        }
        draw->AddCircleFilled(V(min.x + D(130), max.y - D(78)), D(92), Alpha(gAccent2, 0.022f),
                              64);
    }

    if (gState.grid) {
        const float gridStep = neo ? 34.0f : 36.0f;
        for (float x = 36; x < gBaseW - 24; x += gridStep) {
            draw->AddLine(P(x, 47), P(x, gBaseH - 1), C_GRID_LINE, std::max(1.0f, D(0.5f)));
        }
        for (float y = 66; y < gBaseH; y += (neo ? 30.0f : 32.0f)) {
            draw->AddLine(P(24, y), P(gBaseW - 24, y), C_GRID_LINE, std::max(1.0f, D(0.5f)));
        }
    }
    if (gState.scanlines) {
        for (float y = 48; y < gBaseH; y += (neo ? 3.0f : 4.0f)) {
            draw->AddLine(P(radius, y), P(gBaseW - radius, y), C_SCAN_LINE,
                          std::max(1.0f, D(0.4f)));
        }
    }

    if (neo) {
        FxScanBand(draw, min, max, 1.0f);
    }

    draw->PopClipRect();

    if (neo) {
        // 四角柔光：沿圆角画一段弧形高光，替代原来生硬的 HUD 直角
        {
            const ImVec2 center[4] = {
                V(min.x + radius, min.y + radius), V(max.x - radius, min.y + radius),
                V(max.x - radius, max.y - radius), V(min.x + radius, max.y - radius)};
            const float from[4] = {3.14159265f, -1.57079633f, 0.0f, 1.57079633f};
            for (int c = 0; c < 4; ++c) {
                draw->PathClear();
                draw->PathArcTo(center[c], radius - D(1.0f), from[c], from[c] + 1.57079633f, 20);
                draw->PathStroke(Alpha(gAccent2, 0.16f), 0, std::max(1.0f, D(5.0f)));
                draw->PathClear();
                draw->PathArcTo(center[c], radius - D(1.0f), from[c], from[c] + 1.57079633f, 20);
                draw->PathStroke(Alpha(IM_COL32(232, 248, 255, 255), 0.30f), 0,
                                 std::max(1.0f, D(1.1f)));
            }
        }
        FxNeonBorder(draw, min, max, radius, 1.0f);
        draw->AddLine(P(36, 1), P(gBaseW * 0.30f, 1), Alpha(gAccent, 0.92f), D(2));
        draw->AddLine(P(gBaseW * 0.30f, 1), P(gBaseW * 0.30f + 52, 1), Alpha(gAccent, 0.0f),
                      D(2));
        draw->AddLine(P(gBaseW - 36, gBaseH - 1), P(gBaseW * 0.72f, gBaseH - 1),
                      Alpha(gAccent2, 0.55f), D(1.4f));
    } else {
        draw->AddRect(min, max, Alpha(C_BORDER, 1.2f), radius, 0, std::max(1.0f, D(0.9f)));
        draw->AddLine(P(30, 0), P(gBaseW * 0.38f, 0), gAccent, D(2));
        draw->AddLine(P(gBaseW * 0.38f, 0), P(gBaseW * 0.38f + 38, 0), Alpha(gAccent, 0.0f),
                      D(2));
    }
}

static void DrawThreeColorOrbs(ImDrawList* draw) {
    const ImU32 colors[] = {
        IM_COL32(255, 73, 92, 255),
        IM_COL32(255, 196, 64, 255),
        IM_COL32(74, 218, 144, 255),
    };
    const float centers[] = {31.0f, 47.0f, 63.0f};
    const float pulseTime = gState.motion ? gTime : 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float pulse = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(pulseTime * 2.2f + i * 1.7f));
        const ImVec2 center = P(centers[i], 82.0f);
        draw->AddCircleFilled(center, D(8.0f), Alpha(colors[i], 0.12f + pulse * 0.10f), 24);
        draw->AddCircleFilled(center, D(5.2f), colors[i], 24);
        draw->AddCircle(center, D(5.8f), Alpha(IM_COL32_WHITE, 0.72f), 24,
                        std::max(1.0f, D(0.7f)));
    }
}

static void NavIcon(ImDrawList* draw, int index, ImVec2 center, float size, ImU32 color) {
    const float thickness = std::max(1.1f, D(1.25f));
    switch (index) {
        case 0:  // 视觉：眼睛
            draw->PathLineTo(V(center.x - size, center.y));
            draw->PathBezierCubicCurveTo(V(center.x - size * 0.38f, center.y - size * 0.78f),
                                         V(center.x + size * 0.38f, center.y - size * 0.78f),
                                         V(center.x + size, center.y));
            draw->PathBezierCubicCurveTo(V(center.x + size * 0.38f, center.y + size * 0.78f),
                                         V(center.x - size * 0.38f, center.y + size * 0.78f),
                                         V(center.x - size, center.y));
            draw->PathStroke(color, 0, thickness);
            draw->AddCircleFilled(center, size * 0.23f, color, 18);
            break;
        case 1:  // 设置：齿轮
            draw->AddCircle(center, size * 0.42f, color, 24, thickness);
            draw->AddCircle(center, size * 0.13f, color, 12, thickness);
            for (int i = 0; i < 8; ++i) {
                const float angle = i * 3.14159265f / 4.0f;
                draw->AddLine(V(center.x + std::cos(angle) * size * 0.62f,
                                center.y + std::sin(angle) * size * 0.62f),
                              V(center.x + std::cos(angle) * size,
                                center.y + std::sin(angle) * size),
                              color, thickness);
            }
            break;
        default:  // 主题：三色点
            draw->AddCircleFilled(V(center.x - size * 0.45f, center.y + size * 0.2f),
                                  size * 0.30f, Alpha(gAccent, 0.9f), 16);
            draw->AddCircleFilled(V(center.x + size * 0.35f, center.y - size * 0.35f),
                                  size * 0.26f, Alpha(gAccent2, 0.9f), 16);
            draw->AddCircleFilled(V(center.x + size * 0.4f, center.y + size * 0.42f),
                                  size * 0.22f, Alpha(C_AMBER, 0.9f), 16);
            break;
    }
}

void DrawSidebar(ImDrawList* draw, float w) {
    const float sideW = 198.0f;
    const ImVec2 min = P(0, 0);
    const ImVec2 max = P(sideW, gBaseH);
    const float chromeAlpha = 0.72f + 0.28f * std::clamp(gState.menuOpacity, 0.35f, 1.0f);
    RoundedGradient(draw, min, max, D(NeoSkin() ? 26.0f : 30.0f),
                    Alpha(C_SIDEBAR_TOP, chromeAlpha), Alpha(C_SIDEBAR_BOTTOM, chromeAlpha),
                    NeoSkin() ? Alpha(gAccent, 0.15f) : 0,
                    NeoSkin() ? C_INNER_HL : 0);
    // 左侧霓虹竖条（全息皮肤带外发光）
    draw->AddLine(P(1.5f, 22), P(1.5f, gBaseH - 22), Alpha(gAccent, 0.88f), D(2.0f));
    if (NeoSkin()) {
        draw->AddLine(P(1.5f, 22), P(1.5f, gBaseH - 22), Alpha(gAccent2, 0.20f), D(7.0f));
    }
    draw->AddLine(P(sideW, 48), P(sideW, gBaseH - 18), Alpha(C_BORDER, 0.8f), D(0.8f));

    const ImVec2 logoMin = P(21, 25);
    const ImVec2 logoMax = P(65, 69);
    if (gLogoTexture != 0 && gLogoWidth > 0 && gLogoHeight > 0) {
        GlassBlockShadow(draw, logoMin, logoMax, D(14.0f), 4.0f, 3.0f, 0.34f);
        ImageCoverRoundedTexture(draw, gLogoTexture, gLogoWidth, gLogoHeight, logoMin, logoMax,
                                 D(14), IM_COL32_WHITE);
        GlassSheen(draw, logoMin, logoMax, D(14), 0.75f);
        GlassRim(draw, logoMin, logoMax, D(14), NeoSkin() ? 1.0f : 0.8f, NeoSkin());
    } else {
        draw->AddRectFilled(logoMin, logoMax, Alpha(gAccent, 0.20f), D(12));
        draw->AddRect(logoMin, logoMax, Alpha(gAccent, 0.70f), D(12), 0, D(1));
        const ImVec2 logoCenter((logoMin.x + logoMax.x) * 0.5f,
                                (logoMin.y + logoMax.y) * 0.5f);
        draw->AddCircle(logoCenter, D(9), gAccent, 24, D(1.2f));
        draw->AddCircleFilled(logoCenter, D(2), gAccent, 14);
    }
    DrawThreeColorOrbs(draw);

    if (NeoSkin()) {
        FxTextGlow(draw, gDisplayFont, 18.0f, P(76, 22), IM_COL32(242, 251, 255, 255), gAccent2,
                   0.85f, "AETHER");
        Text(draw, gUiFont, 6.8f, P(77, 60), Alpha(gAccent2, 0.86f), "LS KERNEL EDITION");
        Text(draw, gUiFont, 7.5f, P(22, 108), C_MUTED, "NAVIGATION");
    } else {
        Text(draw, gDisplayFont, 18.0f, P(76, 22), C_TEXT, "AETHER");
        Text(draw, gUiFont, 6.8f, P(77, 60), C_MUTED, "LS KERNEL EDITION");
        Text(draw, gUiFont, 7.5f, P(22, 108), C_MUTED, "NAVIGATION");
    }

    const float navTop = 136.0f;
    const float itemH = 56.0f;
    const float pillY = navTop + gNavPosition * itemH;
    {
        const ImVec2 pmn = P(12, pillY);
        const ImVec2 pmx = P(sideW - 12, pillY + itemH);
        const float pr = D(17.0f);
        GlassBlockShadow(draw, pmn, pmx, pr, 4.0f, 2.6f, NeoSkin() ? 0.32f : 0.16f);
        GlassFill(draw, pmn, pmx, pr,
                  NeoSkin() ? IM_COL32(255, 255, 255, 50) : IM_COL32(255, 255, 255, 188),
                  MixColor(NeoSkin() ? IM_COL32(255, 255, 255, 14) : IM_COL32(238, 244, 252, 168),
                           Alpha(gAccent, 1.0f), 0.08f));
        GlassSheen(draw, pmn, pmx, pr, 0.85f);
        GlassRim(draw, pmn, pmx, pr, 1.0f, NeoSkin());
        // 左侧强调玻璃小竖条
        const ImVec2 bmn = P(21, pillY + 15);
        const ImVec2 bmx = P(25, pillY + itemH - 15);
        draw->AddRectFilled(V(bmn.x - D(1.6f), bmn.y - D(1.6f)), V(bmx.x + D(1.6f), bmx.y + D(1.6f)),
                            Alpha(gAccent2, 0.24f), D(4));
        GlassFill(draw, bmn, bmx, (bmx.x - bmn.x) * 0.5f, MixColor(gAccent2, IM_COL32_WHITE, 0.35f), gAccent);
    }

    for (int i = 0; i < kPageCount; ++i) {
        const float y = navTop + i * itemH;
        char id[40];
        std::snprintf(id, sizeof(id), "##nav_%d", i);
        bool hovered = false;
        bool active = false;
        if (ButtonState(id, P(12, y), P(sideW - 12, y + itemH), &hovered, &active)) {
            const int previousPage = gState.page;
            gState.page = i;
            gPageReveal = 0.0f;
            gState.toastTime = 0.0f;
            FxClickPulse(id);
            if (previousPage != i) {
                // 翻页时整块菜单甩一下，制造 3D 旋转的观感
                Fx3DPageSwing(i > previousPage ? 1.0f : -1.0f);
            }
        }
        if (hovered && i != gState.page) {
            const ImVec2 hmn = P(12, y);
            const ImVec2 hmx = P(sideW - 12, y + itemH);
            GlassFill(draw, hmn, hmx, D(16.0f), IM_COL32(255, 255, 255, 34),
                      IM_COL32(255, 255, 255, 12));
            draw->AddRect(hmn, hmx, IM_COL32(255, 255, 255, 34), D(16.0f), 0,
                          std::max(1.0f, D(0.75f)));
        }
        const ImU32 color = i == gState.page ? C_TEXT : C_MUTED;
        NavIcon(draw, i, P(39, y + itemH * 0.5f), D(9), color);
        Text(draw, gUiFont, 11.4f, P(59, y + 6), color, kNavCn[i]);
        Text(draw, gUiFont, 5.9f, P(59, y + 32),
             i == gState.page ? Alpha(gAccent, 0.94f) : C_MUTED, kNavEn[i]);
        if (i == gState.page) {
            if (NeoSkin()) {
                draw->AddCircleFilled(P(sideW - 24, y + itemH * 0.5f), D(5.2f),
                                      Alpha(gAccent2, 0.28f), 14);
            }
            draw->AddCircleFilled(P(sideW - 24, y + itemH * 0.5f), D(2.2f), gAccent2, 12);
        }
        FxDrawRipple(draw, id, 70.0f, 0.85f);
    }

    // 3D 旋转手柄放在侧栏空白处（底部靠系统手势条，不好滑）
    Draw3DHandle(draw);

    const float bottomY = gBaseH - 125;
    {
        const ImVec2 smn = P(13, bottomY + 2);
        const ImVec2 smx = P(sideW - 11, bottomY + 114);
        const float sr = D(15.0f);
        GlassBlockShadow(draw, smn, smx, sr, 3.0f, 2.0f, NeoSkin() ? 0.22f : 0.10f);
        GlassFill(draw, smn, smx, sr,
                  NeoSkin() ? IM_COL32(255, 255, 255, 20) : IM_COL32(255, 255, 255, 120),
                  NeoSkin() ? IM_COL32(255, 255, 255, 5) : IM_COL32(255, 255, 255, 60));
        GlassRim(draw, smn, smx, sr, 0.75f, false);
    }
    if (NeoSkin()) {
        draw->AddCircleFilled(P(29, bottomY + 24), D(7.6f), Alpha(C_GOOD, 0.20f), 16);
    }
    draw->AddCircleFilled(P(29, bottomY + 24), D(3.3f), C_GOOD, 18);
    if (NeoSkin()) {
        FxTextGlow(draw, gUiFont, 8.4f, P(40, bottomY + 16), C_GOOD, C_GOOD, 0.55f,
                   "LS MENU READY");
    } else {
        Text(draw, gUiFont, 8.4f, P(40, bottomY + 16), C_GOOD, "LS MENU READY");
    }
    Text(draw, gUiFont, 7.3f, P(24, bottomY + 42), Alpha(C_TEXT_SOFT, 0.78f), "SurfaceFlinger overlay");
    Text(draw, gUiFont, 7.3f, P(24, bottomY + 59), C_MUTED, "音量+ 打开菜单");
    Text(draw, gUiFont, 7.3f, P(24, bottomY + 76), C_MUTED, "音量- 隐藏菜单");
    Text(draw, gUiFont, 6.8f, P(24, bottomY + 98), Alpha(C_MUTED, 0.72f),
         NeoSkin() ? "AETHER UI / 2.2  NEO 3D" : "AETHER UI / 1.1");

    {
        const ImVec2 vkMin = P(sideW - 54, gBaseH - 45);
        const ImVec2 vkMax = P(sideW - 22, gBaseH - 25);
        const float vr = (vkMax.y - vkMin.y) * 0.5f;
        GlassFill(draw, vkMin, vkMax, vr, IM_COL32(255, 255, 255, 28), IM_COL32(255, 255, 255, 8));
        draw->AddRect(vkMin, vkMax, IM_COL32(255, 255, 255, 54), vr, 0, std::max(1.0f, D(0.8f)));
        TextC(draw, gUiFont, 6.4f, V((vkMin.x + vkMax.x) * 0.5f, (vkMin.y + vkMax.y) * 0.5f),
              Alpha(C_TEXT_SOFT, 0.9f), "VK");
    }
}

void DrawTopBar(ImDrawList* draw, float x, float w) {
    const bool neo = NeoSkin();
    if (neo) {
        // 渐变分隔线：中间亮、两边淡
        const int segments = 24;
        for (int i = 0; i < segments; ++i) {
            const float t0 = static_cast<float>(i) / segments;
            const float t1 = static_cast<float>(i + 1) / segments;
            const float mid = 1.0f - std::abs(t0 * 2.0f - 1.0f);
            draw->AddLine(P(x + w * t0, 48), P(x + w * t1 + 0.5f, 48),
                          Alpha(gAccent, 0.10f + 0.30f * mid), D(0.9f));
        }
    } else {
        draw->AddLine(P(x, 48), P(x + w, 48), Alpha(C_BORDER, 0.72f), D(0.7f));
    }
    Text(draw, gUiFont, 7.4f, P(x, 18), C_MUTED, "AETHER / LS KERNEL MENU");
    if (neo) {
        const ImVec2 tag = TextSize(gUiFont, 7.4f, "AETHER / LS KERNEL MENU");
        const ImVec2 neoSize = TextSize(gUiFont, 6.3f, "NEO");
        const float bx0 = P(x, 0).x + tag.x + D(11);
        const float bw = neoSize.x + D(14);
        const ImVec2 bmn(bx0, P(0, 16.0f).y);
        const ImVec2 bmx(bx0 + bw, P(0, 32.0f).y);
        GlassFill(draw, bmn, bmx, (bmx.y - bmn.y) * 0.5f, Alpha(gAccent, 0.22f),
                  Alpha(gAccent, 0.08f));
        draw->AddRect(bmn, bmx, Alpha(gAccent2, 0.40f), (bmx.y - bmn.y) * 0.5f, 0,
                      std::max(1.0f, D(0.75f)));
        TextC(draw, gUiFont, 6.3f, V((bmn.x + bmx.x) * 0.5f, (bmn.y + bmx.y) * 0.5f),
              Alpha(gAccent2, 0.90f), "NEO");
    }

    char status[48];
    std::snprintf(status, sizeof(status), "%.0f FPS  /  GPU OVERLAY",
                  ImGui::GetIO().Framerate);
    {
        const ImVec2 ss = TextSize(gUiFont, 7.0f, status);
        const float sh = D(21.0f);
        const float sx1 = P(gBaseW - 56, 0).x;
        const float sx0 = sx1 - ss.x - D(20.0f);
        const float sy0 = P(0, 15.5f).y;
        const ImVec2 pmn(sx0, sy0);
        const ImVec2 pmx(sx1, sy0 + sh);
        GlassFill(draw, pmn, pmx, sh * 0.5f,
                  IM_COL32(255, 255, 255, neo ? 20 : 120),
                  IM_COL32(255, 255, 255, neo ? 6 : 60));
        draw->AddRect(pmn, pmx, IM_COL32(255, 255, 255, neo ? 34 : 130), sh * 0.5f, 0,
                      std::max(1.0f, D(0.75f)));
        TextC(draw, gUiFont, 7.0f, V((pmn.x + pmx.x) * 0.5f, (pmn.y + pmx.y) * 0.5f),
              Alpha(C_TEXT_SOFT, 0.86f), status);
    }

    const ImVec2 closeMin = P(gBaseW - 42, 12);
    const ImVec2 closeMax = P(gBaseW - 14, 40);
    bool hovered = false;
    bool active = false;
    if (ButtonState("##close_menu", closeMin, closeMax, &hovered, &active)) {
        if (gVisiblePtr) *gVisiblePtr = false;
        FxClickPulse("##close_menu");
    }
    {
        const ImVec2 cc = P(gBaseW - 28, 26);
        const float cr = D(13.0f);
        const bool hot = hovered || active;
        GlassBlockShadow(draw, V(cc.x - cr, cc.y - cr), V(cc.x + cr, cc.y + cr), cr, 2.2f, 1.4f,
                         hot ? 0.34f : 0.20f);
        draw->AddCircleFilled(cc, cr, hot ? Alpha(C_CORAL, 0.28f)
                                          : (neo ? IM_COL32(255, 255, 255, 26)
                                                 : IM_COL32(255, 255, 255, 190)), 28);
        draw->AddCircle(cc, cr, hot ? Alpha(C_CORAL, 0.88f)
                                    : IM_COL32(255, 255, 255, neo ? 62 : 220), 28,
                        std::max(1.0f, D(0.95f)));
        draw->AddCircle(cc, cr - D(1.2f), IM_COL32(255, 255, 255, 24), 28,
                        std::max(1.0f, D(0.7f)));
        draw->AddCircleFilled(V(cc.x - cr * 0.25f, cc.y - cr * 0.32f), cr * 0.34f,
                              IM_COL32(255, 255, 255, 70), 14);
        const ImU32 xColor = hot ? IM_COL32(255, 214, 222, 255) : Alpha(C_TEXT, 0.72f);
        draw->AddLine(V(cc.x - cr * 0.36f, cc.y - cr * 0.36f),
                      V(cc.x + cr * 0.36f, cc.y + cr * 0.36f), xColor, D(1.25f));
        draw->AddLine(V(cc.x + cr * 0.36f, cc.y - cr * 0.36f),
                      V(cc.x - cr * 0.36f, cc.y + cr * 0.36f), xColor, D(1.25f));
    }
    FxDrawRipple(draw, "##close_menu", 22.0f, 1.0f);

    bool dragHovered = false;
    bool dragActive = false;
    ButtonState("##drag_window", P(0, 0), P(gBaseW - 54, 47), &dragHovered, &dragActive);
    if (dragActive) {
        gDragging = true;
    }
    if (gDragging) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            gPanelX += ImGui::GetIO().MouseDelta.x;
            gPanelY += ImGui::GetIO().MouseDelta.y;
            gPanelX = std::clamp(gPanelX, -gPanelW + D(80), native_window_screen_x - D(80));
            gPanelY = std::clamp(gPanelY, 0.0f,
                                 std::max(0.0f, static_cast<float>(native_window_screen_y) - D(80)));
        } else {
            gDragging = false;
        }
    }
    for (int i = 0; i < 3; ++i) {
        draw->AddCircleFilled(P(gBaseW * 0.5f + (i - 1) * 7, 42), D(1.2f),
                              Alpha(C_MUTED, 0.55f), 8);
    }
}

void PageHeader(ImDrawList* draw, float x, float y, float w, int page) {
    const bool neo = NeoSkin();
    if (neo) {
        FxTextGlow(draw, gDisplayFont, 27.0f, P(x, y), IM_COL32(246, 252, 255, 255), gAccent2,
                   0.72f, kNavCn[page]);
    } else {
        Text(draw, gDisplayFont, 27.0f, P(x, y), C_TEXT, kNavCn[page]);
    }
    const ImVec2 titleSize = TextSize(gDisplayFont, 27.0f, kNavCn[page]);
    const ImVec2 enSize = TextSize(gUiFont, 7.2f, kNavEn[page]);
    const float pillX = P(x, 0).x + titleSize.x + D(14.0f);
    const float pillH = D(22.0f);
    const float pillY = P(0, y + 17.0f).y;
    const ImVec2 pmn(pillX, pillY);
    const ImVec2 pmx(pillX + enSize.x + D(18.0f), pillY + pillH);
    GlassFill(draw, pmn, pmx, pillH * 0.5f, Alpha(gAccent, 0.20f), Alpha(gAccent, 0.07f));
    draw->AddRect(pmn, pmx, Alpha(gAccent2, 0.38f), pillH * 0.5f, 0, std::max(1.0f, D(0.8f)));
    draw->AddLine(V(pmn.x + pillH * 0.42f, pmn.y + D(1.3f)),
                  V(pmx.x - pillH * 0.42f, pmn.y + D(1.3f)), IM_COL32(255, 255, 255, 82),
                  std::max(1.0f, D(0.85f)));
    TextC(draw, gUiFont, 7.2f, V((pmn.x + pmx.x) * 0.5f, (pmn.y + pmx.y) * 0.5f),
          Alpha(gAccent2, 0.94f), kNavEn[page]);

    Text(draw, gUiFont, 9.4f, P(x, y + 55), Alpha(C_TEXT_SOFT, 0.86f), kPageSubtitle[page]);
    if (neo) {
        // 渐变下划线：左侧亮蓝 → 渐隐
        const int segments = 34;
        const float lineY = P(0, y + 82).y;
        for (int i = 0; i < segments; ++i) {
            const float t0 = static_cast<float>(i) / segments;
            const float t1 = static_cast<float>(i + 1) / segments;
            draw->AddLine(V(P(x + w * t0, 0).x, lineY + D(0.8f)),
                          V(P(x + w * t1 + 0.5f, 0).x, lineY + D(0.8f)),
                          Alpha(gAccent, 0.25f * (1.0f - t0) * (1.0f - t0)), std::max(1.0f, D(0.8f)));
        }
        const float lineW = std::min(w, 148.0f);
        draw->AddLine(V(P(x, 0).x, lineY), V(P(x + lineW, 0).x, lineY), Alpha(gAccent2, 0.70f),
                      std::max(1.0f, D(1.5f)));
        draw->AddCircleFilled(V(P(x + lineW, 0).x, lineY), D(2.2f), Alpha(gAccent2, 0.95f), 12);
    } else {
        draw->AddLine(P(x, y + 82), P(x + w, y + 82), Alpha(C_BORDER, 0.68f), D(0.7f));
        draw->AddLine(P(x, y + 82), P(x + std::min(w, 150.0f), y + 82), Alpha(gAccent, 0.52f),
                      D(0.8f));
    }
}

void DrawToast(ImDrawList* draw, int screenW, int screenH) {
    (void)screenH;
    if (gState.toastTime <= 0.0f) return;
    const float alpha = std::min(1.0f, gState.toastTime * 2.0f);
    const ImVec2 textSize = TextSize(gUiFont, 8.8f, gState.toast);
    const float toastW = textSize.x + D(54);
    const float toastH = D(38);
    const ImVec2 min((screenW - toastW) * 0.5f, gPanelY + gPanelH - D(66));
    const ImVec2 max(min.x + toastW, min.y + toastH);
    const float r = toastH * 0.5f;
    GlassBlockShadow(draw, min, max, r, 4.0f, 2.4f, 0.32f * alpha);
    GlassFill(draw, min, max, r, Alpha(IM_COL32(255, 255, 255, 34), alpha),
              Alpha(IM_COL32(255, 255, 255, 10), alpha));
    if (NeoSkin()) {
        draw->AddRect(V(min.x - D(1), min.y - D(1)), V(max.x + D(1), max.y + D(1)),
                      Alpha(gAccent2, 0.34f * alpha), r + D(1), 0, std::max(1.0f, D(1.2f)));
    }
    GlassRim(draw, min, max, r, 0.9f * alpha, true);
    draw->AddCircleFilled(V(min.x + D(20), (min.y + max.y) * 0.5f), D(7.0f),
                          Alpha(C_GOOD, 0.18f * alpha), 16);
    draw->AddCircleFilled(V(min.x + D(20), (min.y + max.y) * 0.5f), D(3.2f),
                          Alpha(C_GOOD, alpha), 16);
    Text(draw, gUiFont, 8.8f, V(min.x + D(32), min.y + D(10)), Alpha(C_TEXT, alpha), gState.toast);
}

// ---------------- 3D 旋转手柄（在侧栏空白区，透明样式，无底板） ----------------
// 位置从面板正下方挪到左边的侧栏空白处：底部靠近系统手势条，手指不好滑。
void Draw3DHandle(ImDrawList* draw) {
    if (!gState.fx3d || !gMenuInputEnabled) return;
    const float x = 16.0f;
    const float y = 448.0f;
    const float w = 166.0f;
    const float h = 38.0f;
    const ImVec2 mn = P(x, y);
    const ImVec2 mx = P(x + w, y + h);

    ImGui::SetCursorScreenPos(mn);
    ImGui::InvisibleButton("##rot3d_handle", V(mx.x - mn.x, mx.y - mn.y));
    const bool hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    if (ImGui::IsItemActivated()) {
        Fx3DBeginDrag();  // 从当前角度接着转，起手不跳
    }
    if (active) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        if (std::abs(delta.x) + std::abs(delta.y) > 0.4f) {
            const float inv = 1.0f / std::max(0.35f, gScale);
            Fx3DDragInput(delta.x * inv, delta.y * inv);
        }
    }

    // 苹果风液态玻璃小胶囊底 + 图标 + 淡字 + 角度细线
    const float heat = active ? 1.0f : (hovered ? 0.78f : 0.46f);
    const float centerY = (mn.y + mx.y) * 0.5f;
    {
        const float hr = D(12.0f);
        GlassFill(draw, mn, mx, hr,
                  IM_COL32(255, 255, 255, static_cast<int>(16 + 20 * heat)),
                  IM_COL32(255, 255, 255, static_cast<int>(5 + 6 * heat)));
        draw->AddRect(mn, mx, hovered || active ? Alpha(gAccent2, 0.38f + 0.26f * heat)
                                                : IM_COL32(255, 255, 255, 30),
                      hr, 0, std::max(1.0f, D(0.8f)));
        draw->AddLine(V(mn.x + hr, mn.y + D(1.25f)), V(mx.x - hr, mn.y + D(1.25f)),
                      IM_COL32(255, 255, 255, 66), std::max(1.0f, D(0.85f)));
    }

    const ImVec2 icon(mn.x + D(10.0f), centerY - D(3.0f));
    draw->PathArcTo(icon, D(5.2f), -2.5f, 1.25f, 14);
    draw->PathStroke(Alpha(gAccent2, 0.9f * heat), 0, std::max(1.0f, D(1.2f)));
    draw->AddCircleFilled(V(icon.x + D(3.9f), icon.y - D(4.1f)), D(1.5f),
                          Alpha(gAccent2, 0.9f * heat), 8);

    const char* label = "3D 旋转";
    const ImVec2 ts = TextSize(gUiFont, 8.6f, label);
    Text(draw, gUiFont, 8.6f, V(mn.x + D(22.0f), centerY - D(3.0f) - ts.y * 0.5f),
         Alpha(C_TEXT_SOFT, 0.62f + 0.36f * heat), label);

    // 角度指示：中间是正面，往右拖 = 右转
    const float trackY = mx.y - D(6.0f);
    const float trackX0 = mn.x + D(4.0f);
    const float trackX1 = mx.x - D(4.0f);
    draw->AddLine(V(trackX0, trackY), V(trackX1, trackY), Alpha(C_MUTED, 0.22f + 0.25f * heat),
                  std::max(1.0f, D(1.1f)));
    draw->AddCircleFilled(V((trackX0 + trackX1) * 0.5f, trackY), D(1.3f),
                          Alpha(C_MUTED, 0.5f * heat), 8);
    const float ratio = std::clamp(0.5f + gView3D.yaw / (2.0f * kYawLimit), 0.0f, 1.0f);
    const float knobX = trackX0 + (trackX1 - trackX0) * ratio;
    draw->AddCircleFilled(V(knobX, trackY), D(2.8f), Alpha(gAccent2, 0.35f + 0.6f * heat), 12);
}

// ---------------- 布局 / 配置 ----------------
void UpdateLayout() {
    const int sw = std::max(1, native_window_screen_x);
    const int sh = std::max(1, native_window_screen_y);
    gPortrait = false;
    gBaseW = 1100.0f;
    gBaseH = 700.0f;
    const float availableW = std::max(1.0f, sw - 36.0f);
    const float availableH = std::max(1.0f, sh - 44.0f);
    // 3D 立体时留一点余量，面板旋转后不会顶到屏幕边
    const float fitScale =
        std::min(availableW / gBaseW, availableH / gBaseH) * (gState.fx3d ? 0.93f : 1.0f);
    gState.menuSize = std::clamp(gState.menuSize, 0.58f, 1.0f);
    const float previousW = gPanelW;
    const float previousH = gPanelH;
    const float centerX = gPanelX + previousW * 0.5f;
    const float centerY = gPanelY + previousH * 0.5f;
    gScale = std::max(0.6f, fitScale * gState.menuSize);
    gPanelW = gBaseW * gScale;
    gPanelH = gBaseH * gScale;
    if (!gLaidOut || sw != gLastScreenW || sh != gLastScreenH) {
        gPanelX = (sw - gPanelW) * 0.5f;
        gPanelY = (sh - gPanelH) * 0.5f;
        gLastScreenW = sw;
        gLastScreenH = sh;
        gLaidOut = true;
    } else if (std::abs(gLastMenuSize - gState.menuSize) > 0.0001f && previousW > 0.0f) {
        gPanelX = centerX - gPanelW * 0.5f;
        gPanelY = centerY - gPanelH * 0.5f;
    }
    gLastMenuSize = gState.menuSize;
}

static void DrawPage(ImDrawList* draw, int page, float x, float y, float w, float h) {
    const int vertexStart = draw->VtxBuffer.Size;
    PageHeader(draw, x, y, w, page);
    const float contentY = y + 92;
    const float contentH = h - 92;
    switch (page) {
        case 0: DrawVisualPage(draw, x, contentY, w, contentH); break;
        case 2: DrawThemesPage(draw, x, contentY, w, contentH); break;
        default: DrawSettingsPage(draw, x, contentY, w, contentH); break;
    }
    // 入场：上浮 + 渐显 + 全息故障切片
    FxApplyReveal(draw, vertexStart, gPageReveal);
}

}  // namespace ma

// ============================================================
//  对外接口
// ============================================================
using namespace ma;

float MenuAether_UiScale(int screen_width, int screen_height) {
    const float availableW = std::max(1.0f, screen_width - 36.0f);
    const float availableH = std::max(1.0f, screen_height - 44.0f);
    const float fit = std::min(availableW / 1100.0f, availableH / 700.0f);
    return std::max(0.6f, fit * gState.menuSize);
}

const char* MenuAether_GlyphText() { return kMenuGlyphs; }

void MenuAether_SetFonts(ImFont* ui_font, ImFont* display_font) {
    gUiFont = ui_font;
    gDisplayFont = display_font ? display_font : ui_font;
}

void MenuAether_SetBackgroundTexture(int index, ImTextureID texture, int width, int height) {
    if (index < 0 || index >= kBackgroundCount) return;
    gBackgroundTextures[index].id = texture;
    gBackgroundTextures[index].width = width;
    gBackgroundTextures[index].height = height;
}

void MenuAether_SetLogoTexture(ImTextureID texture, int width, int height) {
    gLogoTexture = texture;
    gLogoWidth = width;
    gLogoHeight = height;
}

void MenuAether_LoadConfig() {
    std::ifstream input(kConfigPath);
    if (!input.is_open()) return;

    std::unordered_map<std::string, std::string> values;
    std::string line;
    while (std::getline(input, line)) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        values[line.substr(0, equals)] = line.substr(equals + 1);
    }
    const auto readInt = [&](const char* key, int fallback) {
        const auto found = values.find(key);
        if (found == values.end()) return fallback;
        const char* begin = found->second.c_str();
        char* end = nullptr;
        const long value = std::strtol(begin, &end, 10);
        return end == begin ? fallback : static_cast<int>(value);
    };
    const auto readFloat = [&](const char* key, float fallback) {
        const auto found = values.find(key);
        if (found == values.end()) return fallback;
        const char* begin = found->second.c_str();
        char* end = nullptr;
        const float value = std::strtof(begin, &end);
        return end == begin ? fallback : value;
    };
    const auto readBool = [&](const char* key, bool fallback) {
        return readInt(key, fallback ? 1 : 0) != 0;
    };

    gState.grid = readBool("grid", gState.grid);
    gState.scanlines = readBool("scanlines", gState.scanlines);
    gState.motion = readBool("motion", gState.motion);
    gState.rain = readBool("rain", gState.rain);
    gState.theme = std::clamp(readInt("theme", gState.theme), 0, kBackgroundCount - 1);
    gState.accentChoice =
        std::clamp(readInt("accent", gState.accentChoice), 0, kBackgroundCount - 1);
    gState.page = std::clamp(readInt("page", gState.page), 0, kPageCount - 1);
    gState.colorProfile = std::clamp(readInt("color_profile", gState.colorProfile), 0, 1);
    gState.menuSize = std::clamp(readFloat("menu_size", gState.menuSize), 0.58f, 1.0f);
    gState.fontScale = std::clamp(readFloat("font_scale", gState.fontScale), 0.88f, 1.45f);
    gState.menuOpacity = std::clamp(readFloat("menu_opacity", gState.menuOpacity), 0.35f, 1.0f);
    gState.atmosphere = std::clamp(readFloat("atmosphere", gState.atmosphere), 0.0f, 1.0f);
    gState.skin = std::clamp(readInt("skin", gState.skin), 0, kSkinCount - 1);
    gState.fxGlow = readBool("fx_glow", gState.fxGlow);
    gState.fxFlow = readBool("fx_flow", gState.fxFlow);
    gState.fxScan = readBool("fx_scan", gState.fxScan);
    gState.fxParticles = readBool("fx_particles", gState.fxParticles);
    gState.fxAurora = readBool("fx_aurora", gState.fxAurora);
    gState.fxGlitch = readBool("fx_glitch", gState.fxGlitch);
    gState.fxRipple = readBool("fx_ripple", gState.fxRipple);
    gState.fx3d = readBool("fx_3d", gState.fx3d);
}

bool MenuAether_SaveConfig() {
    const char* tempPath = "/data/LSAETHER菜单.conf.tmp";
    std::ofstream output(tempPath, std::ios::trunc);
    if (!output.is_open()) return false;
    output << "version=1\n";
    output << "grid=" << (gState.grid ? 1 : 0) << '\n';
    output << "scanlines=" << (gState.scanlines ? 1 : 0) << '\n';
    output << "motion=" << (gState.motion ? 1 : 0) << '\n';
    output << "rain=" << (gState.rain ? 1 : 0) << '\n';
    output << "theme=" << gState.theme << '\n';
    output << "accent=" << gState.accentChoice << '\n';
    output << "page=" << gState.page << '\n';
    output << "color_profile=" << gState.colorProfile << '\n';
    output << "menu_size=" << gState.menuSize << '\n';
    output << "font_scale=" << gState.fontScale << '\n';
    output << "menu_opacity=" << gState.menuOpacity << '\n';
    output << "atmosphere=" << gState.atmosphere << '\n';
    output << "skin=" << gState.skin << '\n';
    output << "fx_glow=" << (gState.fxGlow ? 1 : 0) << '\n';
    output << "fx_flow=" << (gState.fxFlow ? 1 : 0) << '\n';
    output << "fx_scan=" << (gState.fxScan ? 1 : 0) << '\n';
    output << "fx_particles=" << (gState.fxParticles ? 1 : 0) << '\n';
    output << "fx_aurora=" << (gState.fxAurora ? 1 : 0) << '\n';
    output << "fx_glitch=" << (gState.fxGlitch ? 1 : 0) << '\n';
    output << "fx_ripple=" << (gState.fxRipple ? 1 : 0) << '\n';
    output << "fx_3d=" << (gState.fx3d ? 1 : 0) << '\n';
    output.close();
    if (!output) {
        std::remove(tempPath);
        return false;
    }
    if (std::rename(tempPath, kConfigPath) != 0) {
        std::remove(tempPath);
        return false;
    }
    return true;
}

void MenuAether_Render(bool* visible) {
    if (!gUiFont) return;
    gVisiblePtr = visible;
    UpdateLayout();
    ApplySkinPalette();
    ImGuiIO& io = ImGui::GetIO();
    const float dt = std::clamp(io.DeltaTime, 0.0f, 0.05f);
    gTime += dt;
    const bool shown = visible != nullptr && *visible;
    if (shown && !gWasVisible) {
        gPageReveal = 0.0f;
    }
    gWasVisible = shown;
    const float targetVisibility = shown ? 1.0f : 0.0f;
    const float transitionSpeed = targetVisibility > gMenuTransition ? 14.0f : 18.0f;
    gMenuTransition +=
        (targetVisibility - gMenuTransition) * std::min(1.0f, dt * transitionSpeed);
    if (std::abs(targetVisibility - gMenuTransition) < 0.002f) {
        gMenuTransition = targetVisibility;
    }
    // 斜着也照常能点：绘制期间把鼠标位置反投影回面板坐标（见下方 Fx3DUnproject）
    gMenuInputEnabled = shown && gMenuTransition > 0.92f;

    if (!shown && gMenuTransition <= 0.002f) {
        return;
    }

    Fx3DUpdate(dt);

    if (gState.motion) {
        gPageReveal = std::min(1.0f, gPageReveal + dt * 4.5f);
        gNavPosition +=
            (static_cast<float>(gState.page) - gNavPosition) * std::min(1.0f, dt * 15.0f);
        const float rate = std::min(1.0f, dt * 9.0f);
        gAccent = MixColor(gAccent, ThemeAccent(gState.accentChoice), rate);
        gAccent2 = MixColor(gAccent2, ThemeAccent2(gState.accentChoice), rate);
    } else {
        gPageReveal = 1.0f;
        gNavPosition = static_cast<float>(gState.page);
        gAccent = ThemeAccent(gState.accentChoice);
        gAccent2 = ThemeAccent2(gState.accentChoice);
    }
    if (gState.toastTime > 0.0f) {
        gState.toastTime = std::max(0.0f, gState.toastTime - dt);
    }

    ImGui::SetNextWindowPos(V(0, 0));
    ImGui::SetNextWindowSize(V(io.DisplaySize.x, io.DisplaySize.y));
    ImGui::Begin("##AetherFullscreen", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    DrawBackground(draw, static_cast<int>(io.DisplaySize.x),
                   static_cast<int>(io.DisplaySize.y));
    const int menuVertexStart = draw->VtxBuffer.Size;
    const int menuCmdStart = draw->CmdBuffer.Size;
    Fx3DBeginFrame();

    // 斜着也能点：绘制菜单期间把鼠标坐标反投影回面板空间，控件命中判定自动跟着转
    const ImVec2 realMouse = io.MousePos;
    const bool remapMouse = Fx3DActive();
    if (remapMouse) {
        io.MousePos = Fx3DUnproject(realMouse);
    }

    const float panelRadius = D(NeoSkin() ? 34.0f : 30.0f);
    const int wallStart = draw->VtxBuffer.Size;
    Fx3DExtrude(draw, P(0, 0), P(gBaseW, gBaseH), panelRadius);
    Fx3DSectionMark(draw, wallStart, 0.0f);

    draw->PushClipRect(P(0, 0), P(gBaseW, gBaseH), true);
    int sectionStart = draw->VtxBuffer.Size;
    DrawPanelFrame(draw);
    Fx3DSectionMark(draw, sectionStart, 0.0f);

    const float sideW = 198.0f;
    const float contentX = sideW + 26.0f;
    const float contentW = gBaseW - contentX - 26.0f;
    sectionStart = draw->VtxBuffer.Size;
    DrawSidebar(draw, gBaseW);
    Fx3DSectionMark(draw, sectionStart, 6.0f);

    sectionStart = draw->VtxBuffer.Size;
    DrawTopBar(draw, contentX, contentW);
    Fx3DSectionMark(draw, sectionStart, 0.0f);

    const float pageY = 58.0f;
    const float pageH = gBaseH - pageY - 18.0f;
    sectionStart = draw->VtxBuffer.Size;
    DrawPage(draw, gState.page, contentX, pageY, contentW, pageH);
    Fx3DSectionMark(draw, sectionStart, 6.0f);
    draw->PopClipRect();

    // 立体投影：整块菜单按当前姿态做透视变换（静止姿态下 k=1，完全不改像素）
    Fx3DApply(draw, menuVertexStart, menuCmdStart);
    if (remapMouse) {
        io.MousePos = realMouse;
    }
    DrawToast(draw, static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));

    if (gMenuTransition < 0.999f) {
        const float t = std::clamp(gMenuTransition, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        // 两种皮肤统一用同一套过渡：从左向右拉开 + 逐列下沉（原浅雾动画）
        {
            const float backT = t - 1.0f;
            const float back = 1.0f + 2.10f * backT * backT * backT + 1.02f * backT * backT;
            const float horizontalEase = targetVisibility > gMenuTransition ? back : smooth;
            const float widthScale = 0.025f + 0.975f * horizontalEase;
            const float anchorX = gPanelX + D(18.0f);
            const float centerY = gPanelY + gPanelH * 0.5f;
            for (int i = menuVertexStart; i < draw->VtxBuffer.Size; ++i) {
                ImDrawVert& vertex = draw->VtxBuffer[i];
                const float xNorm =
                    std::clamp((vertex.pos.x - gPanelX) / std::max(1.0f, gPanelW), 0.0f, 1.0f);
                const float delay = xNorm * 0.12f;
                const float localT =
                    std::clamp((t - delay) / std::max(0.01f, 1.0f - delay), 0.0f, 1.0f);
                const float localEase = localT * localT * (3.0f - 2.0f * localT);
                const float heightScale = 0.16f + 0.84f * localEase;
                const float skewY = (xNorm - 0.5f) * D(22.0f) * (1.0f - smooth);
                vertex.pos.x = anchorX + (vertex.pos.x - anchorX) * widthScale;
                vertex.pos.y = centerY + (vertex.pos.y - centerY) * heightScale + skewY;
                const int alpha =
                    static_cast<int>(((vertex.col >> IM_COL32_A_SHIFT) & 0xFFu) * smooth);
                vertex.col =
                    (vertex.col & ~IM_COL32_A_MASK) | (ImU32(alpha) << IM_COL32_A_SHIFT);
            }
        }
    }

    gMenuInputEnabled = false;
    ImGui::End();
}
