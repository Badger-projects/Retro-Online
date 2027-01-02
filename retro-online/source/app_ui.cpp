// Retro Online - NSO-inspired user interface.
#include "app.h"

#include <SDL_image.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "fs_utils.h"
#include "i18n.h"

namespace {

// Palette inspired by the classic red/charcoal console-library look.
const SDL_Color C_RED = rgba(230, 0, 18);
const SDL_Color C_RED_BRIGHT = rgba(255, 34, 46);
const SDL_Color C_RED_DARK = rgba(130, 0, 12);
const SDL_Color C_BG = rgba(27, 27, 32);
const SDL_Color C_BG_DARK = rgba(18, 18, 22);
const SDL_Color C_PANEL = rgba(32, 32, 38, 240);
const SDL_Color C_ROW = rgba(255, 255, 255, 10);     // flat list row on dark surfaces
const SDL_Color C_ROW_SEL = rgba(243, 244, 248);     // selected row (light surface, dark ink)
const SDL_Color C_TEXT = rgba(246, 246, 248);
const SDL_Color C_SOFT = rgba(224, 224, 230);
const SDL_Color C_MUTED = rgba(158, 158, 170);
const SDL_Color C_DIM = rgba(108, 108, 120);
const SDL_Color C_WHITE = rgba(255, 255, 255);
const SDL_Color C_BLACK = rgba(0, 0, 0);
const SDL_Color C_YELLOW = rgba(250, 204, 92);
// Text colours for light (selected) rows.
const SDL_Color C_INK = rgba(27, 27, 32);
const SDL_Color C_INK_SOFT = rgba(78, 78, 92);

// Shape scale: one radius per component family instead of ad-hoc
// values. 4 chips/badges, 8 rows/buttons/cards, 16 modals and large panels.
const float kRadiusChip = 4.0f;
const float kRadiusRow = 8.0f;
const float kRadiusPanel = 16.0f;

const float kSidebarW = 104.0f;
const float kTile = 294.0f;
const float kGridX = 104.0f;

// Translation keys (see romfs/lang/strings.json).
const char* kPauseMenuKeys[7] = {"pause.continue", "pause.load", "pause.create", "pause.reset",
                                 "pause.achv",     "pause.settings", "pause.exit"};

const char* kTabDescKeys[8] = {"settings.desc.0", "settings.desc.1", "settings.desc.2", "settings.desc.3",
                               "settings.desc.4", "settings.desc.5", "settings.desc.6", "settings.desc.7"};

SDL_Color withAlpha(SDL_Color c, int a) { return rgba(c.r, c.g, c.b, a); }

// Filled 5-point star drawn as horizontal spans (used for the favourite badge).
void drawStar(Gfx& g, float cx, float cy, float r, SDL_Color color) {
    float vx[10], vy[10];
    for (int i = 0; i < 10; ++i) {
        float rad = (i % 2 == 0) ? r : r * 0.42f;
        float ang = -1.5707963f + static_cast<float>(i) * 0.6283185f;
        vx[i] = cx + std::cos(ang) * rad;
        vy[i] = cy + std::sin(ang) * rad;
    }
    for (float yy = cy - r; yy < cy + r; yy += 1.0f) {
        float xs[10];
        int n = 0;
        float sy = yy + 0.5f;
        for (int i = 0; i < 10; ++i) {
            int j = (i + 1) % 10;
            if ((vy[i] <= sy && vy[j] > sy) || (vy[j] <= sy && vy[i] > sy)) {
                float t = (sy - vy[i]) / (vy[j] - vy[i]);
                xs[n++] = vx[i] + t * (vx[j] - vx[i]);
            }
        }
        for (int a = 1; a < n; ++a) {
            float v = xs[a];
            int b = a - 1;
            while (b >= 0 && xs[b] > v) {
                xs[b + 1] = xs[b];
                --b;
            }
            xs[b + 1] = v;
        }
        for (int k = 0; k + 1 < n; k += 2) {
            if (xs[k + 1] > xs[k]) g.fillRect(xs[k], yy, xs[k + 1] - xs[k], 1.0f, color);
        }
    }
}

void drawPatternDots(Gfx& g, float x, float y, float w, float h, int alpha) {
    const float step = 36.0f;
    for (float py = y, row = 0; py < y + h; py += step, ++row) {
        float off = (static_cast<int>(row) & 1) ? step * 0.5f : 0.0f;
        for (float px = x + off; px < x + w; px += step) {
            g.fillRectA(px, py, 2.0f, 2.0f, C_WHITE, alpha);
        }
    }
}

}  // namespace

// ============================================================================
// Shared drawing helpers
// ============================================================================

static float nsBtnWidth(Gfx& g, const char* btn) {
    // Single characters and short labels ("A", "L/R") get a round button;
    // longer words ("Cruceta") get a pill so the text fits.
    float tw = g.textWidth(FONT_BODY_BOLD, 16, btn);
    return tw <= 18.0f ? 28.0f : tw + 20.0f;
}

float App::renderNsHint(float x, float y, const char* btn, const std::string& label) {
    // White ring button + white label, like a console OS button prompt.
    float bw = nsBtnWidth(gfx_, btn);
    if (bw <= 28.5f) {
        gfx_.circle(x + 14, y + 14, 14, rgba(16, 16, 20, 220));
        gfx_.circle(x + 14, y + 14, 13, C_WHITE);
        gfx_.circle(x + 14, y + 14, 11, rgba(20, 20, 25));
        gfx_.text(FONT_BODY_BOLD, 16, btn, x + 14, y + 5, C_WHITE, 1);
    } else {
        gfx_.roundRect(x, y, bw, 28, 14, rgba(16, 16, 20, 220));
        gfx_.roundRect(x, y, bw, 28, 14, C_WHITE);
        gfx_.roundRect(x + 2, y + 2, bw - 4, 24, 12, rgba(20, 20, 25));
        gfx_.text(FONT_BODY_BOLD, 16, btn, x + bw * 0.5f, y + 5, C_WHITE, 1);
    }
    gfx_.text(FONT_BODY, 19, label, x + bw + 8, y + 3, C_TEXT);
    return x + bw + 8 + gfx_.textWidth(FONT_BODY, 19, label) + 22;
}

float App::renderNsHintRight(float rightX, float y, const char* btn, const std::string& label) {
    float total = nsBtnWidth(gfx_, btn) + 8 + gfx_.textWidth(FONT_BODY, 19, label);
    float x = rightX - total;
    renderNsHint(x, y, btn, label);
    return x - 14;
}

void App::renderNsHintDark(float x, float y, const char* btn, const std::string& label) {
    // Dark version for use on white/selected rows.
    float bw = nsBtnWidth(gfx_, btn);
    if (bw <= 28.5f) {
        gfx_.circle(x + 14, y + 14, 14, C_RED);
        gfx_.text(FONT_BODY_BOLD, 16, btn, x + 14, y + 5, C_WHITE, 1);
    } else {
        gfx_.roundRect(x, y, bw, 28, 14, C_RED);
        gfx_.text(FONT_BODY_BOLD, 16, btn, x + bw * 0.5f, y + 5, C_WHITE, 1);
    }
    gfx_.text(FONT_BODY_BOLD, 19, label, x + bw + 8, y + 3, C_RED);
}

void App::drawBottomFade(float height, float x0, float width) {
    if (width < 0.0f) width = static_cast<float>(Gfx::VW) - x0;
    if (width <= 0.0f || height <= 0.0f) return;
    // 1-pixel steps (128 strips for the library, 160 for the pause menu) with a
    // smooth curve: no visible band lines and no overlap doubling.
    const int strips = static_cast<int>(std::max(64.0f, std::ceil(height)));
    const float yBase = static_cast<float>(Gfx::VH) - height;
    for (int i = 0; i < strips; ++i) {
        float t0 = static_cast<float>(i) / static_cast<float>(strips);
        float t1 = static_cast<float>(i + 1) / static_cast<float>(strips);
        float tm = (t0 + t1) * 0.5f;
        int a = static_cast<int>(242.0f * std::pow(tm, 0.72f));
        float top = yBase + height * t0;
        float bottom = yBase + height * t1;
        gfx_.fillRectA(x0, top, width, bottom - top, C_BLACK, a);
    }
}

void App::drawBadge(float cx, float cy, float radius) {
    gfx_.circle(cx, cy, radius, C_WHITE);
    gfx_.circle(cx, cy, radius - 3.0f, rgba(22, 22, 28));
    drawGameboyGlyph(cx, cy + 0.5f, radius / 92.0f, false);
}

void App::drawSidebarIcon(int kind, float cx, float cy, SDL_Color color, SDL_Color bg) {
    if (kind == 0) {
        // Library: person silhouette (single player)
        gfx_.circle(cx, cy - 9, 8, color);
        gfx_.roundRect(cx - 15, cy + 2, 30, 20, 10, color);
        gfx_.fillRect(cx - 15, cy + 12, 30, 10, bg);
        gfx_.roundRect(cx - 15, cy + 2, 30, 16, 8, color);
    } else if (kind == 1) {
        // Suspend points: clock
        gfx_.circle(cx, cy, 16, color);
        gfx_.circle(cx, cy, 12.5f, bg);
        gfx_.fillRect(cx - 1.6f, cy - 9, 3.2f, 10, color);
        gfx_.fillRect(cx - 0.5f, cy - 1.6f, 9, 3.2f, color);
        gfx_.circle(cx, cy, 2.2f, color);
    } else {
        // Settings: gear
        gfx_.circle(cx, cy, 13, color);
        for (int i = 0; i < 8; ++i) {
            float ang = static_cast<float>(i) * 0.785398f;
            float tx = cx + std::cos(ang) * 16.0f;
            float ty = cy + std::sin(ang) * 16.0f;
            gfx_.fillRect(tx - 3.2f, ty - 3.2f, 6.4f, 6.4f, color);
        }
        gfx_.circle(cx, cy, 6.0f, bg);
    }
}

void App::drawGameboyGlyph(float cx, float cy, float s, bool cgb) {
    auto R = [s](float v) { return v * s; };
    // Soft shadow
    gfx_.roundRect(cx - R(43) + R(3), cy - R(60) + R(5), R(86), R(120), R(14), rgba(0, 0, 0, 55));
    // Body
    gfx_.roundRect(cx - R(43), cy - R(60), R(86), R(120), R(14), cgb ? rgba(132, 96, 222) : rgba(206, 210, 222));
    gfx_.roundRect(cx - R(40), cy - R(57), R(80), R(114), R(12), cgb ? rgba(164, 130, 244) : rgba(240, 242, 248));
    // Screen bezel
    gfx_.roundRect(cx - R(34), cy - R(50), R(68), R(56), R(6), rgba(52, 56, 72));
    // Screen
    gfx_.roundRect(cx - R(28), cy - R(44), R(56), R(42), R(3), cgb ? rgba(46, 140, 156) : rgba(155, 188, 15));
    gfx_.fillRectA(cx - R(24), cy - R(40), R(48), R(4), cgb ? rgba(160, 230, 235) : rgba(200, 228, 110), 110);
    // D-pad
    SDL_Color dark = rgba(46, 50, 70);
    gfx_.roundRect(cx - R(30), cy + R(14), R(28), R(9), R(3), dark);
    gfx_.roundRect(cx - R(20.5f), cy + R(3.5f), R(9), R(30), R(3), dark);
    // A / B buttons
    SDL_Color btn = cgb ? rgba(120, 60, 200) : rgba(214, 66, 82);
    gfx_.circle(cx + R(14), cy + R(22), R(6.5f), btn);
    gfx_.circle(cx + R(28), cy + R(12), R(6.5f), btn);
    // Start / select
    gfx_.roundRect(cx - R(14), cy + R(40), R(12), R(4), R(2), rgba(90, 96, 122));
    gfx_.roundRect(cx + R(2), cy + R(40), R(12), R(4), R(2), rgba(90, 96, 122));
}

void App::drawNesGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Generic home console + gamepad (original design, no brand marks).
    // Soft shadow
    gfx_.roundRect(cx - R(38) + R(3), cy - R(48) + R(4), R(76), R(42), R(7), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(34) + R(3), cy + R(8) + R(4), R(68), R(34), R(12), rgba(0, 0, 0, 55));
    // Console body
    gfx_.roundRect(cx - R(38), cy - R(48), R(76), R(42), R(7), rgba(206, 210, 222));
    gfx_.roundRect(cx - R(35), cy - R(45), R(70), R(36), R(5), rgba(236, 238, 244));
    gfx_.roundRect(cx - R(38), cy - R(26), R(76), R(7), R(2), rgba(230, 0, 18));
    // Cartridge slot and power light
    gfx_.roundRect(cx - R(20), cy - R(15), R(40), R(7), R(2), rgba(46, 50, 66));
    gfx_.circle(cx + R(26), cy - R(11.5f), R(2.4f), rgba(90, 210, 120));
    // Gamepad
    gfx_.roundRect(cx - R(34), cy + R(8), R(68), R(34), R(12), rgba(52, 56, 74));
    gfx_.roundRect(cx - R(31), cy + R(11), R(62), R(28), R(10), rgba(72, 77, 98));
    // D-pad
    SDL_Color dp = rgba(228, 231, 240);
    gfx_.roundRect(cx - R(26), cy + R(22), R(18), R(6), R(2), dp);
    gfx_.roundRect(cx - R(20), cy + R(16), R(6), R(18), R(2), dp);
    // A / B buttons
    gfx_.circle(cx + R(15), cy + R(26), R(4.6f), rgba(230, 0, 18));
    gfx_.circle(cx + R(26), cy + R(19), R(4.6f), rgba(230, 0, 18));
}

void App::drawSnesGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original home console with purple accents and 4 coloured face buttons.
    gfx_.roundRect(cx - R(40) + R(3), cy - R(40) + R(4), R(80), R(44), R(7), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(34) + R(3), cy + R(8) + R(4), R(68), R(30), R(12), rgba(0, 0, 0, 55));
    gfx_.roundRect(cx - R(40), cy - R(40), R(80), R(44), R(7), rgba(196, 200, 214));
    gfx_.roundRect(cx - R(37), cy - R(37), R(74), R(38), R(5), rgba(228, 231, 240));
    gfx_.roundRect(cx - R(40), cy - R(20), R(80), R(6), R(2), rgba(112, 82, 180));
    gfx_.roundRect(cx - R(24), cy - R(12), R(48), R(7), R(2), rgba(70, 74, 92));
    gfx_.roundRect(cx + R(22), cy - R(32), R(8), R(4), R(1), rgba(112, 82, 180));
    gfx_.roundRect(cx + R(32), cy - R(32), R(4), R(4), R(1), rgba(112, 82, 180));
    gfx_.roundRect(cx - R(36), cy + R(8), R(72), R(29), R(12), rgba(52, 56, 74));
    gfx_.roundRect(cx - R(33), cy + R(11), R(66), R(23), R(9), rgba(76, 82, 106));
    SDL_Color dp = rgba(228, 231, 240);
    gfx_.roundRect(cx - R(28), cy + R(20), R(16), R(5), R(2), dp);
    gfx_.roundRect(cx - R(22.5f), cy + R(14.5f), R(5), R(16), R(2), dp);
    gfx_.circle(cx + R(12), cy + R(17), R(4), rgba(64, 156, 232));
    gfx_.circle(cx + R(22), cy + R(17), R(4), rgba(232, 196, 64));
    gfx_.circle(cx + R(8), cy + R(26), R(4), rgba(86, 196, 108));
    gfx_.circle(cx + R(18), cy + R(26), R(4), rgba(230, 0, 18));
}

void App::drawGbaGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Horizontal handheld (indigo body, screen, D-pad and A/B buttons).
    gfx_.roundRect(cx - R(46) + R(3), cy - R(27) + R(4), R(92), R(54), R(14), rgba(0, 0, 0, 50));
    gfx_.roundRect(cx - R(46), cy - R(27), R(92), R(54), R(14), rgba(104, 82, 190));
    gfx_.roundRect(cx - R(43), cy - R(24), R(86), R(48), R(12), rgba(146, 126, 228));
    // Screen
    gfx_.roundRect(cx - R(24), cy - R(19), R(42), R(34), R(4), rgba(42, 46, 64));
    gfx_.roundRect(cx - R(20), cy - R(15), R(34), R(26), R(2), rgba(64, 178, 188));
    gfx_.fillRectA(cx - R(17), cy - R(12), R(12), R(3), rgba(190, 240, 240), 150);
    // D-pad (left) and A/B (right)
    SDL_Color dp = rgba(46, 50, 70);
    gfx_.roundRect(cx - R(40), cy - R(3), R(18), R(6), R(2), dp);
    gfx_.roundRect(cx - R(34), cy - R(9), R(6), R(18), R(2), dp);
    gfx_.circle(cx + R(29), cy + R(7), R(5.5f), rgba(46, 50, 70));
    gfx_.circle(cx + R(39), cy - R(3), R(5.5f), rgba(46, 50, 70));
    gfx_.circle(cx + R(39), cy - R(3), R(3.4f), rgba(230, 0, 18));
    gfx_.circle(cx + R(29), cy + R(7), R(3.4f), rgba(230, 0, 18));
}

void App::drawMdGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original black home console with red accent + 3-button gamepad.
    gfx_.roundRect(cx - R(40) + R(3), cy - R(46) + R(4), R(80), R(42), R(7), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(40), cy - R(46), R(80), R(42), R(7), rgba(34, 36, 46));
    gfx_.roundRect(cx - R(37), cy - R(43), R(74), R(36), R(5), rgba(58, 62, 78));
    // Red ring accent and cartridge slot
    gfx_.circle(cx + R(22), cy - R(25), R(8.5f), rgba(230, 0, 18));
    gfx_.circle(cx + R(22), cy - R(25), R(4.2f), rgba(34, 36, 46));
    gfx_.roundRect(cx - R(30), cy - R(29), R(38), R(8), R(2), rgba(22, 24, 32));
    gfx_.roundRect(cx - R(36), cy - R(36), R(20), R(5), R(2), rgba(120, 124, 146));
    // Gamepad
    gfx_.roundRect(cx - R(34) + R(3), cy + R(8) + R(4), R(68), R(32), R(13), rgba(0, 0, 0, 55));
    gfx_.roundRect(cx - R(34), cy + R(8), R(68), R(32), R(13), rgba(38, 40, 52));
    gfx_.roundRect(cx - R(31), cy + R(11), R(62), R(26), R(11), rgba(66, 70, 90));
    SDL_Color dp = rgba(226, 229, 240);
    gfx_.roundRect(cx - R(27), cy + R(21), R(16), R(5), R(2), dp);
    gfx_.roundRect(cx - R(21.5f), cy + R(15.5f), R(5), R(16), R(2), dp);
    gfx_.circle(cx + R(10), cy + R(24), R(4.2f), rgba(230, 0, 18));
    gfx_.circle(cx + R(21), cy + R(24), R(4.2f), rgba(230, 0, 18));
    gfx_.circle(cx + R(15.5f), cy + R(16.5f), R(4.2f), rgba(230, 0, 18));
}

void App::drawVbGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original red visor headset on a small stand (no brand marks).
    gfx_.roundRect(cx - R(38) + R(3), cy - R(44) + R(4), R(76), R(42), R(14), rgba(0, 0, 0, 50));
    gfx_.roundRect(cx - R(38), cy - R(44), R(76), R(42), R(14), rgba(40, 34, 40));
    gfx_.roundRect(cx - R(35), cy - R(41), R(70), R(36), R(12), rgba(196, 26, 40));
    // Twin lenses / visor window
    gfx_.roundRect(cx - R(29), cy - R(34), R(26), R(22), R(8), rgba(28, 20, 24));
    gfx_.roundRect(cx + R(3), cy - R(34), R(26), R(22), R(8), rgba(28, 20, 24));
    gfx_.roundRect(cx - R(25), cy - R(30), R(18), R(14), R(5), rgba(244, 60, 56));
    gfx_.roundRect(cx + R(7), cy - R(30), R(18), R(14), R(5), rgba(244, 60, 56));
    gfx_.fillRectA(cx - R(22), cy - R(28), R(10), R(3), rgba(255, 190, 180), 170);
    gfx_.fillRectA(cx + R(10), cy - R(28), R(10), R(3), rgba(255, 190, 180), 170);
    // Stand and base
    gfx_.roundRect(cx - R(6), cy, R(12), R(24), R(3), rgba(40, 34, 40));
    gfx_.roundRect(cx - R(22), cy + R(22), R(44), R(9), R(4), rgba(40, 34, 40));
    gfx_.roundRect(cx - R(30), cy + R(34), R(60), R(11), R(6), rgba(58, 52, 60));
    gfx_.roundRect(cx - R(8), cy + R(37), R(6), R(5), R(2), rgba(230, 0, 18));
    gfx_.roundRect(cx + R(2), cy + R(37), R(6), R(5), R(2), rgba(230, 0, 18));
}

void App::drawN64Glyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original dark console with four coloured controller ports + 3-prong pad.
    gfx_.roundRect(cx - R(38) + R(3), cy - R(44) + R(4), R(76), R(36), R(9), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(38), cy - R(44), R(76), R(36), R(9), rgba(40, 44, 54));
    gfx_.roundRect(cx - R(35), cy - R(41), R(70), R(30), R(7), rgba(64, 70, 86));
    gfx_.roundRect(cx - R(26), cy - R(36), R(52), R(8), R(3), rgba(26, 28, 36));
    // Four coloured ports
    gfx_.circle(cx - R(21), cy - R(19), R(4.2f), rgba(230, 60, 60));
    gfx_.circle(cx - R(7), cy - R(19), R(4.2f), rgba(60, 150, 236));
    gfx_.circle(cx + R(7), cy - R(19), R(4.2f), rgba(86, 200, 108));
    gfx_.circle(cx + R(21), cy - R(19), R(4.2f), rgba(240, 200, 64));
    // Three-prong controller
    gfx_.roundRect(cx - R(12), cy + R(0), R(24), R(42), R(11), rgba(54, 58, 74));
    gfx_.roundRect(cx - R(36), cy + R(6), R(26), R(30), R(11), rgba(54, 58, 74));
    gfx_.roundRect(cx + R(10), cy + R(6), R(26), R(30), R(11), rgba(54, 58, 74));
    gfx_.roundRect(cx - R(9), cy + R(3), R(18), R(36), R(8), rgba(88, 94, 118));
    gfx_.roundRect(cx - R(33), cy + R(9), R(20), R(24), R(8), rgba(88, 94, 118));
    gfx_.roundRect(cx + R(13), cy + R(9), R(20), R(24), R(8), rgba(88, 94, 118));
    // Analog stick, d-pad and A/B buttons
    gfx_.circle(cx, cy + R(22), R(6.5f), rgba(40, 44, 58));
    gfx_.circle(cx, cy + R(22), R(4.2f), rgba(190, 194, 210));
    SDL_Color dp = rgba(220, 224, 236);
    gfx_.roundRect(cx - R(31), cy + R(21), R(16), R(5), R(2), dp);
    gfx_.roundRect(cx - R(25.5f), cy + R(15.5f), R(5), R(16), R(2), dp);
    gfx_.circle(cx + R(20), cy + R(24), R(4.2f), rgba(64, 156, 232));
    gfx_.circle(cx + R(28), cy + R(18), R(4.2f), rgba(86, 196, 108));
}

void App::drawSmsGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original dark home console with red stripe + 2-button gamepad.
    gfx_.roundRect(cx - R(40) + R(3), cy - R(44) + R(4), R(80), R(36), R(8), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(40), cy - R(44), R(80), R(36), R(8), rgba(36, 38, 50));
    gfx_.roundRect(cx - R(37), cy - R(41), R(74), R(30), R(6), rgba(68, 72, 92));
    gfx_.roundRect(cx - R(40), cy - R(26), R(80), R(5), R(2), rgba(230, 0, 18));
    gfx_.roundRect(cx - R(24), cy - R(15), R(48), R(6), R(2), rgba(20, 22, 30));
    gfx_.circle(cx + R(29), cy - R(35), R(2.6f), rgba(90, 210, 120));
    // Gamepad
    gfx_.roundRect(cx - R(36) + R(3), cy + R(4) + R(4), R(72), R(30), R(12), rgba(0, 0, 0, 55));
    gfx_.roundRect(cx - R(36), cy + R(4), R(72), R(30), R(12), rgba(40, 42, 56));
    gfx_.roundRect(cx - R(33), cy + R(7), R(66), R(24), R(10), rgba(70, 74, 96));
    SDL_Color dp = rgba(226, 229, 240);
    gfx_.roundRect(cx - R(28), cy + R(17), R(18), R(5), R(2), dp);
    gfx_.roundRect(cx - R(21.5f), cy + R(10.5f), R(5), R(18), R(2), dp);
    gfx_.circle(cx + R(10), cy + R(19), R(4.6f), rgba(230, 0, 18));
    gfx_.circle(cx + R(22), cy + R(19), R(4.6f), rgba(230, 0, 18));
}

void App::drawGgGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original black horizontal handheld with a wide screen and 2 buttons.
    gfx_.roundRect(cx - R(46) + R(3), cy - R(27) + R(4), R(92), R(54), R(15), rgba(0, 0, 0, 50));
    gfx_.roundRect(cx - R(46), cy - R(27), R(92), R(54), R(15), rgba(34, 36, 48));
    gfx_.roundRect(cx - R(43), cy - R(24), R(86), R(48), R(12), rgba(64, 68, 88));
    // Screen
    gfx_.roundRect(cx - R(27), cy - R(19), R(46), R(34), R(5), rgba(22, 24, 34));
    gfx_.roundRect(cx - R(22), cy - R(15), R(36), R(26), R(3), rgba(70, 160, 164));
    gfx_.fillRectA(cx - R(18), cy - R(11), R(14), R(3), rgba(200, 240, 240), 150);
    // D-pad (left)
    SDL_Color dp = rgba(30, 32, 46);
    gfx_.roundRect(cx - R(40), cy - R(3), R(17), R(6), R(2), dp);
    gfx_.roundRect(cx - R(34.5f), cy - R(8.5f), R(6), R(17), R(2), dp);
    // 1 / 2 buttons (right)
    gfx_.circle(cx + R(25), cy + R(7), R(5.6f), rgba(230, 0, 18));
    gfx_.circle(cx + R(37), cy - R(4), R(5.6f), rgba(240, 242, 250));
    gfx_.circle(cx + R(25), cy + R(7), R(3.4f), rgba(120, 0, 10));
    gfx_.circle(cx + R(37), cy - R(4), R(3.4f), rgba(180, 184, 200));
    // Start
    gfx_.roundRect(cx - R(7), cy + R(19), R(14), R(4), R(2), rgba(140, 144, 166));
}

void App::drawSatGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original dark console with a CD lid + 6-button gamepad.
    gfx_.roundRect(cx - R(40) + R(3), cy - R(46) + R(4), R(80), R(42), R(8), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(40), cy - R(46), R(80), R(42), R(8), rgba(32, 34, 46));
    gfx_.roundRect(cx - R(37), cy - R(43), R(74), R(36), R(6), rgba(62, 66, 86));
    // CD lid and power light
    gfx_.circle(cx + R(16), cy - R(25), R(12.5f), rgba(24, 26, 36));
    gfx_.circle(cx + R(16), cy - R(25), R(10.0f), rgba(190, 196, 214));
    gfx_.circle(cx + R(16), cy - R(25), R(3.6f), rgba(32, 34, 46));
    gfx_.fillRectA(cx + R(10), cy - R(33), R(10), R(3), rgba(255, 255, 255), 120);
    gfx_.roundRect(cx - R(30), cy - R(14), R(28), R(6), R(2), rgba(20, 22, 30));
    gfx_.circle(cx - R(30), cy - R(34), R(2.6f), rgba(70, 150, 240));
    // Gamepad
    gfx_.roundRect(cx - R(36) + R(3), cy + R(6) + R(4), R(72), R(32), R(13), rgba(0, 0, 0, 55));
    gfx_.roundRect(cx - R(36), cy + R(6), R(72), R(32), R(13), rgba(38, 40, 54));
    gfx_.roundRect(cx - R(33), cy + R(9), R(66), R(26), R(11), rgba(68, 72, 96));
    SDL_Color dp = rgba(226, 229, 240);
    gfx_.roundRect(cx - R(29), cy + R(19), R(16), R(5), R(2), dp);
    gfx_.roundRect(cx - R(23.5f), cy + R(13.5f), R(5), R(16), R(2), dp);
    // Six face buttons (two rows of three)
    for (int r = 0; r < 2; ++r) {
        for (int c = 0; c < 3; ++c) {
            const float bx = cx + R(7 + c * 9), by = cy + R(16 + r * 9);
            gfx_.circle(bx, by, R(3.4f), (r == 0 && c == 0) ? rgba(230, 0, 18) : rgba(50, 54, 72));
        }
    }
}

void App::drawGwGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original cream handheld with a green LCD, a red accent and game buttons.
    gfx_.roundRect(cx - R(30) + R(3), cy - R(52) + R(4), R(60), R(104), R(14), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(30), cy - R(52), R(60), R(104), R(14), rgba(232, 228, 214));
    gfx_.roundRect(cx - R(27), cy - R(49), R(54), R(98), R(12), rgba(250, 247, 236));
    // Top red strip + LCD
    gfx_.roundRect(cx - R(27), cy - R(49), R(54), R(12), R(6), rgba(214, 44, 48));
    gfx_.fillRect(cx - R(27), cy - R(43), R(54), R(6), rgba(250, 247, 236));
    gfx_.roundRect(cx - R(22), cy - R(34), R(44), R(36), R(4), rgba(52, 62, 46));
    gfx_.roundRect(cx - R(19), cy - R(31), R(38), R(30), R(3), rgba(140, 168, 104));
    gfx_.fillRectA(cx - R(15), cy - R(27), R(12), R(3), rgba(220, 236, 180), 120);
    gfx_.fillRectA(cx - R(15), cy - R(21), R(24), R(3), rgba(60, 80, 50), 100);
    gfx_.fillRectA(cx - R(15), cy - R(15), R(18), R(3), rgba(60, 80, 50), 100);
    // D-pad + buttons
    SDL_Color dp = rgba(60, 56, 52);
    gfx_.roundRect(cx - R(21), cy + R(18), R(17), R(6), R(2), dp);
    gfx_.roundRect(cx - R(15.5f), cy + R(12.5f), R(6), R(17), R(2), dp);
    gfx_.circle(cx + R(9), cy + R(21), R(5.2f), rgba(214, 44, 48));
    gfx_.circle(cx + R(20), cy + R(13), R(5.2f), rgba(60, 56, 52));
    gfx_.circle(cx + R(20), cy + R(29), R(5.2f), rgba(214, 44, 48));
}

void App::drawPminiGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original tiny white handheld with a green-grey LCD and A/B buttons.
    gfx_.roundRect(cx - R(31) + R(3), cy - R(45) + R(4), R(62), R(90), R(18), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(31), cy - R(45), R(62), R(90), R(18), rgba(118, 106, 188));
    gfx_.roundRect(cx - R(28), cy - R(42), R(56), R(84), R(16), rgba(240, 238, 248));
    // Screen
    gfx_.roundRect(cx - R(21), cy - R(36), R(42), R(32), R(5), rgba(44, 48, 64));
    gfx_.roundRect(cx - R(18), cy - R(33), R(36), R(26), R(3), rgba(132, 164, 104));
    gfx_.fillRectA(cx - R(14), cy - R(29), R(11), R(3), rgba(210, 232, 180), 130);
    // D-pad (left) + A/B (right)
    SDL_Color dp = rgba(64, 58, 96);
    gfx_.roundRect(cx - R(20), cy + R(16), R(18), R(6), R(2), dp);
    gfx_.roundRect(cx - R(14), cy + R(10), R(6), R(18), R(2), dp);
    gfx_.circle(cx + R(13), cy + R(19), R(5.4f), rgba(230, 0, 18));
    gfx_.circle(cx + R(23), cy + R(9), R(5.4f), rgba(64, 58, 96));
    gfx_.circle(cx + R(4), cy + R(30), R(3.0f), rgba(64, 58, 96));
}

void App::drawGcGlyph(float cx, float cy, float s) {
    auto R = [s](float v) { return v * s; };
    // Original purple cube console with a top-loading lid + gamepad.
    gfx_.roundRect(cx - R(34) + R(3), cy - R(48) + R(4), R(68), R(50), R(9), rgba(0, 0, 0, 45));
    gfx_.roundRect(cx - R(34), cy - R(48), R(68), R(50), R(9), rgba(74, 62, 132));
    gfx_.roundRect(cx - R(31), cy - R(45), R(62), R(44), R(7), rgba(116, 98, 190));
    // Top disc lid, front slot and power LED
    gfx_.roundRect(cx - R(23), cy - R(40), R(46), R(14), R(4), rgba(48, 42, 86));
    gfx_.roundRect(cx - R(18), cy - R(37), R(36), R(8), R(3), rgba(160, 148, 222));
    gfx_.roundRect(cx - R(24), cy - R(18), R(48), R(7), R(2), rgba(34, 28, 66));
    gfx_.circle(cx + R(25), cy - R(40), R(2.4f), rgba(90, 220, 150));
    // Gamepad
    gfx_.roundRect(cx - R(30) + R(3), cy + R(8) + R(4), R(60), R(34), R(15), rgba(0, 0, 0, 55));
    gfx_.roundRect(cx - R(30), cy + R(8), R(60), R(34), R(15), rgba(72, 62, 124));
    gfx_.roundRect(cx - R(27), cy + R(11), R(54), R(28), R(13), rgba(108, 96, 168));
    gfx_.circle(cx - R(15), cy + R(25), R(5.2f), rgba(56, 50, 96));
    gfx_.circle(cx - R(15), cy + R(25), R(3.4f), rgba(196, 190, 224));
    gfx_.circle(cx + R(12), cy + R(20), R(4.4f), rgba(90, 200, 120));
    gfx_.circle(cx + R(22), cy + R(25), R(4.4f), rgba(240, 84, 84));
    gfx_.circle(cx + R(12), cy + R(30), R(4.4f), rgba(246, 210, 80));
    gfx_.circle(cx + R(2), cy + R(25), R(4.4f), rgba(110, 150, 240));
}

void App::drawAllConsolesGlyph(float cx, float cy, float s) {
    // 14 colourful tiles (one per system) in a 5 x 3 grid: every system at once.
    auto R = [s](float v) { return v * s; };
    const float t = 15.0f, gap = 3.5f;
    const int cols = 5, rows = 3;
    const float x0 = cx - (cols * t + (cols - 1) * gap) * 0.5f * s;
    const float y0 = cy - (rows * t + (rows - 1) * gap) * 0.5f * s;
    struct Tile {
        SDL_Color c;
        SDL_Color inner;
    };
    const Tile tiles[14] = {
        {rgba(206, 210, 222), rgba(120, 128, 150)},                // GB
        {rgba(164, 130, 244), rgba(96, 74, 168)},                  // GBC
        {rgba(230, 0, 18), rgba(255, 255, 255)},                   // NES
        {rgba(92, 132, 230), rgba(46, 78, 168)},                   // SNES
        {rgba(64, 178, 164), rgba(24, 104, 96)},                   // GBA
        {rgba(50, 54, 70), rgba(230, 0, 18)},                      // MD
        {rgba(196, 26, 40), rgba(255, 170, 160)},                  // VB
        {rgba(56, 150, 96), rgba(240, 200, 64)},                   // N64
        {rgba(36, 38, 50), rgba(230, 0, 18)},                      // Master System
        {rgba(44, 48, 64), rgba(70, 160, 164)},                    // Game Gear
        {rgba(32, 34, 46), rgba(190, 196, 214)},                   // Saturn
        {rgba(232, 228, 214), rgba(140, 168, 104)},                // Game & Watch
        {rgba(118, 106, 188), rgba(240, 238, 248)},                // Pokemon Mini
        {rgba(78, 66, 140), rgba(232, 226, 250)},                  // GameCube
    };
    for (int i = 0; i < 14; ++i) {
        const float tx = x0 + R((i % cols) * (t + gap));
        const float ty = y0 + R((i / cols) * (t + gap));
        gfx_.roundRect(tx, ty, R(t), R(t), R(4), tiles[i].c);
        gfx_.roundRect(tx + R(3.5f), ty + R(3.5f), R(t - 7), R(t - 7), R(2), tiles[i].inner);
    }
}

void App::drawConsoleGlyph(int consoleId, float cx, float cy, float s) {
    switch (consoleId) {
        case CON_ALL: drawAllConsolesGlyph(cx, cy, s * 1.05f); break;
        case CON_GB: drawGameboyGlyph(cx, cy, s, false); break;
        case CON_GBC: drawGameboyGlyph(cx, cy, s, true); break;
        case CON_NES: drawNesGlyph(cx, cy, s); break;
        case CON_SNES: drawSnesGlyph(cx, cy, s); break;
        case CON_GBA: drawGbaGlyph(cx, cy, s * 0.82f); break;
        case CON_MD: drawMdGlyph(cx, cy, s); break;
        case CON_VB: drawVbGlyph(cx, cy, s); break;
        case CON_N64: drawN64Glyph(cx, cy, s); break;
        case CON_SMS: drawSmsGlyph(cx, cy, s); break;
        case CON_GG: drawGgGlyph(cx, cy, s); break;
        case CON_SAT: drawSatGlyph(cx, cy, s); break;
        case CON_GW: drawGwGlyph(cx, cy, s); break;
        case CON_PMINI: drawPminiGlyph(cx, cy, s); break;
        case CON_GC: drawGcGlyph(cx, cy, s); break;
        default: drawGameboyGlyph(cx, cy, s, false); break;
    }
}

void App::drawConsoleBadge(float cx, float cy, float radius, int filter, bool focused) {
    float r = radius + (focused ? 3.0f : 0.0f);
    gfx_.circle(cx, cy, r, C_WHITE);
    gfx_.circle(cx, cy, r - 3.0f, rgba(22, 22, 28));
    if (filter == CON_ALL) drawAllConsolesGlyph(cx, cy, radius / 52.0f);
    else drawConsoleGlyph(filter, cx, cy, radius / 92.0f);
}

// ============================================================================
// Top-level render
// ============================================================================

void App::render() {
    switch (screen_) {
        case Screen::Splash:
            renderSplash();
            break;
        case Screen::Library:
            renderLibrary();
            break;
        case Screen::Game:
            if (rewindOverlayOpen_) {
                renderRewindPreview();
                renderRewindOverlay();
            } else {
                renderGame(false);
            }
            break;
        case Screen::Pause:
            renderPause();
            break;
        case Screen::Settings:
            renderSettings();
            if (capturing_) renderRemapOverlay();
            break;
        case Screen::Logs:
            renderLogs();
            break;
        case Screen::Achievements:
            renderAchievements();
            break;
        case Screen::Confirm:
            renderPause();
            gfx_.fillRectA(0, 0, Gfx::VW, Gfx::VH, C_BLACK, 110);
            renderConfirm();
            break;
    }
    if (screen_ != Screen::Splash) {
        renderToast();
        renderUnlockNotice();
    }
}

// ============================================================================
// Splash
// ============================================================================

void App::renderSplash() {
    // One badge per system (the same 14 as the console filter, in two
    // centred rows of 7), the list of systems and the version, on flat red.
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, C_RED);
    struct SplashSystem {
        int id;
        const char* name;
    };
    static const SplashSystem kSystems[14] = {
        {CON_GB, "Game Boy"},     {CON_GBC, "Game Boy Color"}, {CON_NES, "NES"},
        {CON_SNES, "SNES"},       {CON_GBA, "GBA"},           {CON_MD, "Mega Drive"},
        {CON_VB, "Virtual Boy"},  {CON_N64, "N64"},           {CON_SMS, "Master System"},
        {CON_GG, "Game Gear"},    {CON_SAT, "Saturn"},        {CON_GW, "Game & Watch"},
        {CON_PMINI, "Pokemon Mini"}, {CON_GC, "GameCube"}};
    const float step = 126.0f, badgeR = 31.0f;
    for (int i = 0; i < 14; ++i) {
        const int row = i / 7;
        const int inRow = 7;
        const int col = (row == 0) ? i : (i - 7);
        const float badgeY = (row == 0) ? 146.0f : 250.0f;
        const float cx = Gfx::VW * 0.5f + (static_cast<float>(col) - (inRow - 1) * 0.5f) * step;
        gfx_.circle(cx, badgeY, badgeR, C_WHITE);
        gfx_.circle(cx, badgeY, badgeR - 2.5f, rgba(22, 22, 28));
        drawConsoleGlyph(kSystems[i].id, cx, badgeY, badgeR / 92.0f);
        gfx_.text(FONT_BODY_BOLD, 12, kSystems[i].name, cx, badgeY + badgeR + 8.0f, rgba(255, 255, 255, 232), 1);
    }
    gfx_.text(FONT_BODY_BOLD, 64, "RETRO ONLINE", Gfx::VW * 0.5f, 384.0f, C_WHITE, 1);
    gfx_.fillRect(Gfx::VW * 0.5f - 48.0f, 474.0f, 96.0f, 4.0f, C_WHITE);
    {
        // With 13 systems the list does not fit on one line: split it at the
        // middle separator ("  ·  ", U+00B7) into two centred lines.
        const std::string all = i18n::tr("splash.systems");
        std::vector<std::string> items;
        size_t start = 0;
        while (start < all.size()) {
            size_t p = all.find("\xC2\xB7", start);
            if (p == std::string::npos) p = all.size();
            std::string it = all.substr(start, p - start);
            size_t a = it.find_first_not_of(' ');
            size_t b = it.find_last_not_of(' ');
            if (a != std::string::npos) items.push_back(it.substr(a, b - a + 1));
            if (p == all.size()) break;
            start = p + 2;
        }
        std::string l1, l2;
        for (size_t i = 0; i < items.size(); ++i) {
            std::string& dst = (i < 7) ? l1 : l2;
            if (!dst.empty()) dst += "  \xC2\xB7  ";
            dst += items[i];
        }
        gfx_.text(FONT_BODY, 17, l1, Gfx::VW * 0.5f, 488.0f, rgba(255, 255, 255, 236), 1);
        if (!l2.empty())
            gfx_.text(FONT_BODY, 17, l2, Gfx::VW * 0.5f, 514.0f, rgba(255, 255, 255, 236), 1);
    }
    gfx_.text(FONT_BODY, 16, std::string("v") + kAppVersion, Gfx::VW * 0.5f, 654.0f, rgba(255, 255, 255, 170), 1);
}

// ============================================================================
// Library (console-style game wall)
// ============================================================================

void App::renderEmptyState(const char* title, const char* line1, const char* line2, const char* line3) {
    float cx = kGridX + (Gfx::VW - kGridX) * 0.5f;
    gfx_.text(FONT_BODY_BOLD, 38, title, cx, 210, C_WHITE, 1);
    gfx_.fillRect(cx - 36, 268, 72, 4, C_RED);
    gfx_.text(FONT_BODY, 23, line1, cx, 304, C_SOFT, 1);
    if (line2 && *line2) {
        float tw = gfx_.textWidth(FONT_BODY_BOLD, 26, line2);
        float w = tw + 56, x = cx - w * 0.5f;
        gfx_.roundRect(x, 356, w, 52, kRadiusRow, rgba(12, 12, 16));
        gfx_.text(FONT_BODY_BOLD, 26, line2, cx, 364, C_WHITE, 1);
    }
    if (line3 && *line3) gfx_.text(FONT_BODY, 22, line3, cx, 432, C_MUTED, 1);
}

void App::renderPlaceholder(const GameEntry& g, float x, float y, float w, float h) {
    const int con = g.consoleId();
    SDL_Color bg = rgba(70, 70, 82), c1 = rgba(130, 134, 150, 60), c2 = rgba(130, 134, 150, 45);
    const char* badge = "GB";
    switch (con) {
        case CON_NES: bg = rgba(86, 42, 50); c1 = rgba(210, 90, 100, 55); c2 = rgba(210, 90, 100, 45); badge = "NES"; break;
        case CON_SNES: bg = rgba(44, 58, 104); c1 = rgba(110, 150, 240, 60); c2 = rgba(110, 150, 240, 45); badge = "SNES"; break;
        case CON_GBA: bg = rgba(40, 84, 96); c1 = rgba(90, 200, 190, 55); c2 = rgba(90, 200, 190, 40); badge = "GBA"; break;
        case CON_MD: bg = rgba(40, 42, 56); c1 = rgba(230, 60, 70, 50); c2 = rgba(230, 60, 70, 40); badge = "MD"; break;
        case CON_VB: bg = rgba(92, 18, 28); c1 = rgba(255, 90, 90, 55); c2 = rgba(255, 90, 90, 45); badge = "VB"; break;
        case CON_N64: bg = rgba(26, 78, 54); c1 = rgba(120, 220, 140, 55); c2 = rgba(120, 220, 140, 45); badge = "N64"; break;
        case CON_SMS: bg = rgba(34, 36, 48); c1 = rgba(230, 60, 70, 50); c2 = rgba(230, 60, 70, 40); badge = "SMS"; break;
        case CON_GG: bg = rgba(24, 46, 54); c1 = rgba(70, 190, 200, 55); c2 = rgba(70, 190, 200, 45); badge = "GG"; break;
        case CON_SAT: bg = rgba(30, 34, 58); c1 = rgba(120, 150, 240, 55); c2 = rgba(120, 150, 240, 45); badge = "SAT"; break;
        case CON_GW: bg = rgba(74, 68, 52); c1 = rgba(220, 200, 140, 55); c2 = rgba(220, 200, 140, 45); badge = "G&W"; break;
        case CON_PMINI: bg = rgba(58, 48, 92); c1 = rgba(190, 150, 240, 55); c2 = rgba(190, 150, 240, 45); badge = "PM"; break;
        case CON_GC: bg = rgba(52, 44, 100); c1 = rgba(150, 130, 240, 55); c2 = rgba(150, 130, 240, 45); badge = "GC"; break;
        case CON_GBC: bg = rgba(76, 50, 126); c1 = rgba(120, 84, 200, 70); c2 = rgba(120, 84, 200, 55); badge = "GBC"; break;
        default: break;
    }
    gfx_.fillRect(x, y, w, h, bg);
    gfx_.circle(x + w - 30, y + h - 40, w * 0.32f, c1);
    gfx_.circle(x + 24, y + h - 20, w * 0.2f, c2);
    const float gs = w / 300.0f;
    const bool flat = con == CON_MD || con == CON_VB || con == CON_N64 || con == CON_SMS || con == CON_GG ||
                      con == CON_SAT || con == CON_GW || con == CON_PMINI || con == CON_GC;
    if (con == CON_ALL) drawAllConsolesGlyph(x + w * 0.5f, y + h * 0.5f, gs * 3.0f);
    else drawConsoleGlyph(con, x + w * 0.5f, y + h * 0.5f + (flat ? 0.0f : 6.0f), gs);

    float tw = gfx_.textWidth(FONT_BODY_BOLD, 16, badge);
    float bw = tw + 24;
    gfx_.roundRect(x + 14, y + 14, bw, 28, 6, C_RED);
    gfx_.text(FONT_BODY_BOLD, 16, badge, x + 14 + bw * 0.5f, y + 19.5f, C_WHITE, 1);
}

void App::renderTile(GameEntry& g, float x, float y, float size, bool selected, float scale) {
    float s = size * (selected ? scale : 1.0f);
    float cx = x + size * 0.5f;
    float cy = y + size * 0.5f;
    float tx = cx - s * 0.5f;
    float ty = cy - s * 0.5f;

    if (selected) {
        // Thin white frame behind the enlarged tile (acts as a focus ring).
        gfx_.roundRect(tx - 4.0f, ty - 4.0f, s + 8.0f, s + 8.0f, 5.0f, C_WHITE);
        gfx_.fillRectA(tx + 8, ty + 12, s, s, C_BLACK, 110);
        gfx_.fillRectA(tx + 16, ty + 24, s, s, C_BLACK, 70);
    }
    gfx_.fillRect(tx, ty, s, s, rgba(36, 36, 42));
    if (g.cover) {
        int tw = 0, th = 0;
        SDL_QueryTexture(g.cover, nullptr, nullptr, &tw, &th);
        if (tw > 0 && th > 0) {
            float ar = static_cast<float>(tw) / static_cast<float>(th);
            float dw = s, dh = s / ar;
            if (dh > s) {
                dh = s;
                dw = s * ar;
            }
            gfx_.drawTexture(g.cover, tx + (s - dw) * 0.5f, ty + (s - dh) * 0.5f, dw, dh, selected ? 255 : 240, true);
        }
    } else {
        renderPlaceholder(g, tx, ty, s, s);
    }

    // Suspend point indicator (small red badge with a white clock dot).
    if (hasAutoState(g)) {
        float bx = tx + s - 26.0f, by = ty + 26.0f;
        gfx_.circle(bx, by, 15.0f, rgba(0, 0, 0, 110));
        gfx_.circle(bx, by, 12.5f, C_RED);
        drawSidebarIcon(1, bx, by, C_WHITE, C_RED);
    }

    // Favourite indicator (gold star on a dark disc, top-left corner).
    if (isFavorite(g.base)) {
        float fx = tx + 26.0f, fy = ty + 26.0f;
        gfx_.circle(fx, fy, 16.0f, rgba(0, 0, 0, 120));
        gfx_.circle(fx, fy, 14.0f, rgba(24, 24, 30, 235));
        drawStar(gfx_, fx, fy, 10.5f, C_YELLOW);
    }
}

void App::renderLibrary() {
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, C_BG);
    drawPatternDots(gfx_, kGridX, 0, Gfx::VW - kGridX, Gfx::VH, 9);

    // Covers live in covers/<sistema>/<rom>.png so games with the same file
    // name on different systems (e.g. DuckTales on GB and NES) can have their
    // own cover. Covers/<rom>.png is still accepted as a legacy fallback.
    auto ensureCover = [this](GameEntry& g) {
        if (g.coverTried) return;
        g.coverTried = true;
        const std::string covers = fsx::path_join(fsx::home_dir(), "covers");
        const std::string paths[2] = {
            fsx::path_join(fsx::path_join(covers, consoleKey(g.consoleId())), g.base + ".png"),
            fsx::path_join(covers, g.base + ".png"),
        };
        for (const std::string& cp : paths) {
            SDL_RWops* rw = SDL_RWFromFile(cp.c_str(), "rb");
            if (!rw) continue;
            SDL_Surface* s = IMG_Load_RW(rw, 1);
            if (!s) continue;
            g.cover = gfx_.createTextureFromSurface(s);
            SDL_FreeSurface(s);
            if (g.cover) {
                SDL_SetTextureBlendMode(g.cover, SDL_BLENDMODE_BLEND);
                return;
            }
        }
    };

    int n = static_cast<int>(filtered_.size());
    if (games_.empty()) {
        renderEmptyState(i18n::tr("lib.empty.title"), i18n::tr("lib.empty.line1"), i18n::tr("lib.empty.line2"),
                         i18n::tr("lib.empty.line3"));
    } else if (n == 0) {
        if (libraryMode_ == 1) {
            renderEmptyState(i18n::tr("lib.nosuspend.title"), i18n::tr("lib.nosuspend.line1"),
                             i18n::tr("lib.nosuspend.line2"), i18n::tr("lib.nosuspend.line3"));
        } else if (settings_.favorites_only) {
            renderEmptyState(i18n::tr("lib.favempty.title"), i18n::tr("lib.favempty.line1"),
                             i18n::tr("lib.favempty.line2"), i18n::tr("lib.favempty.line3"));
        } else {
            renderEmptyState(i18n::tr("lib.nofilter.title"), i18n::tr("lib.nofilter.line1"),
                             i18n::tr("lib.nofilter.line2"), "");
        }
    } else {
        int rows = (n + 3) / 4;
        const float kTopPad = 20.0f;
        // Non-selected tiles first, then the enlarged selected tile on top.
        for (int r = 0; r < rows; ++r) {
            float ty = kTopPad + r * kTile - scrollY_;
            if (ty > Gfx::VH || ty + kTile < 0) continue;
            for (int c = 0; c < 4; ++c) {
                int idx = r * 4 + c;
                if (idx >= n) break;
                if (idx == selected_) continue;
                GameEntry& g = games_[filtered_[idx]];
                ensureCover(g);
                renderTile(g, kGridX + c * kTile, ty, kTile, false, 1.0f);
            }
        }
        {
            int idx = selected_;
            GameEntry& g = games_[filtered_[idx]];
            ensureCover(g);
            float ty = kTopPad + (idx / 4) * kTile - scrollY_;
            renderTile(g, kGridX + (idx % 4) * kTile, ty, kTile, true, selPop_);
        }
    }

    // ---- Left red sidebar ----
    gfx_.fillRect(0, 0, kSidebarW, Gfx::VH, C_RED);
    // Soft shadow to the right of the bar
    for (int i = 0; i < 6; ++i) {
        gfx_.fillRectA(kSidebarW + i * 2.0f, 0, 2.0f, Gfx::VH, C_BLACK, 46 - i * 7);
    }
    auto filterLabel = [this]() -> std::string { return consoleName(settings_.library_filter); };
    // Top-left badge = console selector (shows the active library filter).
    drawConsoleBadge(kSidebarW * 0.5f, 52, 27.0f, settings_.library_filter,
                     sidebarFocus_ && sidebarIndex_ == 0);

    const float iconY[3] = {474.0f, 540.0f, 606.0f};
    const char* iconLabelKeys[3] = {"sidebar.library", "sidebar.suspend", "sidebar.settings"};
    std::string iconLabels[3] = {i18n::tr(iconLabelKeys[0]), i18n::tr(iconLabelKeys[1]),
                                 i18n::tr(iconLabelKeys[2])};
    for (int i = 0; i < 3; ++i) {
        bool active = sidebarFocus_ ? (sidebarIndex_ == i + 1)
                                    : (i == libraryMode_ || (i == 2 && screen_ == Screen::Settings));
        if (active) gfx_.roundRect(kSidebarW * 0.5f - 29, iconY[i] - 29, 58, 58, 12, C_WHITE);
        drawSidebarIcon(i, kSidebarW * 0.5f, iconY[i], active ? C_RED : C_WHITE, active ? C_WHITE : C_RED);
    }
    if (sidebarFocus_) {
        std::string label;
        float pillCy = 52.0f;
        if (sidebarIndex_ == 0) {
            label = i18n::trf("sidebar.console_value", filterLabel().c_str());
        } else {
            int i = sidebarIndex_ - 1;
            label = iconLabels[i];
            pillCy = iconY[i];
        }
        float tw = gfx_.textWidth(FONT_BODY_BOLD, 22, label);
        float w = tw + 34;
        gfx_.roundRect(kSidebarW + 14, pillCy - 23, w, 46, kRadiusRow, C_WHITE);
        gfx_.text(FONT_BODY_BOLD, 22, label, kSidebarW + 14 + 17, pillCy - 14, C_RED);
    }

    // ---- Crash notice ----
    if (previousCrash_ && !sidebarFocus_) {
        const char* msg = i18n::tr("lib.crash_banner");
        float tw = gfx_.textWidth(FONT_BODY_BOLD, 16, msg);
        float w = tw + 54;
        gfx_.roundRect(kGridX + 16, 12, w, 36, kRadiusRow, rgba(16, 16, 20, 225));
        gfx_.circle(kGridX + 36, 30, 6, C_YELLOW);
        gfx_.text(FONT_BODY_BOLD, 16, msg, kGridX + 52, 20, C_SOFT);
    }

    // ---- Bottom info bar + hints ----
    // Only over the cover area: the red sidebar stays clean at the bottom too.
    drawBottomFade(128.0f, kGridX, static_cast<float>(Gfx::VW) - kGridX);
    if (n > 0 && !sidebarFocus_) {
        const GameEntry& g = games_[filtered_[selected_]];
        std::string title = gfx_.ellipsize(FONT_BODY_BOLD, 27, g.title, 560.0f);
        gfx_.text(FONT_BODY_BOLD, 27, title, kGridX + 22, 642, C_WHITE);
        std::string sub = g.nes ? "NES (Famicom)"
                                : g.snes ? "SNES (Super Famicom)"
                                         : g.gba ? "Game Boy Advance"
                                                 : g.md ? "Mega Drive / Genesis"
                                                        : g.sms ? "Master System"
                                                                : g.gg ? "Game Gear"
                                                                       : g.vb ? "Virtual Boy"
                                                                              : g.n64 ? "Nintendo 64"
                                                                                      : g.sat ? "Sega Saturn"
                                                                                              : g.gw ? "Game & Watch"
                                                                                                     : g.pmini
                                                                                                           ? "Pokémon Mini"
                                                                                                           : g.gc
                                                                                                                                                              ? "Nintendo GameCube (Dolphin NX)"
                                                                                                           : (g.cgb
                                                                                                                  ? "Game Boy Color"
                                                                                                                  : "Game Boy");
        if (isFavorite(g.base)) {
            sub += "  ·  ";
            sub += i18n::tr("lib.favorite");
        }
        if (hasAutoState(g)) {
            sub += "  ·  ";
            sub += i18n::tr("lib.auto_available");
        }
        gfx_.text(FONT_BODY, 17, sub, kGridX + 23, 678, rgba(225, 225, 232, 225));
    }
    float hx = Gfx::VW - 26;
    if (sidebarFocus_) {
        hx = renderNsHintRight(hx, 674, "B", i18n::tr("common.back"));
        if (sidebarIndex_ == 0) {
            hx = renderNsHintRight(hx, 674, "A", i18n::tr("common.select"));
            renderNsHintRight(hx, 674, "<>", i18n::tr("common.change"));
        } else if (sidebarIndex_ == 3) {
            renderNsHintRight(hx, 674, "A", i18n::tr("common.open"));
        } else {
            renderNsHintRight(hx, 674, "A", i18n::tr("common.enter"));
        }
    } else {
        hx = renderNsHintRight(hx, 674, "B", i18n::tr("lib.hint.exit"));
        hx = renderNsHintRight(hx, 674, "Y", i18n::trf("lib.hint.console", filterLabel().c_str()));
        hx = renderNsHintRight(hx, 674, "ZL", i18n::tr("lib.hint.favorite"));
        const char* sortTxt = i18n::tr(settings_.sort_mode == 0 ? "lib.sort.az" : "lib.sort.recent");
        hx = renderNsHintRight(hx, 674, "X", i18n::trf("lib.hint.sort", sortTxt));
        renderNsHintRight(hx, 674, "A", i18n::tr("lib.hint.start"));
    }
    if (consoleMenuOpen_) renderConsoleMenu();
}

// Small dropdown anchored next to the console badge (opened with A on the
// badge or Y in the library). Only consoles with at least one ROM are listed.
void App::renderConsoleMenu() {
    std::vector<int> av = availableConsoles();
    if (av.empty()) return;
    const float px = 120.0f, py = 20.0f, pw = 424.0f, headerH = 44.0f, padB = 36.0f;
    // Rows shrink when many systems have games so the menu always fits on screen.
    const float avail = std::max(200.0f, static_cast<float>(Gfx::VH) - py - 16.0f - headerH - padB);
    const float rowH = std::min(48.0f, avail / static_cast<float>(av.size()));
    const float ph = headerH + static_cast<float>(av.size()) * rowH + padB;
    // Soft two-step shadow (no hard outline, no nested card).
    gfx_.roundRect(px - 4, py + 8, pw + 8, ph + 2, kRadiusPanel + 4, rgba(0, 0, 0, 26));
    gfx_.roundRect(px - 2, py + 4, pw + 4, ph + 4, kRadiusPanel + 2, rgba(0, 0, 0, 44));
    gfx_.roundRect(px, py, pw, ph, kRadiusPanel, rgba(22, 22, 28, 252));
    gfx_.text(FONT_BODY_BOLD, 14, i18n::tr("console.menu.title"), px + 20, py + 14, rgba(170, 172, 188));
    gfx_.fillRect(px + 20, py + headerH - 6, pw - 40, 1.0f, rgba(255, 255, 255, 22));
    const int cur = settings_.library_filter;
    for (int i = 0; i < static_cast<int>(av.size()); ++i) {
        const int id = av[i];
        const float ry = py + headerH + static_cast<float>(i) * rowH;
        const bool sel = (i == consoleMenuIndex_);
        if (sel) gfx_.roundRect(px + 8, ry + 2, pw - 16, rowH - 4, kRadiusRow, C_ROW_SEL);
        drawConsoleBadge(px + 40, ry + rowH * 0.5f, 16.0f, id, false);
        const std::string name = consoleName(id);
        gfx_.text(sel ? FONT_BODY_BOLD : FONT_BODY, 22, name, px + 68, ry + (rowH - 26.0f) * 0.5f, sel ? C_INK : C_SOFT);
        const std::string count = std::to_string(consoleGameCount(id));
        const float countRight = px + pw - (id == cur ? 44.0f : 20.0f);
        gfx_.text(FONT_BODY, 18, count, countRight, ry + (rowH - 21.0f) * 0.5f, sel ? C_INK_SOFT : rgba(158, 158, 170), 2);
        // Current console: dot + (when selected) dark text ring = not colour alone.
        if (id == cur) gfx_.circle(px + pw - 26.0f, ry + rowH * 0.5f, 5.0f, C_RED);
    }
    gfx_.text(FONT_BODY, 14, i18n::tr("console.menu.hint"), px + 20, py + ph - 26, rgba(150, 152, 168));
}

// ============================================================================
// Game
// ============================================================================

void App::renderGame(bool dim) {
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, rgba(36, 36, 41));
    drawPatternDots(gfx_, 0, 0, Gfx::VW, Gfx::VH, 8);

    int fw = core_.frameWidth(), fh = core_.frameHeight();
    if (core_.loaded() && core_.pixels() && fw > 0 && fh > 0) {
        // Keep the streaming texture in sync with the core's frame size (cores
        // like N64/MD/VB can report a resolution different from the one at load).
        int tw = 0, th = 0;
        if (frameTex_) SDL_QueryTexture(frameTex_, nullptr, nullptr, &tw, &th);
        if (!frameTex_ || tw != fw || th != fh) {
            if (frameTex_) SDL_DestroyTexture(frameTex_);
            frameTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, fw, fh);
            if (frameTex_) SDL_SetTextureBlendMode(frameTex_, SDL_BLENDMODE_NONE);
            fsx::log_msg("render: frameTex recreada (%dx%d)", fw, fh);
        }
        if (!frameTex_) return;
        if (SDL_UpdateTexture(frameTex_, nullptr, core_.pixels(), core_.framePitch()) != 0) {
            static bool logged = false;
            if (!logged) {
                logged = true;
                fsx::log_msg("render: SDL_UpdateTexture fallo: %s", SDL_GetError());
            }
        }
        float wv = Gfx::VW, hv = Gfx::VH;
        switch (settings_.scale_mode) {
            case 0: { // integer pixel scale in physical pixels
                if (core_.isN64()) {
                    // The N64 core renders 640x480 (4:3): an integer 1x scale
                    // would be tiny in 720p, so use the 4:3 fit instead.
                    hv = Gfx::VH;
                    wv = hv * 4.0f / 3.0f;
                    break;
                }
                int k = std::max(1, static_cast<int>(std::floor(static_cast<float>(gfx_.outH()) / fh)));
                wv = static_cast<float>(fw * k) / gfx_.scale();
                hv = static_cast<float>(fh * k) / gfx_.scale();
                break;
            }
            case 1:
                hv = Gfx::VH;
                if (core_.isNes())
                    // NES pixels are 8:7 PAR (256x224 -> ~1.31:1, close to 4:3).
                    wv = hv * (static_cast<float>(fw) * 8.0f / 7.0f) / static_cast<float>(fh);
                else if (core_.isSnes())
                    wv = hv * 4.0f / 3.0f; // SNES standard 4:3 display
                else
                    // Game Boy / GBC (10:9) and GBA (3:2): native frame ratio.
                    wv = hv * static_cast<float>(fw) / static_cast<float>(fh);
                break;
            case 2:
                hv = Gfx::VH;
                wv = hv * 4.0f / 3.0f;
                break;
            default:
                wv = Gfx::VW;
                hv = Gfx::VH;
                break;
        }
        float x = (Gfx::VW - wv) * 0.5f;
        float y = (Gfx::VH - hv) * 0.5f;
        gfx_.fillRectA(x - 3, y - 3, wv + 6, hv + 6, C_BLACK, 120);

        // Shader selection:
        //   0 Nitido, 1 Suave -> direct texture upload (nearest / linear)
        //   2 Scanlines, 3 Rejilla LCD, 4 Pixel Transparency -> software post-process
        // Ghosting (settings_.ghost) can be added on top of any of them.
        static const float kGhostAmounts[] = {0.0f, 0.25f, 0.40f, 0.55f};
        int ghostIdx = std::max(0, std::min(settings_.ghost, kGhostCount - 1));
        float ghost = kGhostAmounts[ghostIdx];
        // The software post-processing shaders are designed for low-res 2D
        // frames; skip them for the 640x480 N64 GL output (direct texture).
        bool effects = (settings_.shader >= 2 || ghost > 0.0f) && !core_.isN64();
        bool drawn = false;
        if (effects) {
            int mode = settings_.shader >= 2 ? settings_.shader - 1 : 0; // 1 scanlines, 2 grid, 3 pixel transparency
            float intensity = static_cast<float>(std::max(0, std::min(settings_.shader_intensity, 100))) / 100.0f;
            SDL_Texture* fx = shader_.process(core_.pixels(), fw, fh, gfx_.outH(), mode, ghost, intensity);
            if (fx) {
                gfx_.drawTextureOpaque(fx, x, y, wv, hv, true);
                drawn = true;
            } else {
                static bool loggedFail = false;
                if (!loggedFail) {
                    loggedFail = true;
                    fsx::log_msg("render: FrameShader::process devolvio null; se usa el trazado directo");
                }
            }
        }
        if (!drawn) gfx_.drawTextureOpaque(frameTex_, x, y, wv, hv, settings_.shader == 1);

        if (!dim) {
            if (settings_.show_fps) {
                char buf[48];
                snprintf(buf, sizeof(buf), "%.1f FPS", fpsAvg_ > 0.0 ? fpsAvg_ : core_.fps());
                float tw = gfx_.textWidth(FONT_BODY_BOLD, 17, buf);
                gfx_.roundRect(18, 16, tw + 30, 34, 8, rgba(16, 16, 20, 200));
                gfx_.text(FONT_BODY_BOLD, 17, buf, 33, 23, C_TEXT);
            }
            if (linkActive()) {
                // Game Link over network status pill (top-left, below the FPS pill).
                bool lc = core_.linkConnected();
                std::string t;
                if (settings_.link_mode == 1) {
                    std::string lip = localIp();
                    t = i18n::trf("game.link.server", std::max(56400, std::min(settings_.link_port, 56409)),
                                  lip.empty() ? i18n::tr("link.ip_unknown") : lip.c_str());
                } else if (settings_.link_mode == 2) {
                    t = i18n::trf("game.link.client", linkTargetIp().c_str(), settings_.link_port);
                } else {
                    // Local wireless: room address (ours when hosting, the AP's when joined).
                    const std::string room = settings_.link_mode == 3 ? ldnMyIp_ : ldn_.hostIp();
                    t = i18n::trf("game.link.ldn", room.empty() ? "?" : room.c_str());
                }
                t += "  ·  ";
                const bool waiting = settings_.link_mode == 1 || settings_.link_mode == 3;
                t += i18n::tr(lc ? "game.link.connected" : (waiting ? "game.link.waiting" : "game.link.connecting"));
                float ly = settings_.show_fps ? 56.0f : 16.0f;
                float tw = gfx_.textWidth(FONT_BODY_BOLD, 16, t);
                gfx_.roundRect(18, ly, tw + 30, 34, 8, lc ? rgba(18, 96, 46, 225) : rgba(16, 16, 20, 205));
                gfx_.text(FONT_BODY_BOLD, 16, t, 33, ly + 7.5f, lc ? C_WHITE : C_SOFT);
            }
            if (netplaySession_ && netplay_.isRunning()) {
                const bool npWaiting = netplay_.remotePaused() || !netplay_.frameReady();
                const std::string t = i18n::trf("game.netplay.pill", netplay_.playerIndex() + 1);
                float ly = settings_.show_fps ? 56.0f : 16.0f;
                float tw = gfx_.textWidth(FONT_BODY_BOLD, 16, t);
                gfx_.roundRect(18, ly, tw + 30, 34, 8, npWaiting ? rgba(16, 16, 20, 205) : rgba(18, 96, 46, 225));
                gfx_.text(FONT_BODY_BOLD, 16, t, 33, ly + 7.5f, npWaiting ? C_SOFT : C_WHITE);
            }
            if (fastForward_ && screen_ == Screen::Game) {
                const char* t = i18n::tr("game.ff");
                float tw = gfx_.textWidth(FONT_BODY_BOLD, 17, t);
                gfx_.roundRect(Gfx::VW - 18 - tw - 34, 16, tw + 34, 34, 8, C_WHITE);
                gfx_.text(FONT_BODY_BOLD, 17, t, Gfx::VW - 18 - 17, 23, C_RED, 2);
            }
        }
    } else if (!dim) {
        gfx_.text(FONT_BODY_BOLD, 26, i18n::tr("game.loading"), Gfx::VW * 0.5f, Gfx::VH * 0.5f - 16, C_MUTED, 1);
    }
    if (!dim && netplaySession_ && !netplayOverlay_.empty()) {
        // Persistent netplay banner: waiting for the peer / handshake / remote
        // input / remote pause. Drawn over the game frame (also before the
        // first frame has been rendered, where only the background is shown).
        const bool waitingPeer = !netplay_.isRunning();
        const float w = std::min(Gfx::VW - 140.0f, 860.0f);
        const float h = waitingPeer ? 94.0f : 62.0f;
        const float x = (Gfx::VW - w) * 0.5f, y = 92.0f;
        gfx_.roundRect(x + 2, y + 3, w, h, 16.0f, rgba(0, 0, 0, 70));
        gfx_.roundRect(x, y, w, h, 16.0f, rgba(12, 12, 16, 236));
        gfx_.text(FONT_BODY_BOLD, 22, netplayOverlay_.c_str(), Gfx::VW * 0.5f, y + 14.0f, C_WHITE, 1);
        if (waitingPeer) {
            gfx_.text(FONT_BODY, 17, i18n::tr("game.netplay.cancel_hint"), Gfx::VW * 0.5f, y + 54.0f,
                      rgba(206, 208, 222), 1);
        }
    }
    if (dim) gfx_.fillRectA(0, 0, Gfx::VW, Gfx::VH, C_BLACK, 198);
}

// Full-screen preview of the snapshot currently selected in the rewind
// timeline, so the screen shows exactly the position that will be restored.
void App::renderRewindPreview() {
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, rgba(36, 36, 41));
    drawPatternDots(gfx_, 0, 0, Gfx::VW, Gfx::VH, 8);
    const int n = static_cast<int>(rewindSnaps_.size());
    if (n <= 0) return;
    const int idx = std::max(0, std::min(rewindIndex_, n - 1));
    const RewindSnapshot& s = rewindSnaps_[idx];
    if (s.preview.empty() || s.previewW <= 0 || s.previewH <= 0) return;
    if (rewindPreviewSel_ != idx || !rewindPreviewTex_) {
        clearRewindPreviewTexture();
        rewindPreviewTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, s.previewW,
                                              s.previewH);
        if (!rewindPreviewTex_) return;
        SDL_SetTextureBlendMode(rewindPreviewTex_, SDL_BLENDMODE_NONE);
        if (SDL_UpdateTexture(rewindPreviewTex_, nullptr, s.preview.data(), s.previewW * 4) != 0) {
            clearRewindPreviewTexture();
            return;
        }
        rewindPreviewSel_ = idx;
    }
    const float fw = static_cast<float>(s.previewW), fh = static_cast<float>(s.previewH);
    float dar = fw / fh;
    if (core_.isNes()) dar = fw * (8.0f / 7.0f) / fh;
    else if (core_.isSnes()) dar = 4.0f / 3.0f;
    float wv = Gfx::VW, hv = wv / dar;
    if (hv > Gfx::VH) {
        hv = Gfx::VH;
        wv = hv * dar;
    }
    const float x = (Gfx::VW - wv) * 0.5f, y = (Gfx::VH - hv) * 0.5f;
    gfx_.fillRectA(x - 3, y - 3, wv + 6, hv + 6, C_BLACK, 120);
    gfx_.drawTextureOpaque(rewindPreviewTex_, x, y, wv, hv, false);
}

// NSO-style rewind timeline: bottom panel with the periodic snapshots
// (thumbnail + age). The selected card (rewindIndex_) has a white frame.
void App::renderRewindOverlay() {
    const int n = static_cast<int>(rewindSnaps_.size());
    if (n <= 0) return;
    // Panel
    gfx_.fillRectA(0, 500, Gfx::VW, 220, C_BLACK, 218);
    gfx_.fillRect(0, 500, Gfx::VW, 1.0f, rgba(255, 255, 255, 45));
    gfx_.text(FONT_BODY_BOLD, 25, i18n::tr("rewind.title"), 36, 513, C_WHITE);
    float hx = Gfx::VW - 26;
    hx = renderNsHintRight(hx, 516, "B", i18n::tr("rewind.hint.cancel"));
    hx = renderNsHintRight(hx, 516, "A", i18n::tr("rewind.hint.confirm"));
    renderNsHintRight(hx, 516, "<>", i18n::tr("common.move"));

    const float cardW = 138.0f, gap = 8.0f, cardsY = 554.0f, cardH = 148.0f;
    const float totalW = n * cardW + (n - 1) * gap;
    const float x0 = (Gfx::VW - totalW) * 0.5f;
    const int selIdx = std::max(0, std::min(rewindIndex_, n - 1));
    for (int i = 0; i < n; ++i) {
        const float cx = x0 + i * (cardW + gap);
        const bool sel = (i == selIdx);
        if (sel) gfx_.roundRect(cx - 3.0f, cardsY - 3.0f, cardW + 6.0f, cardH + 6.0f, kRadiusRow + 3.0f, C_WHITE);
        gfx_.roundRect(cx, cardsY, cardW, cardH, kRadiusRow, sel ? rgba(38, 38, 46, 255) : rgba(28, 28, 34, 235));
        const float tx = cx + 8.0f, ty = cardsY + 6.0f, tw = cardW - 16.0f, th = 110.0f;
        if (i < static_cast<int>(rewindThumbTex_.size()) && rewindThumbTex_[i]) {
            gfx_.drawTexture(rewindThumbTex_[i], tx, ty, tw, th, sel ? 255 : 190, true);
        } else {
            gfx_.fillRect(tx, ty, tw, th, rgba(18, 18, 24));
        }
        const RewindSnapshot& s = rewindSnaps_[i];
        const int ageSec = rewindOpenMs_ > s.timeMs ? static_cast<int>((rewindOpenMs_ - s.timeMs + 500) / 1000) : 0;
        const std::string label = ageSec <= 0 ? i18n::tr("rewind.now") : i18n::trf("rewind.seconds_ago", ageSec);
        gfx_.text(FONT_BODY_BOLD, 16, label.c_str(), cx + cardW * 0.5f, cardsY + 121.0f,
                  sel ? C_WHITE : rgba(200, 202, 214), 1);
    }
}

// ============================================================================
// Pause menu
// ============================================================================

void App::renderPause() {
    // ---- Blurred game frame as backdrop ----
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, rgba(10, 10, 14));
    if (pauseBgTex_) gfx_.drawTextureOpaque(pauseBgTex_, 0, 0, Gfx::VW, Gfx::VH, true);
    gfx_.fillRectA(0, 0, Gfx::VW, Gfx::VH, C_BLACK, 52);
    // Darker on the far left and at the bottom.
    for (int i = 0; i < 8; ++i) {
        float t = 1.0f - static_cast<float>(i) / 8.0f;
        gfx_.fillRectA(i * 12.0f, 0, 12.0f, Gfx::VH, C_BLACK, static_cast<int>(80.0f * t * t));
    }
    drawBottomFade(160.0f);

    // ---- Top-left player badge ----
    drawBadge(50, 46, 25.0f);
    gfx_.text(FONT_BODY_BOLD, 21, (netplaySession_ && netplay_.playerIndex() == 1) ? "P2" : "P1", 86, 27, C_WHITE);
    gfx_.text(FONT_BODY, 19, "Retro Online", 86, 54, rgba(234, 234, 240, 230));
    if (linkActive()) {
        bool lc = core_.linkConnected();
        std::string ls = i18n::tr(linkModeKey(settings_.link_mode));
        ls += "  ·  ";
        const bool waiting = settings_.link_mode == 1 || settings_.link_mode == 3;
        ls += i18n::tr(lc ? "game.link.connected" : (waiting ? "game.link.waiting" : "game.link.connecting"));
        gfx_.text(FONT_BODY, 17, ls, 86, 82, lc ? rgba(170, 245, 190) : rgba(234, 234, 240, 205));
    }

    // ---- Centre divider ----
    gfx_.fillRectA(650, 26, 2, Gfx::VH - 52, C_WHITE, 165);

    const bool slotsMode = (pauseIndex_ == 1 || pauseIndex_ == 2);

    // ---- Left column: menu, right-aligned against the divider ----
    const float menuRight = 616.0f, startY = 200.0f, stepY = 64.0f;
    for (int i = 0; i < kPauseItems; ++i) {
        float cy = startY + i * stepY;
        bool sel = (i == pauseIndex_);
        if (sel) {
            // White selection bar from the left edge up to the divider.
            gfx_.fillRectA(0, cy - 6, 650, 56, C_WHITE, pauseSidebar_ ? 238 : 200);
            gfx_.text(FONT_BODY_BOLD, 31, i18n::tr(kPauseMenuKeys[i]), menuRight, cy, C_RED, 2);
        } else {
            gfx_.text(FONT_BODY, 30, i18n::tr(kPauseMenuKeys[i]), menuRight, cy + 1, C_WHITE, 2);
        }
    }

    // ---- Right column: suspend point cards ----
    const float cx = 700.0f, cw = 534.0f, ch = 118.0f, gap = 13.0f, y0 = 78.0f;
    for (int i = 0; i < kManualSlots; ++i) {
        float y = y0 + i * (ch + gap);
        bool exists = current_ && slotExists(current_->base, i);
        bool sel = slotsMode && i == slotIndex_;
        if (sel) gfx_.roundRect(cx - 3.0f, y - 3.0f, cw + 6.0f, ch + 6.0f, kRadiusRow + 3.0f, C_WHITE);
        gfx_.roundRect(cx, y, cw, ch, kRadiusRow, sel ? rgba(52, 52, 68, 230) : rgba(22, 22, 30, 160));

        // Thumbnail (kept at the 10:9 aspect of the Game Boy screen).
        float th = ch - 16.0f;
        float tw = th * 160.0f / 144.0f;
        float tx = cx + 12.0f, ty = y + 8.0f;
        gfx_.fillRect(tx - 1, ty - 1, tw + 2, th + 2, rgba(0, 0, 0, 130));
        SDL_Texture* thumb = thumbTex_[i + 1];
        bool loadDim = (pauseIndex_ == 1 && !exists);
        if (thumb && exists) {
            gfx_.drawTexture(thumb, tx, ty, tw, th, slotsMode ? 255 : 185, false);
        } else {
            gfx_.fillRect(tx, ty, tw, th, rgba(10, 10, 16, 170));
            gfx_.text(FONT_BODY, 17, "--", tx + tw * 0.5f, ty + th * 0.5f - 9, C_DIM, 1);
        }

        SDL_Color tc = loadDim || !slotsMode ? rgba(205, 205, 214, 165) : C_WHITE;
        SDL_Color dc = loadDim || !slotsMode ? rgba(180, 180, 192, 150) : rgba(214, 214, 224, 225);
        std::string label = i18n::trf("slot.n", i + 1);
        gfx_.text(sel ? FONT_BODY_BOLD : FONT_BODY, 24, label, tx + tw + 24.0f, y + 26, tc);
        if (exists) {
            gfx_.text(FONT_BODY, 18, fsx::format_date(fsx::file_mtime(statePathFor(current_->base, i))),
                      tx + tw + 24.0f, y + 64, dc);
        } else {
            gfx_.text(FONT_BODY, 18, i18n::tr("slot.empty"), tx + tw + 24.0f, y + 64, dc);
        }
    }

    // ---- Bottom-right dark hint pill ----
    struct Hint {
        const char* btn;
        const char* label;
    };
    Hint hints[2];
    int nh = 0;
    if (pauseSidebar_) {
        hints[nh++] = {"B", i18n::tr("pause.hint.resume")};
        if (pauseIndex_ == 0) hints[nh++] = {"A", i18n::tr("pause.hint.continue")};
        else if (slotsMode) hints[nh++] = {"A", i18n::tr("pause.hint.choose_slot")};
        else if (pauseIndex_ == 3) hints[nh++] = {"A", i18n::tr("pause.hint.reset")};
        else if (pauseIndex_ == 6) hints[nh++] = {"A", i18n::tr("pause.hint.exit")};
        else hints[nh++] = {"A", i18n::tr("pause.hint.open")};
    } else {
        hints[nh++] = {"B", i18n::tr("pause.hint.back")};
        hints[nh++] = {"A", i18n::tr(pauseIndex_ == 1 ? "pause.hint.load" : "pause.hint.save")};
    }
    auto hintW = [this](const char* b, const char* l) {
        return nsBtnWidth(gfx_, b) + 8.0f + gfx_.textWidth(FONT_BODY, 19, l);
    };
    float total = 0.0f;
    for (int i = 0; i < nh; ++i) total += hintW(hints[i].btn, hints[i].label) + (i ? 20.0f : 0.0f);
    float pillW = total + 36.0f, pillH = 46.0f, pillY = 660.0f;
    float pillX = Gfx::VW - 24.0f - pillW;
    gfx_.roundRect(pillX, pillY, pillW, pillH, kRadiusRow, rgba(8, 8, 12, 205));
    float hx = pillX + 18.0f;
    for (int i = 0; i < nh; ++i) {
        renderNsHint(hx, pillY + 9.0f, hints[i].btn, hints[i].label);
        hx += hintW(hints[i].btn, hints[i].label) + 20.0f;
    }
}

// ============================================================================
// Settings (red nav panel + flat option rows)
// ============================================================================

namespace {

// Controller illustration palette (hex 0xRRGGBB, original artwork).
const unsigned kBtnBody = 0x2D303B;
const unsigned kBtnDark = 0x15161B;
const unsigned kBtnMeta = 0x4A4E5F;
const unsigned kBtnCrimson = 0xD0203A;
const unsigned kBtnBlue = 0x2E6FD8;
const unsigned kBtnGreen = 0x2C9A4B;
const unsigned kBtnYellow = 0xE3B42A;
const unsigned kBtnInkDark = 0x231A04;

SDL_Color hexColor(unsigned rgb, int a = 255) {
    return rgba(static_cast<int>((rgb >> 16) & 255), static_cast<int>((rgb >> 8) & 255), static_cast<int>(rgb & 255), a);
}

void drawDpad(Gfx& g, float cx, float cy, float arm, float thick, unsigned fill, float radius) {
    const SDL_Color c = hexColor(fill);
    g.roundRect(cx - arm * 0.5f, cy - thick * 0.5f, arm, thick, radius, c);
    g.roundRect(cx - thick * 0.5f, cy - arm * 0.5f, thick, arm, radius, c);
}

void drawStick(Gfx& g, float cx, float cy, float baseR, float capR) {
    g.circle(cx, cy, baseR, hexColor(kBtnDark));
    g.circle(cx, cy, capR, hexColor(0x4A4F60));
    g.circle(cx, cy, capR * 0.45f, hexColor(0x5D6378));
}

// Filled direction triangle: glyph 1 up, 2 down, 3 left, 4 right.
void drawTriangle(Gfx& g, float cx, float cy, float r, int glyph, SDL_Color c) {
    // Isosceles triangle: widest at the centre, zero width at the two corners.
    for (float i = -r; i <= r; i += 1.0f) {
        const float t = 1.0f - std::fabs(i) / r;
        const float len = r * 2.0f * t;
        if (glyph == 1) g.fillRect(cx + i, cy + r - len, 1.0f, len, c);
        else if (glyph == 2) g.fillRect(cx + i, cy - r, 1.0f, len, c);
        else if (glyph == 3) g.fillRect(cx - r, cy + i, len, 1.0f, c);
        else if (glyph == 4) g.fillRect(cx + r - len, cy + i, len, 1.0f, c);
    }
}

}  // namespace

// Geometry + hit targets of every clickable console button (and the extra
// function chips below the pad) for Settings > Controles > Diagrama.
void App::buildControlDiagram(int consoleId, std::vector<ControlDiagramButton>& out) {
    out.clear();
    const float cx = 880.0f;
    auto circle = [&out](int action, float x, float y, float r, const char* text, unsigned fill = 0, unsigned ink = 0,
                         int glyph = 0) {
        ControlDiagramButton b;
        b.action = action;
        b.x = x;
        b.y = y;
        b.w = r * 2.0f;
        b.h = r * 2.0f;
        b.circle = true;
        b.text = text;
        b.fill = fill;
        b.ink = ink;
        b.glyph = glyph;
        out.push_back(b);
    };
    auto pill = [&out](int action, float x, float y, float w, float h, const char* text, unsigned fill = kBtnMeta,
                       unsigned ink = 0) {
        ControlDiagramButton b;
        b.action = action;
        b.x = x;
        b.y = y;
        b.w = w;
        b.h = h;
        b.text = text;
        b.fill = fill;
        b.ink = ink;
        out.push_back(b);
    };
    switch (consoleId) {
        case CON_GB:
        case CON_GBC:
            circle(GA_GB_B, cx + 42, 412, 21, "B", 0xA61E4B);
            circle(GA_GB_A, cx + 80, 384, 21, "A", 0xA61E4B);
            pill(GA_SELECT, cx - 30, 476, 54, 20, "SELECT");
            pill(GA_START, cx + 30, 476, 54, 20, "START");
            break;
        case CON_NES:
            circle(GA_GB_B, cx + 72, 398, 22, "B", kBtnCrimson);
            circle(GA_GB_A, cx + 128, 372, 22, "A", kBtnCrimson);
            pill(GA_SELECT, cx - 30, 398, 52, 18, "SELECT");
            pill(GA_START, cx + 30, 398, 52, 18, "START");
            break;
        case CON_SNES:
            pill(GA_L, cx - 150, 286, 88, 28, "L");
            pill(GA_R, cx + 150, 286, 88, 28, "R");
            circle(GA_TURBO_A, cx + 138, 356, 19, "X", kBtnBlue);
            circle(GA_GB_A, cx + 168, 386, 19, "A", kBtnCrimson);
            circle(GA_GB_B, cx + 138, 416, 19, "B", kBtnYellow, kBtnInkDark);
            circle(GA_TURBO_B, cx + 108, 386, 19, "Y", kBtnGreen);
            pill(GA_SELECT, cx - 28, 424, 48, 18, "SELECT");
            pill(GA_START, cx + 28, 424, 48, 18, "START");
            break;
        case CON_GBA:
            pill(GA_L, cx - 146, 276, 92, 28, "L", 0x3A3670);
            pill(GA_R, cx + 146, 276, 92, 28, "R", 0x3A3670);
            circle(GA_GB_B, cx + 140, 406, 21, "B", 0xD9DCE6, 0x23252D);
            circle(GA_GB_A, cx + 176, 376, 21, "A", 0xD9DCE6, 0x23252D);
            pill(GA_SELECT, cx - 26, 464, 46, 16, "SELECT", 0x2A2854);
            pill(GA_START, cx + 26, 464, 46, 16, "START", 0x2A2854);
            break;
        case CON_MD:
            circle(GA_TURBO_B, cx + 88, 400, 19, "A", 0x16181E);
            circle(GA_GB_B, cx + 132, 390, 19, "B", 0x16181E);
            circle(GA_GB_A, cx + 176, 380, 19, "C", 0x16181E);
            circle(GA_L, cx + 92, 450, 15, "X", 0x16181E);
            circle(GA_TURBO_A, cx + 134, 450, 15, "Y", 0x16181E);
            circle(GA_R, cx + 176, 450, 15, "Z", 0x16181E);
            pill(GA_START, cx - 30, 378, 52, 18, "START");
            pill(GA_SELECT, cx + 30, 378, 52, 18, "MODE");
            break;
        case CON_VB:
            pill(GA_L, cx - 150, 388, 86, 28, "L", 0x1B1D26);
            pill(GA_R, cx + 150, 388, 86, 28, "R", 0x1B1D26);
            circle(GA_GB_A, cx + 94, 442, 21, "A", kBtnCrimson);
            circle(GA_GB_B, cx + 148, 442, 21, "B", kBtnCrimson);
            pill(GA_START, cx + 94, 488, 52, 18, "START");
            pill(GA_SELECT, cx + 150, 488, 52, 18, "SELECT");
            break;
        case CON_N64:
            pill(GA_L, cx - 132, 248, 86, 28, "L");
            pill(GA_R, cx + 132, 248, 86, 28, "R");
            pill(GA_Z, cx, 248, 76, 28, "Z", 0x2E323F);
            pill(GA_START, cx - 2, 408, 58, 20, "START");
            circle(GA_GB_B, cx + 54, 316, 16, "B", kBtnGreen);
            circle(GA_GB_A, cx + 78, 348, 16, "A", kBtnBlue);
            circle(-1, cx + 104, 322, 14, "C", 0x3D4150, 0, 3);
            circle(-1, cx + 164, 322, 14, "C", 0x3D4150, 0, 4);
            circle(GA_TURBO_A, cx + 134, 290, 16, "C", 0x3D4150, 0, 1);
            circle(GA_TURBO_B, cx + 134, 354, 16, "C", 0x3D4150, 0, 2);
            break;
        case CON_SMS:
            circle(GA_GB_B, cx + 108, 404, 20, "2", 0x1E2030);
            circle(GA_GB_A, cx + 148, 376, 20, "1", 0xA61E4B);
            pill(GA_START, cx, 490, 74, 20, "PAUSA");
            break;
        case CON_GG:
            circle(GA_GB_B, cx + 118, 398, 19, "2", 0x1E2030);
            circle(GA_GB_A, cx + 158, 372, 19, "1", 0xA61E4B);
            pill(GA_START, cx, 488, 60, 18, "START");
            break;
        case CON_GW:
            circle(GA_GB_A, cx - 198, 396, 15, "A", 0xA61E4B);
            circle(GA_GB_B, cx - 160, 396, 15, "B", 0xA61E4B);
            circle(GA_TURBO_A, cx - 198, 354, 15, "X", 0x23252D);
            circle(GA_TURBO_B, cx - 160, 354, 15, "Y", 0x23252D);
            pill(GA_L, cx + 178, 354, 44, 18, "L");
            pill(GA_R, cx + 178, 396, 44, 18, "R");
            pill(GA_SELECT, cx - 36, 486, 62, 18, "SELECT");
            pill(GA_START, cx + 36, 486, 62, 18, "START");
            break;
        case CON_PMINI:
            pill(GA_L, cx - 150, 300, 78, 20, "SHAKE");
            circle(GA_GB_A, cx + 82, 404, 17, "A", 0xA61E4B);
            circle(GA_GB_B, cx + 118, 378, 17, "B", 0x1E2030);
            circle(GA_R, cx + 154, 404, 17, "C", 0x1E2030);
            pill(GA_SELECT, cx, 486, 86, 20, "POWER");
            break;
        case CON_SAT:
            pill(GA_Z, cx - 158, 296, 76, 22, "L");
            pill(GA_SELECT, cx + 158, 296, 76, 22, "R");
            pill(GA_START, cx, 484, 64, 18, "START");
            circle(GA_TURBO_B, cx + 96, 392, 16, "X", 0x23252D);
            circle(GA_TURBO_A, cx + 134, 388, 16, "Y", 0x23252D);
            circle(GA_L, cx + 172, 384, 16, "Z", 0x23252D);
            circle(GA_GB_B, cx + 96, 442, 16, "A", 0xA61E4B);
            circle(GA_GB_A, cx + 134, 446, 16, "B", 0xA61E4B);
            circle(GA_R, cx + 172, 450, 16, "C", 0xA61E4B);
            break;
        default:  // CON_ALL: generic gamepad for the "Todas" profile
            pill(GA_L, cx - 146, 252, 92, 28, "L");
            pill(GA_R, cx + 146, 252, 92, 28, "R");
            circle(GA_TURBO_A, cx + 146, 288, 17, "X", kBtnBlue);
            circle(GA_GB_A, cx + 176, 318, 17, "A", kBtnCrimson);
            circle(GA_GB_B, cx + 146, 348, 17, "B", kBtnYellow, kBtnInkDark);
            circle(GA_TURBO_B, cx + 116, 318, 17, "Y", kBtnGreen);
            pill(GA_SELECT, cx - 26, 322, 46, 17, "SELECT");
            pill(GA_START, cx + 26, 322, 46, 17, "START");
            break;
    }

    // Actions that have no physical button on the console's pad (turbo,
    // rewind, fast forward) become selectable chips under the controller.
    const auto& list = consoleActionList(consoleId);
    float chipX = 528.0f;
    float chipCy = 588.0f;
    for (int action : list) {
        bool physical = false;
        for (const auto& b : out) {
            if (b.action == action) physical = true;
        }
        if (physical) continue;
        const std::string label = consoleActionLabel(consoleId, action);
        const std::string btn = controller_button_name(settings_.btn[action]);
        const float lw = gfx_.textWidth(FONT_BODY, 18, label);
        const float bw = std::max(36.0f, gfx_.textWidth(FONT_BODY_BOLD, 16, btn) + 20.0f);
        const float chipW = 16.0f + lw + 10.0f + bw + 12.0f;
        if (chipX + chipW > 1232.0f) {
            chipX = 528.0f;
            chipCy += 48.0f;
        }
        ControlDiagramButton b;
        b.action = action;
        b.extra = true;
        b.x = chipX + chipW * 0.5f;
        b.y = chipCy;
        b.w = chipW;
        b.h = 40.0f;
        out.push_back(b);
        chipX += chipW + 12.0f;
    }
}

bool App::controlDiagramHit(int consoleId, float x, float y, int& action) {
    std::vector<ControlDiagramButton> buttons;
    buildControlDiagram(consoleId, buttons);
    int best = -1;
    float bestD = 1e9f;
    for (const auto& b : buttons) {
        if (b.action < 0) continue;
        bool hit = false;
        float d = 0.0f;
        if (b.extra) {
            hit = std::fabs(x - b.x) <= b.w * 0.5f && std::fabs(y - b.y) <= b.h * 0.5f;
        } else if (b.circle) {
            // Touch target: at least 48 px across, even for small buttons.
            const float r = std::max(b.w * 0.5f, 24.0f);
            const float dx = x - b.x, dy = y - b.y;
            d = dx * dx + dy * dy;
            hit = d <= r * r;
        } else {
            const float hw = std::max(b.w, 44.0f) * 0.5f + 4.0f;
            const float hh = std::max(b.h, 34.0f) * 0.5f + 3.0f;
            hit = std::fabs(x - b.x) <= hw && std::fabs(y - b.y) <= hh;
        }
        if (hit && d < bestD) {
            bestD = d;
            best = b.action;
        }
    }
    if (best < 0) return false;
    action = best;
    return true;
}

// Segmented "Lista / Diagrama" switch at the top-right of Controles.
void App::renderControlsTabs() {
    const float x = 1056.0f, y = 30.0f, w = 184.0f, h = 36.0f, segW = w * 0.5f;
    gfx_.roundRect(x, y, w, h, kRadiusRow, rgba(255, 255, 255, 16));
    const bool listActive = !controlsDiagram_;
    const float sx = listActive ? x : x + segW;
    gfx_.roundRect(sx + 2.0f, y + 2.0f, segW - 4.0f, h - 4.0f, kRadiusRow - 2.0f, C_WHITE);
    gfx_.text(FONT_BODY_BOLD, 17, i18n::tr("controls.tab.list"), x + segW * 0.5f, y + 7.0f,
              listActive ? C_RED : C_MUTED, 1);
    gfx_.text(FONT_BODY_BOLD, 17, i18n::tr("controls.tab.diagram"), x + segW * 1.5f, y + 7.0f,
              listActive ? C_MUTED : C_RED, 1);
}

void App::renderControlsDiagram(int consoleId, int selectedAction) {
    const float cx = 880.0f;
    const float sx = 528.0f, sw = 704.0f;

    // ---- Selected action strip: console action (left) + mapped pad button (right) ----
    {
        const float sy = 132.0f, sh = 52.0f;
        gfx_.roundRect(sx, sy, sw, sh, kRadiusRow, rgba(255, 255, 255, 12));
        const std::string actionName = consoleActionLabel(consoleId, selectedAction);
        gfx_.text(FONT_BODY_BOLD, 24, gfx_.ellipsize(FONT_BODY_BOLD, 24, actionName, 360.0f), sx + 24.0f, sy + 11.0f,
                  C_WHITE);
        const bool capThis = capturing_ && captureAction_ == selectedAction;
        const std::string btnName =
            capThis ? std::string(i18n::tr("remap.value")) : std::string(controller_button_name(settings_.btn[selectedAction]));
        const float tw = gfx_.textWidth(FONT_BODY_BOLD, 18, btnName);
        const float cw = std::max(56.0f, tw + 28.0f), ch = 32.0f;
        const float cxp = sx + sw - 16.0f - cw, cyp = sy + (sh - ch) * 0.5f;
        gfx_.text(FONT_BODY, 17, i18n::tr("controls.pad"), cxp - 12.0f, sy + 15.0f, C_MUTED, 2);
        gfx_.roundRect(cxp, cyp, cw, ch, 6.0f, capThis ? C_YELLOW : C_WHITE);
        gfx_.text(FONT_BODY_BOLD, 18, btnName, cxp + cw * 0.5f, cyp + 5.0f, capThis ? rgba(24, 20, 8) : C_RED, 1);
    }

    // ---- Controller illustration (bodies, screens, d-pads, sticks) ----
    switch (consoleId) {
        case CON_GB:
        case CON_GBC: {
            const bool cgb = consoleId == CON_GBC;
            gfx_.roundRect(cx - 118, 200, 236, 348, 24, hexColor(cgb ? 0x4A3D96 : 0x8F95A6));
            gfx_.roundRect(cx - 108, 208, 216, 332, 18, hexColor(cgb ? 0x5A4DB0 : 0xA6ACBC));
            // Screen bezel + off screen
            gfx_.roundRect(cx - 86, 224, 172, 122, 12, hexColor(0x30333F));
            gfx_.roundRect(cx - 74, 234, 148, 96, 4, hexColor(0x223E44));
            gfx_.fillRect(cx - 62, 246, 40, 5, rgba(120, 190, 196, 70));
            gfx_.fillRect(cx - 62, 256, 22, 5, rgba(120, 190, 196, 45));
            gfx_.circle(cx - 72, 356, 4.5f, hexColor(cgb ? 0xF2C14E : 0xE23A4E));
            drawDpad(gfx_, cx - 46, 398, 60, 20, 0x23252E, 5.0f);
            break;
        }
        case CON_NES:
            gfx_.roundRect(cx - 212, 286, 424, 172, 14, hexColor(0x8E93A3));
            gfx_.roundRect(cx - 202, 294, 404, 156, 8, hexColor(0x2D303B));
            gfx_.fillRect(cx - 60, 301, 120, 3, rgba(255, 255, 255, 26));
            drawDpad(gfx_, cx - 118, 372, 68, 24, 0x15161B, 5.0f);
            break;
        case CON_SNES: {
            const SDL_Color body = hexColor(0x9AA0B0);
            gfx_.roundRect(cx - 222, 302, 188, 172, 70, body);
            gfx_.roundRect(cx + 34, 302, 188, 172, 70, body);
            gfx_.roundRect(cx - 110, 318, 220, 140, 16, body);
            drawDpad(gfx_, cx - 138, 386, 60, 20, 0x23252E, 5.0f);
            break;
        }
        case CON_GBA:
            gfx_.roundRect(cx - 224, 290, 448, 208, 26, hexColor(0x423D80));
            gfx_.roundRect(cx - 104, 318, 208, 130, 10, hexColor(0x1B1D2A));
            gfx_.roundRect(cx - 87, 328, 174, 110, 4, hexColor(0x223D4D));
            gfx_.fillRect(cx - 74, 340, 46, 5, rgba(150, 215, 225, 70));
            gfx_.fillRect(cx - 74, 350, 26, 5, rgba(150, 215, 225, 45));
            drawDpad(gfx_, cx - 160, 384, 58, 20, 0x15161B, 5.0f);
            break;
        case CON_MD:
            gfx_.roundRect(cx - 222, 298, 444, 190, 56, hexColor(0x2A2D38));
            gfx_.roundRect(cx - 104, 304, 208, 58, 24, hexColor(0x333746));
            gfx_.roundRect(cx - 96, 336, 192, 112, 20, hexColor(0x343847));
            drawDpad(gfx_, cx - 152, 390, 62, 22, 0x101116, 5.0f);
            break;
        case CON_VB:
            gfx_.roundRect(cx - 26, 318, 52, 86, 12, hexColor(0x7E1220));  // neck
            gfx_.roundRect(cx - 216, 396, 432, 122, 24, hexColor(0x2B2E39));
            gfx_.roundRect(cx - 204, 408, 408, 98, 18, hexColor(0x343847));
            // Visor headset with twin lenses
            gfx_.roundRect(cx - 172, 200, 344, 126, 42, hexColor(0xB01A2A));
            gfx_.roundRect(cx - 163, 207, 326, 112, 36, hexColor(0xC62434));
            gfx_.roundRect(cx - 132, 222, 112, 78, 26, hexColor(0x1C0D12));
            gfx_.roundRect(cx + 20, 222, 112, 78, 26, hexColor(0x1C0D12));
            gfx_.roundRect(cx - 122, 231, 92, 60, 20, hexColor(0x8E1824));
            gfx_.roundRect(cx + 30, 231, 92, 60, 20, hexColor(0x8E1824));
            gfx_.fillRect(cx - 112, 242, 40, 4, rgba(255, 190, 170, 110));
            gfx_.fillRect(cx + 40, 242, 40, 4, rgba(255, 190, 170, 110));
            drawDpad(gfx_, cx - 128, 460, 58, 20, 0x15161B, 5.0f);
            break;
        case CON_N64:
            gfx_.roundRect(cx - 178, 250, 356, 150, 64, hexColor(kBtnBody));
            gfx_.roundRect(cx - 186, 360, 96, 178, 46, hexColor(kBtnBody));
            gfx_.roundRect(cx + 90, 360, 96, 178, 46, hexColor(kBtnBody));
            gfx_.roundRect(cx - 50, 372, 100, 166, 46, hexColor(kBtnBody));
            gfx_.roundRect(cx - 176, 398, 76, 104, 34, rgba(255, 255, 255, 14));
            gfx_.roundRect(cx + 100, 398, 76, 104, 34, rgba(255, 255, 255, 14));
            drawStick(gfx_, cx, 328, 36, 24);
            drawDpad(gfx_, cx - 104, 328, 50, 17, 0x15161B, 4.0f);
            break;
        case CON_SMS:
            gfx_.roundRect(cx - 196, 250, 392, 92, 14, hexColor(0x22242F));
            gfx_.roundRect(cx - 186, 258, 372, 74, 10, hexColor(0x3A3E52));
            gfx_.fillRect(cx - 196, 312, 392, 8, hexColor(0xE60012));
            gfx_.roundRect(cx - 120, 272, 150, 16, 5, hexColor(0x15161D));
            gfx_.roundRect(cx + 70, 272, 80, 22, 8, hexColor(0x5C6180));
            gfx_.roundRect(cx - 158, 360, 316, 124, 44, hexColor(0x262835));
            gfx_.roundRect(cx - 150, 368, 300, 108, 38, hexColor(0x3A3E52));
            drawDpad(gfx_, cx - 84, 422, 54, 18, 0x15161B, 4.0f);
            break;
        case CON_GG:
            gfx_.roundRect(cx - 240, 286, 480, 208, 28, hexColor(0x1E202B));
            gfx_.roundRect(cx - 230, 296, 460, 188, 22, hexColor(0x343849));
            gfx_.roundRect(cx - 82, 310, 164, 140, 10, hexColor(0x15161F));
            gfx_.roundRect(cx - 70, 320, 140, 118, 6, hexColor(0x2C6B70));
            drawDpad(gfx_, cx - 168, 388, 56, 19, 0x15161B, 4.5f);
            break;
        case CON_GW:
            gfx_.roundRect(cx - 240, 286, 480, 170, 24, hexColor(0xDCD6C2));
            gfx_.roundRect(cx - 232, 294, 464, 154, 18, hexColor(0xF0ECDC));
            gfx_.fillRect(cx - 232, 294, 464, 10, hexColor(0xD62C30));
            gfx_.roundRect(cx - 64, 314, 128, 118, 8, hexColor(0x343E2E));
            gfx_.roundRect(cx - 56, 322, 112, 102, 5, hexColor(0x8CA868));
            gfx_.fillRect(cx - 44, 338, 34, 8, rgba(60, 80, 50, 120));
            gfx_.fillRect(cx - 44, 356, 60, 8, rgba(60, 80, 50, 90));
            gfx_.fillRect(cx - 44, 374, 46, 8, rgba(60, 80, 50, 90));
            break;
        case CON_PMINI:
            gfx_.roundRect(cx - 176, 288, 352, 204, 30, hexColor(0x766ABC));
            gfx_.roundRect(cx - 166, 296, 332, 188, 24, hexColor(0xF0EEF8));
            gfx_.roundRect(cx - 66, 310, 132, 88, 10, hexColor(0x2C3040));
            gfx_.roundRect(cx - 58, 318, 116, 72, 6, hexColor(0x84A468));
            drawDpad(gfx_, cx - 96, 432, 50, 17, 0x403A60, 4.0f);
            break;
        case CON_SAT:
            gfx_.roundRect(cx - 200, 250, 400, 92, 14, hexColor(0x20222E));
            gfx_.roundRect(cx - 190, 258, 380, 74, 10, hexColor(0x3E4256));
            gfx_.circle(cx + 70, 290, 28, hexColor(0x181A24));
            gfx_.circle(cx + 70, 290, 22, hexColor(0xBEC4D6));
            gfx_.circle(cx + 70, 290, 8, hexColor(0x20222E));
            gfx_.roundRect(cx - 150, 274, 110, 14, 5, hexColor(0x15161D));
            gfx_.roundRect(cx - 170, 348, 340, 136, 56, hexColor(0x262835));
            gfx_.roundRect(cx - 160, 356, 320, 120, 48, hexColor(0x3A3E52));
            drawDpad(gfx_, cx - 86, 408, 54, 18, 0x15161B, 4.0f);
            break;
        default:
            gfx_.roundRect(cx - 226, 268, 452, 148, 62, hexColor(kBtnBody));
            gfx_.roundRect(cx - 220, 330, 132, 186, 58, hexColor(kBtnBody));
            gfx_.roundRect(cx + 88, 330, 132, 186, 58, hexColor(kBtnBody));
            drawDpad(gfx_, cx - 146, 316, 54, 18, 0x15161B, 4.0f);
            drawStick(gfx_, cx - 86, 390, 28, 18);
            drawStick(gfx_, cx + 86, 390, 28, 18);
            break;
    }

    // ---- Buttons (illustration layer, then clickable buttons, selected on top) ----
    std::vector<ControlDiagramButton> buttons;
    buildControlDiagram(consoleId, buttons);
    auto drawOne = [&](const ControlDiagramButton& b, bool sel) {
        SDL_Color fill = b.fill ? hexColor(b.fill) : hexColor(0x23252D);
        SDL_Color ink = b.ink ? hexColor(b.ink) : C_WHITE;
        if (sel) {
            fill = C_RED;
            ink = C_WHITE;
        }
        if (b.circle) {
            const float r = b.w * 0.5f;
            const unsigned lum = b.fill ? ((b.fill >> 16) & 255) + ((b.fill >> 8) & 255) + (b.fill & 255) : 100;
            if (sel) gfx_.circle(b.x, b.y, r + 4.5f, C_WHITE);            // focus halo
            else if (b.fill != 0 && lum < 150) gfx_.circle(b.x, b.y, r + 1.5f, rgba(255, 255, 255, 60));
            gfx_.circle(b.x, b.y, r, fill);
            if (b.text) {
                const int fs = b.w >= 40.0f ? 20 : 14;
                if (b.glyph >= 1 && b.glyph <= 4) {
                    gfx_.text(FONT_BODY_BOLD, fs - 1, b.text, b.x, b.y - r * 0.84f, ink, 1);
                    drawTriangle(gfx_, b.x, b.y + r * 0.42f, r * 0.30f, b.glyph, ink);
                } else {
                    const float th = gfx_.textHeight(FONT_BODY_BOLD, fs);
                    gfx_.text(FONT_BODY_BOLD, fs, b.text, b.x, b.y - th * 0.5f - 0.5f, ink, 1);
                }
            }
        } else {
            const float radius = b.h >= 26.0f ? 8.0f : 5.0f;
            if (sel) {
                gfx_.roundRect(b.x - b.w * 0.5f - 4.0f, b.y - b.h * 0.5f - 4.0f, b.w + 8.0f, b.h + 8.0f, radius + 2.0f,
                               C_WHITE);
            }
            gfx_.roundRect(b.x - b.w * 0.5f, b.y - b.h * 0.5f, b.w, b.h, radius, fill);
            if (b.text) {
                const int fs = b.h >= 26.0f ? 15 : (b.h >= 19.0f ? 10 : 9);
                const float th = gfx_.textHeight(FONT_BODY_BOLD, fs);
                gfx_.text(FONT_BODY_BOLD, fs, b.text, b.x, b.y - th * 0.5f - 0.5f, ink, 1);
            }
        }
    };
    for (const auto& b : buttons) {
        if (b.extra || b.action >= 0) continue;
        drawOne(b, false);
    }
    for (const auto& b : buttons) {
        if (b.extra || b.action < 0 || b.action == selectedAction) continue;
        drawOne(b, false);
    }
    for (const auto& b : buttons) {
        if (b.extra || b.action < 0 || b.action != selectedAction) continue;
        drawOne(b, true);
    }

    // ---- Extra functions (chips) ----
    bool anyChip = false;
    for (const auto& b : buttons) {
        if (b.extra) anyChip = true;
    }
    if (anyChip) {
        gfx_.text(FONT_BODY_BOLD, 14, i18n::tr("controls.functions"), sx, 545, C_MUTED);
        for (const auto& b : buttons) {
            if (!b.extra) continue;
            const bool sel = b.action == selectedAction;
            const float left = b.x - b.w * 0.5f, top = b.y - b.h * 0.5f;
            if (sel) gfx_.roundRect(left - 3.0f, top - 3.0f, b.w + 6.0f, b.h + 6.0f, kRadiusRow + 2.0f, C_WHITE);
            gfx_.roundRect(left, top, b.w, b.h, kRadiusRow, sel ? C_ROW_SEL : C_ROW);
            const std::string label = consoleActionLabel(consoleId, b.action);
            const std::string btn = controller_button_name(settings_.btn[b.action]);
            gfx_.text(FONT_BODY, 18, label, left + 16.0f, b.y - 11.5f, sel ? C_INK : C_SOFT);
            const float lw = gfx_.textWidth(FONT_BODY, 18, label);
            const float bw = std::max(36.0f, gfx_.textWidth(FONT_BODY_BOLD, 16, btn) + 20.0f);
            const float bx = left + 16.0f + lw + 10.0f, by = b.y - 14.0f;
            gfx_.roundRect(bx, by, bw, 28.0f, 6.0f,
                           sel ? hexColor(0x1E1F26) : rgba(255, 255, 255, 26));
            gfx_.text(FONT_BODY_BOLD, 16, btn, bx + bw * 0.5f, by + 4.0f, C_WHITE, 1);
        }
    }
    if (consoleId == CON_N64) {
        gfx_.text(FONT_BODY, 16, i18n::tr("controls.diagram.n64_note"), sx, 600, C_MUTED);
    } else if (consoleId == CON_GC) {
        gfx_.text(FONT_BODY, 16, i18n::tr("controls.diagram.gc_note"), sx, 626, C_MUTED);
    } else {
        gfx_.text(FONT_BODY, 16, i18n::tr("controls.diagram.help"), sx, 626, C_MUTED);
    }
}

void App::renderSettings() {
    // Design tokens used here: 40 px panel padding, rows at 44/48 px + 4 px
    // gap (8 px pitch grid), 8 px row radius, 16 px modal radius, 4 px chips.
    const float lw = 480.0f;
    const float rx = 528.0f, rw = 704.0f;
    const float pad = 40.0f;

    // ---- Left panel (red): brand, active profile, category navigation ----
    gfx_.fillRect(0, 0, lw, Gfx::VH, C_RED);
    drawBadge(pad + 16.0f, 54.0f, 26.0f);
    gfx_.text(FONT_BODY_BOLD, 26, "Retro Online", pad + 56.0f, 24.0f, C_WHITE);
    gfx_.text(FONT_BODY, 17, i18n::trf("settings.header", kAppVersion), pad + 57.0f, 58.0f,
              rgba(255, 255, 255, 214));
    {
        const int owner = settingsOwner();
        const float py = 104.0f;
        gfx_.text(FONT_BODY_BOLD, 14, i18n::tr("settings.profile.title"), pad, py, rgba(255, 255, 255, 200));
        const std::string prof = consoleName(owner);
        const float tw = gfx_.textWidth(FONT_BODY_BOLD, 21, prof);
        const float pw = std::max(176.0f, tw + 76.0f);
        gfx_.roundRect(pad, py + 24.0f, pw, 44.0f, kRadiusRow, C_WHITE);
        drawConsoleBadge(pad + 24.0f, py + 46.0f, 16.0f, owner, false);
        gfx_.text(FONT_BODY_BOLD, 21, prof, pad + 48.0f, py + 33.0f, C_RED);
    }

    const float navStart = 208.0f, navH = 50.0f;
    for (int i = 0; i < kSettingsTabs; ++i) {
        const float y = navStart + i * navH;
        const bool sel = i == settingsTab_;
        if (sel) gfx_.roundRect(24.0f, y, lw - 48.0f, 46.0f, kRadiusRow, C_WHITE);
        const SDL_Color fg = sel ? C_RED : C_WHITE;
        gfx_.roundRect(pad, y + 19.0f, 8.0f, 8.0f, 2.0f, fg);
        gfx_.text(sel ? FONT_BODY_BOLD : FONT_BODY, 23, settingsTabName(i), pad + 24.0f, y + 8.0f, fg);
    }
    // Live status of the file servers at the bottom of the panel (real state:
    // only the ones that are running are listed, bottom-aligned at y=668).
    {
        std::vector<std::string> lines;
        if (ftp_.running()) {
            const std::string ip = localIp();
            const std::string addr =
                ip.empty() ? std::string(i18n::tr("ftp.no_ip")) : (ip + ":" + std::to_string(ftp_.port()));
            lines.push_back(i18n::trf("ftp.badge", addr.c_str()));
        }
        if (mtp_.running()) {
            if (mtp_.state() == MtpServer::Connected) {
                const char* sp = MtpServer::speedName(mtp_.speed());
                lines.push_back(i18n::trf("mtp.badge.connected", sp[0] ? sp : "USB"));
            } else {
                lines.push_back(i18n::tr("mtp.badge.waiting"));
            }
        }
        float ly = 668.0f - 32.0f * static_cast<float>(lines.size() > 0 ? lines.size() - 1 : 0);
        for (const std::string& label : lines) {
            gfx_.circle(pad + 6.0f, ly + 11.0f, 5.0f, C_WHITE);
            gfx_.text(FONT_BODY_BOLD, 16, label, pad + 20.0f, ly, C_WHITE);
            ly += 32.0f;
        }
    }

    // ---- Right panel (flat charcoal, no decorative gradients or blobs) ----
    for (int i = 0; i < 6; ++i) {
        gfx_.fillRectA(lw + i * 2.0f, 0, 2.0f, Gfx::VH, C_BLACK, 40 - i * 6);
    }
    gfx_.fillRect(lw, 0, Gfx::VW - lw, Gfx::VH, rgba(24, 24, 29));

    const int tab = settingsTab_;
    gfx_.text(FONT_BODY_BOLD, 30, settingsTabName(tab), rx, 32.0f, C_WHITE);
    const char* desc = i18n::tr(kTabDescKeys[tab < 8 ? tab : 0]);
    const float descW = (tab == 3) ? (rw - 184.0f - 16.0f) : rw;  // keep clear of the view tabs
    gfx_.textWrapped(FONT_BODY, 17, desc, rx, 78.0f, descW, C_MUTED, 1.3f, 2);
    if (tab == 3) renderControlsTabs();

    const int owner = settingsOwner();
    const auto& list = consoleActionList(owner);
    const int selAction = (settingsIndex_ >= 0 && settingsIndex_ < static_cast<int>(list.size())) ? list[settingsIndex_] : list[0];

    if (tab == 3 && controlsDiagram_) {
        renderControlsDiagram(owner, selAction);
    } else {
        const int cnt = settingsItemCount(tab);
        const float rowH = cnt > 8 ? 48.0f : 52.0f, boxH = rowH - 4.0f;
        float iy = 132.0f;
        for (int i = 0; i < cnt; ++i) {
            const bool sel = !settingsSidebar_ && i == settingsIndex_;
            const bool capturingRow = capturing_ && tab == 3 && i == settingsIndex_;
            // Enlace: rows 6 (local IP) and 7 (local wireless state) are read-only info;
            // the 4 server IP octets (rows 2..5) are only selectable in LAN/internet modes.
            const bool linkInfo = tab == 6 && (i >= 6 || (i >= 2 && i <= 5 && settings_.link_mode >= 3));
            const bool raSelector = tab == 7 && (i == 0 || i == 3 || i == 4);
            const bool raInfo = tab == 7 && (i == 5 || i == 6);
            const bool selectorRow = tab == 7 ? raSelector : !((tab == 5 && i >= 4) || linkInfo);
            const bool infoRow = tab == 7 ? raInfo : ((tab == 5 && i >= 6) || linkInfo);
            const bool actionRow = !selectorRow && !infoRow;
            std::string label = settingsItemLabel(tab, i);
            std::string value = settingsItemValue(tab, i);
            if (tab == 7 && actionRow && (i == 1 || i == 2)) {
                // Leave room for the action value on the right; long usernames are clipped.
                const float maxW = rw - 320.0f;
                if (gfx_.textWidth(FONT_BODY_BOLD, 22, value) > maxW)
                    value = gfx_.ellipsize(FONT_BODY_BOLD, 22, value, maxW);
            } else if (infoRow && tab == 7) {
                value = gfx_.ellipsize(FONT_BODY, 20, value, rw - 300.0f);
            }
            if (capturingRow) value = i18n::tr("remap.value");

            const float midY = iy + boxH * 0.5f;
            if (sel) gfx_.roundRect(rx, iy, rw, boxH, kRadiusRow, C_ROW_SEL);
            else gfx_.roundRect(rx, iy, rw, boxH, kRadiusRow, C_ROW);
            if (sel && selectorRow) gfx_.roundRect(rx + 8.0f, iy + 10.0f, 4.0f, boxH - 20.0f, 2.0f, C_RED);

            const float th = gfx_.textHeight(FONT_BODY, 22);
            const float ty = midY - th * 0.5f - 1.0f;
            gfx_.text(sel ? FONT_BODY_BOLD : FONT_BODY, 22, label, rx + 28.0f, ty, sel ? C_INK : C_SOFT);

            const float vxRight = rx + rw - 24.0f;
            if (tab == 3) {
                // Remap chip: the physical pad button currently assigned.
                const float tw = gfx_.textWidth(FONT_BODY_BOLD, 17, value);
                const float cw = std::max(56.0f, tw + 24.0f), ch = 30.0f;
                const float cxp = vxRight - cw, cyp = midY - ch * 0.5f;
                SDL_Color bg = capturingRow ? C_YELLOW : (sel ? rgba(30, 31, 38) : rgba(255, 255, 255, 26));
                SDL_Color fg = capturingRow ? rgba(24, 20, 8) : C_WHITE;
                gfx_.roundRect(cxp, cyp, cw, ch, 6.0f, bg);
                gfx_.text(FONT_BODY_BOLD, 17, value, cxp + cw * 0.5f, cyp + 4.0f, fg, 1);
            } else if (infoRow) {
                // Read-only status (last session, FTP address, local IP).
                gfx_.text(FONT_BODY, 20, value, vxRight, ty + 1.0f, sel ? C_INK_SOFT : C_MUTED, 2);
            } else if (actionRow) {
                // Action that runs on A (open log, clear log).
                gfx_.text(FONT_BODY_BOLD, 21, value, vxRight, ty + 0.5f, sel ? C_RED : C_MUTED, 2);
            } else {
                // Selector / toggle: value + chevrons when the row is focused.
                const float vw = gfx_.textWidth(FONT_BODY_BOLD, 22, value);
                const float valueX = sel ? vxRight - 26.0f : vxRight;
                gfx_.text(FONT_BODY_BOLD, 22, value, valueX, ty, sel ? C_RED : C_MUTED, 2);
                if (sel) {
                    gfx_.text(FONT_BODY_BOLD, 20, "<", valueX - vw - 26.0f, ty + 1.5f, C_RED);
                    gfx_.text(FONT_BODY_BOLD, 20, ">", vxRight - 2.0f, ty + 1.5f, C_RED, 2);
                }
            }
            iy += rowH;
        }
    }

    // ---- Bottom hints, right-aligned with the content edge ----
    const float hy = 668.0f;
    float hx = 1232.0f;
    if (settingsSidebar_) {
        hx = renderNsHintRight(hx, hy, "B", i18n::tr("common.back"));
        hx = renderNsHintRight(hx, hy, "A", i18n::tr("common.enter"));
        renderNsHintRight(hx, hy, "L/R", i18n::tr("common.category"));
    } else {
        hx = renderNsHintRight(hx, hy, "B", i18n::tr("settings.hint.atras"));
        if (tab == 3) {
            hx = renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.remap"));
            renderNsHintRight(hx, hy, "X", i18n::tr("controls.hint.view"));
        } else if (tab == 5 && settingsIndex_ == 4) {
            renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.open"));
        } else if (tab == 5 && settingsIndex_ == 5) {
            renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.delete"));
        } else if ((tab == 5 && settingsIndex_ >= 6) ||
                   (tab == 6 && (settingsIndex_ >= 6 ||
                                 (settingsIndex_ >= 2 && settingsIndex_ <= 5 && settings_.link_mode >= 3))) ||
                   (tab == 7 && (settingsIndex_ == 5 || settingsIndex_ == 6))) {
            // Read-only rows: only B is available.
        } else if (tab == 7 && (settingsIndex_ == 1 || settingsIndex_ == 2)) {
            renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.edit"));
        } else if (tab == 7 && settingsIndex_ == 7) {
            renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.open"));
        } else if (tab == 7 && settingsIndex_ == 8) {
            renderNsHintRight(hx, hy, "A", i18n::tr("ra.hint.reconnect"));
        } else if (tab == 7 && settingsIndex_ == 9) {
            renderNsHintRight(hx, hy, "A", i18n::tr("ra.hint.import"));
        } else {
            renderNsHintRight(hx, hy, "A", i18n::tr("settings.hint.change"));
        }
    }
}

void App::renderRemapOverlay() {
    gfx_.fillRectA(0, 0, Gfx::VW, Gfx::VH, C_BLACK, 168);
    const float w = 600.0f, h = 220.0f;
    const float x = 880.0f - w * 0.5f, y = (Gfx::VH - h) * 0.5f;
    gfx_.roundRect(x, y, w, h, kRadiusPanel, rgba(30, 30, 37));
    gfx_.roundRect(x, y, 8.0f, h, 4.0f, C_RED);
    const float tx = x + 40.0f;
    gfx_.text(FONT_BODY_BOLD, 15, i18n::tr("remap.title"), tx, y + 28.0f, C_RED_BRIGHT);
    gfx_.text(FONT_BODY_BOLD, 32, consoleActionLabel(settingsOwner(), captureAction_ < 0 ? GA_GB_A : captureAction_), tx,
              y + 56.0f, C_WHITE);
    gfx_.text(FONT_BODY, 21, i18n::tr("remap.prompt"), tx, y + 114.0f, C_SOFT);
    const uint64_t now = fsx::monotonic_ms();
    const int secs = captureDeadline_ > now ? static_cast<int>((captureDeadline_ - now + 999) / 1000) : 0;
    gfx_.text(FONT_BODY, 17, i18n::trf("remap.cancel", secs), tx, y + 166.0f, C_MUTED);
}

// ============================================================================
// Logs viewer
// ============================================================================

void App::renderLogs() {
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, rgba(18, 18, 22));
    const float lw = 480.0f;
    gfx_.fillRect(0, 0, lw, Gfx::VH, C_RED);
    gfx_.circle(90, 640, 150, rgba(190, 0, 14));
    drawBadge(56, 56, 28.0f);
    gfx_.text(FONT_BODY_BOLD, 27, "Retro Online", 96, 26, C_WHITE);
    gfx_.text(FONT_BODY, 18, i18n::trf("settings.header", kAppVersion), 97, 62, rgba(255, 255, 255, 220));

    gfx_.text(FONT_BODY_BOLD, 44, i18n::tr("logs.title1"), 44, 140, C_WHITE);
    gfx_.text(FONT_BODY_BOLD, 26, i18n::tr("logs.title2"), 46, 198, rgba(255, 255, 255, 235));
    gfx_.textWrapped(FONT_BODY, 20, i18n::tr("logs.help"), 46, 262, 390.0f, rgba(255, 255, 255, 225), 1.35f, 8);
    gfx_.text(FONT_BODY, 19, i18n::tr("logs.help1"), 46, 500, rgba(255, 255, 255, 220));
    gfx_.text(FONT_BODY, 19, i18n::tr("logs.help2"), 46, 530, rgba(255, 255, 255, 220));
    gfx_.text(FONT_BODY, 19, i18n::tr("logs.help3"), 46, 560, rgba(255, 255, 255, 220));

    for (int i = 0; i < 6; ++i) {
        gfx_.fillRectA(lw + i * 2.0f, 0, 2.0f, Gfx::VH, C_BLACK, 46 - i * 7);
    }
    int total = static_cast<int>(logLines_.size());
    int first = std::max(0, std::min(logScroll_, std::max(0, total - kLogVisibleLines)));
    std::string hdr = i18n::trf("logs.counter", total == 0 ? 0 : first + 1,
                                std::min(total, first + kLogVisibleLines), total);
    gfx_.text(FONT_BODY_BOLD, 18, i18n::tr("logs.header"), lw + 30, 16, C_WHITE);
    gfx_.text(FONT_BODY_BOLD, 16, hdr, Gfx::VW - 44, 18, C_MUTED, 2);
    gfx_.fillRect(lw + 30, 46, Gfx::VW - lw - 76, 2, rgba(255, 255, 255, 36));

    const float lineH = 20.0f;
    const float textX = lw + 30.0f;
    const float textY = 58.0f;
    for (int i = 0; i < kLogVisibleLines; ++i) {
        int idx = first + i;
        if (idx >= total) break;
        const std::string& line = logLines_[idx];
        SDL_Color c = C_SOFT;
        if (line.find("EXCEPCION") != std::string::npos || line.find("ERROR") != std::string::npos ||
            line.find("ABORTADO") != std::string::npos || line.find("FALLO") != std::string::npos ||
            line.find("AVISO") != std::string::npos)
            c = C_YELLOW;
        else if (line.find("====") != std::string::npos)
            c = C_RED_BRIGHT;
        else if (line.find("core") != std::string::npos || line.find("mem[") != std::string::npos)
            c = rgba(170, 186, 214);
        gfx_.text(FONT_BODY, 15, line, textX, textY + i * lineH, c);
    }

    // Scrollbar
    if (total > kLogVisibleLines) {
        const float trackX = Gfx::VW - 30.0f, trackY = 58.0f, trackH = kLogVisibleLines * lineH;
        gfx_.roundRect(trackX, trackY, 6, trackH, 3, rgba(255, 255, 255, 30));
        float thumbH = std::max(30.0f, trackH * kLogVisibleLines / total);
        float thumbY = trackY + (trackH - thumbH) * first / std::max(1, total - kLogVisibleLines);
        gfx_.roundRect(trackX, thumbY, 6, thumbH, 3, C_WHITE);
    }

    float hx = Gfx::VW - 30;
    hx = renderNsHintRight(hx, 674, "B", i18n::tr("common.back"));
    hx = renderNsHintRight(hx, 674, "L/R", i18n::tr("common.page"));
    renderNsHintRight(hx, 674, i18n::tr("hints.dpad"), i18n::tr("common.move"));
}

// ============================================================================
// RetroAchievements list
// ============================================================================

void App::renderAchievements() {
    gfx_.fillRect(0, 0, Gfx::VW, Gfx::VH, rgba(18, 18, 22));
    const float lw = 420.0f;
    gfx_.fillRect(0, 0, lw, Gfx::VH, C_RED);
    gfx_.circle(74, 648, 150, rgba(190, 0, 14));
    drawBadge(52, 54, 26.0f);
    gfx_.text(FONT_BODY_BOLD, 25, "Retro Online", 90, 26, C_WHITE);
    gfx_.text(FONT_BODY, 17, i18n::trf("settings.header", kAppVersion), 91, 61, rgba(255, 255, 255, 220));

    gfx_.text(FONT_BODY_BOLD, 40, i18n::tr("ra.screen.title"), 38, 128, C_WHITE);
    gfx_.fillRect(40, 188, 56, 4, C_WHITE);

    const std::string title = achievementTitle_.empty() ? std::string(i18n::tr("ra.screen.no_game"))
                                                         : achievementTitle_;
    gfx_.textWrapped(FONT_BODY_BOLD, 25, title, 40, 214, 334.0f, C_WHITE, 1.25f, 3);
    gfx_.textWrapped(FONT_BODY, 19, achievementSummary_, 40, 330, 334.0f, rgba(255, 255, 255, 232), 1.3f, 3);

    {
        const char* modeKey = ra_.hardcoreActive() ? "ra.screen.hardcore" : "ra.screen.softcore";
        const float tw = gfx_.textWidth(FONT_BODY_BOLD, 16, i18n::tr(modeKey)) + 26.0f;
        gfx_.roundRect(40, 416, tw, 34, kRadiusRow, rgba(0, 0, 0, 70));
        gfx_.text(FONT_BODY_BOLD, 16, i18n::tr(modeKey), 53, 423, C_WHITE);
    }

    const std::string st = ra_.statusText();
    gfx_.textWrapped(FONT_BODY, 17, gfx_.ellipsize(FONT_BODY, 17, st, 330.0f), 40, 478, 334.0f,
                     rgba(255, 255, 255, 224), 1.3f, 2);
    gfx_.textWrapped(FONT_BODY, 17, i18n::tr("ra.screen.help"), 40, 560, 330.0f, rgba(255, 255, 255, 210), 1.35f, 5);

    // Right panel
    const float rx = 452.0f, rw = 800.0f;
    for (int i = 0; i < 6; ++i) {
        gfx_.fillRectA(lw + i * 2.0f, 0, 2.0f, Gfx::VH, C_BLACK, 40 - i * 6);
    }
    const int n = static_cast<int>(achievementList_.size());
    std::string count = i18n::trf("ra.screen.count", n);
    gfx_.text(FONT_BODY_BOLD, 25, i18n::tr("ra.screen.list_title"), rx, 24, C_WHITE);
    gfx_.text(FONT_BODY_BOLD, 17, count, Gfx::VW - 34.0f, 31, C_MUTED, 2);
    gfx_.fillRect(rx, 68, rw, 2, rgba(255, 255, 255, 34));

    if (n == 0) {
        const char* emptyKey = "ra.empty.none";
        if (!ra_.enabled()) emptyKey = "ra.empty.off";
        else if (!current_) emptyKey = "ra.empty.no_game";
        else if (ra_.gameLoadPending() || ra_.loginPending()) emptyKey = "ra.empty.loading";
        else if (!ra_.gameLoaded()) emptyKey = "ra.empty.no_game";
        gfx_.textWrapped(FONT_BODY_BOLD, 24, i18n::tr(emptyKey), rx + 20.0f, 190.0f, rw - 40.0f, C_WHITE, 1.3f, 3);
        gfx_.textWrapped(FONT_BODY, 18, achievementSummary_, rx + 20.0f, 286.0f, rw - 40.0f, C_MUTED, 1.35f, 4);
    } else {
        const float y0 = 90.0f, rowH = 68.0f, boxH = rowH - 6.0f;
        const int visible = 8;
        const int first = std::max(0, std::min(achievementTop_, std::max(0, n - visible)));
        for (int row = 0; row < visible; ++row) {
            const int idx = first + row;
            if (idx >= n) break;
            const RaAchievementView& a = achievementList_[idx];
            const bool sel = idx == achievementSel_;
            const float y = y0 + row * rowH;
            const SDL_Color rowBg = sel ? C_ROW_SEL : C_ROW;
            if (sel) gfx_.roundRect(rx - 3.0f, y - 3.0f, rw + 6.0f, boxH + 6.0f, kRadiusRow + 3.0f, rgba(255, 255, 255, 44));
            gfx_.roundRect(rx, y, rw, boxH, kRadiusRow, rowBg);

            // State indicator: filled red dot when unlocked, ring when locked.
            const float ix = rx + 28.0f, iy = y + boxH * 0.5f;
            const SDL_Color ring = a.unsupported ? C_DIM : (a.unlocked ? C_RED : (sel ? C_INK_SOFT : C_MUTED));
            gfx_.circle(ix, iy, 11.0f, ring);
            if (a.unlocked) {
                gfx_.circle(ix, iy, 4.5f, C_WHITE);
            } else {
                gfx_.circle(ix, iy, 7.5f, sel ? rgba(243, 244, 248) : rgba(36, 36, 44));
            }

            const SDL_Color titleColor = a.unsupported ? (sel ? C_INK_SOFT : C_DIM) : (sel ? C_INK : C_WHITE);
            std::string rowTitle = a.title;
            if (a.unofficial) rowTitle = "[" + std::string(i18n::tr("ra.badge.unofficial")) + "] " + rowTitle;
            const float txtW = rw - 60.0f - 150.0f;
            const std::string shownTitle = gfx_.ellipsize(FONT_BODY_BOLD, 20, rowTitle, txtW);
            gfx_.text(FONT_BODY_BOLD, 20, shownTitle, rx + 54.0f, y + 9.0f, titleColor);

            std::string right = std::to_string(a.points) + " pts";
            gfx_.text(FONT_BODY_BOLD, 16, right, rx + rw - 18.0f, y + 12.0f, sel ? C_RED : C_MUTED, 2);

            std::string sub = a.description;
            if (a.unlocked) {
                const std::string unlockedTxt = i18n::tr("ra.state.unlocked");
                sub = sub.empty() ? unlockedTxt : (unlockedTxt + " · " + sub);
            } else if (a.unsupported) {
                sub = i18n::tr("ra.state.unsupported");
            } else if (!a.progress.empty()) {
                sub = i18n::trf("ra.state.progress", a.progress.c_str()) + (sub.empty() ? "" : " · " + sub);
            } else if (sub.empty()) {
                sub = i18n::tr("ra.state.locked");
            }
            const std::string shownSub = gfx_.ellipsize(FONT_BODY, 15, sub, rw - 54.0f - 22.0f);
            gfx_.text(FONT_BODY, 15, shownSub, rx + 54.0f, y + 37.0f, sel ? C_INK_SOFT : C_MUTED);
        }

        if (n > visible) {
            const float trackX = Gfx::VW - 22.0f, trackY = y0, trackH = visible * rowH - 6.0f;
            gfx_.roundRect(trackX, trackY, 5.0f, trackH, 2.5f, rgba(255, 255, 255, 26));
            const float thumbH = std::max(34.0f, trackH * visible / n);
            const float maxTop = static_cast<float>(std::max(1, n - visible));
            const float thumbY = trackY + (trackH - thumbH) * (static_cast<float>(first) / maxTop);
            gfx_.roundRect(trackX, thumbY, 5.0f, thumbH, 2.5f, C_WHITE);
        }
    }

    float hx = Gfx::VW - 30.0f;
    hx = renderNsHintRight(hx, 674, "B", i18n::tr("common.back"));
    if (n > 0) {
        hx = renderNsHintRight(hx, 674, "Y", i18n::tr("ra.reset_local"));
        hx = renderNsHintRight(hx, 674, "L/R", i18n::tr("common.page"));
        renderNsHintRight(hx, 674, i18n::tr("hints.dpad"), i18n::tr("common.move"));
    }
}

// ============================================================================
// Confirm / toast
// ============================================================================

void App::renderConfirm() {
    const float w = 640, h = 256, x = (Gfx::VW - w) * 0.5f, y = (Gfx::VH - h) * 0.5f;
    gfx_.roundRect(x - 4, y + 4, w + 8, h + 8, kRadiusPanel + 4, rgba(0, 0, 0, 60));
    gfx_.roundRect(x, y, w, h, kRadiusPanel, rgba(28, 28, 35));
    gfx_.roundRect(x, y, 8, h, 4, C_RED);
    gfx_.text(FONT_BODY_BOLD, 30, confirmTitle_, x + 40, y + 32, C_WHITE);
    gfx_.fillRect(x + 40, y + 82, 48, 3, C_RED);
    gfx_.textWrapped(FONT_BODY, 21, confirmMsg_, x + 40, y + 104, w - 80, C_SOFT, 1.35f, 4);
    float hx = x + 40;
    hx = renderNsHint(hx, y + h - 54, "A", i18n::tr("confirm.yes"));
    renderNsHint(hx, y + h - 54, "B", i18n::tr("confirm.no"));
}

void App::renderToast() {
    if (toast_.empty() || fsx::monotonic_ms() >= toastUntil_) return;
    uint64_t remaining = toastUntil_ - fsx::monotonic_ms();
    int alpha = remaining < 350 ? static_cast<int>(255 * remaining / 350) : 255;
    float tw = gfx_.textWidth(FONT_BODY_BOLD, 20, toast_);
    float w = tw + 54, h = 44;
    float cx = Gfx::VW * 0.5f;
    float y = 678.0f;
    if (screen_ == Screen::Game) {
        y = 604.0f;
    } else if (screen_ == Screen::Library) {
        y = 588.0f;
        cx += 40.0f; // roughly centred in the area right of the red sidebar
    }
    float x = cx - w * 0.5f;
    gfx_.roundRect(x, y, w, h, kRadiusRow, rgba(14, 14, 18, alpha * 235 / 255));
    gfx_.text(FONT_BODY_BOLD, 20, toast_, cx, y + 9.5f, withAlpha(C_WHITE, alpha), 1);
}

// Splits an achievement title into at most two lines, word-wrapping at maxW
// and ellipsizing only the second line when even two lines are not enough.
static void wrapUnlockTitle(Gfx& g, const std::string& text, float maxW, std::string& line1,
                            std::string& line2) {
    line1.clear();
    line2.clear();
    if (g.textWidth(FONT_BODY_BOLD, 18, text) <= maxW) {
        line1 = text;
        return;
    }
    std::vector<std::string> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        const size_t j = i;
        while (i < text.size() && text[i] != ' ') ++i;
        if (i > j) words.push_back(text.substr(j, i - j));
    }
    if (words.empty()) {
        line1 = g.ellipsize(FONT_BODY_BOLD, 18, text, maxW);
        return;
    }
    std::string current;
    size_t split = 0;
    for (size_t k = 0; k < words.size(); ++k) {
        const std::string candidate = current.empty() ? words[k] : current + " " + words[k];
        if (g.textWidth(FONT_BODY_BOLD, 18, candidate) <= maxW) {
            current = candidate;
            split = k + 1;
        } else {
            break;
        }
    }
    if (split == 0) {
        line1 = g.ellipsize(FONT_BODY_BOLD, 18, text, maxW);
        return;
    }
    line1 = current;
    if (split >= words.size()) return;
    std::string rest;
    for (size_t k = split; k < words.size(); ++k) {
        if (!rest.empty()) rest += ' ';
        rest += words[k];
    }
    line2 = g.ellipsize(FONT_BODY_BOLD, 18, rest, maxW);
}

// Minimal square achievement card in the top-right corner (Steam/PC style).
void App::renderUnlockNotice() {
    const uint64_t now = fsx::monotonic_ms();
    if (raUnlock_.title.empty() || raUnlockUntil_ == 0 || now >= raUnlockUntil_) return;

    const uint64_t remaining = raUnlockUntil_ - now;
    const uint64_t elapsed = now > raUnlockStart_ ? now - raUnlockStart_ : 0;
    int alpha = 255;
    if (elapsed < 180) alpha = static_cast<int>(255 * elapsed / 180);
    if (remaining < 420) {
        const int out = static_cast<int>(255 * remaining / 420);
        if (out < alpha) alpha = out;
    }
    if (alpha <= 0) return;

    // Short slide-in from the right edge.
    float t = elapsed >= 240 ? 1.0f : static_cast<float>(elapsed) / 240.0f;
    t = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    const float slide = (1.0f - t) * 28.0f;

    const float w = 440.0f;
    std::string title1, title2;
    wrapUnlockTitle(gfx_, raUnlock_.title, w - 68.0f - 16.0f, title1, title2);
    const bool twoLines = !title2.empty();
    const float h = twoLines ? 92.0f : 72.0f;
    const float x = Gfx::VW - 24.0f - w + slide;
    const float y = 20.0f;

    // Subtle square shadow + dark panel with a 1px border.
    gfx_.fillRect(x + 3.0f, y + 3.0f, w, h, rgba(0, 0, 0, alpha * 70 / 255));
    gfx_.fillRect(x, y, w, h, rgba(15, 18, 24, alpha * 246 / 255));
    gfx_.outlineRect(x, y, w, h, 1.0f, rgba(255, 255, 255, alpha * 34 / 255));

    const SDL_Color accent = rgba(88, 166, 255);
    const SDL_Color muted = rgba(174, 184, 198);

    // Square icon tile: captured game thumbnail when available, otherwise the
    // RetroAchievements star. A small star badge stays as a detail on captures.
    const float tile = 38.0f;
    const float tx = x + 16.0f;
    const float ty = y + (h - tile) * 0.5f;
    if (raThumbTex_) {
        gfx_.drawTexture(raThumbTex_, tx, ty, tile, tile, alpha, false);
        gfx_.outlineRect(tx, ty, tile, tile, 1.0f, rgba(255, 255, 255, alpha * 90 / 255));
        const float badge = 15.0f;
        const float bx = tx + tile - badge, by = ty + tile - badge;
        gfx_.fillRect(bx, by, badge, badge, rgba(12, 15, 20, alpha * 225 / 255));
        drawStar(gfx_, bx + badge * 0.5f, by + badge * 0.5f, 4.7f, withAlpha(C_WHITE, alpha));
    } else {
        gfx_.fillRect(tx, ty, tile, tile, rgba(38, 92, 170, alpha));
        gfx_.outlineRect(tx, ty, tile, tile, 1.0f, rgba(130, 185, 255, alpha * 90 / 255));
        drawStar(gfx_, tx + tile * 0.5f, ty + tile * 0.5f, 9.0f, withAlpha(C_WHITE, alpha));
    }

    const char* labelKey = raUnlock_.gameCompleted ? "ra.toast.completed_label" : "ra.toast.unlocked_label";
    gfx_.text(FONT_BODY_BOLD, 12, i18n::tr(labelKey), x + 68.0f, y + 13.0f, withAlpha(accent, alpha));

    if (!raUnlock_.gameCompleted && raUnlock_.points > 0) {
        const std::string pts = i18n::trf("ra.toast.points", raUnlock_.points);
        const float pw = gfx_.textWidth(FONT_BODY_BOLD, 12, pts);
        gfx_.text(FONT_BODY_BOLD, 12, pts, x + w - 16.0f - pw, y + 13.0f, withAlpha(muted, alpha));
    }

    gfx_.text(FONT_BODY_BOLD, 18, title1, x + 68.0f, y + 31.0f, withAlpha(C_WHITE, alpha));
    if (!title2.empty()) {
        gfx_.text(FONT_BODY_BOLD, 18, title2, x + 68.0f, y + 51.0f, withAlpha(C_WHITE, alpha));
    }
    (void)twoLines;
}
