#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "fs_utils.h"

namespace {

inline int iround(float v) { return static_cast<int>(std::lround(v)); }

void setColor(SDL_Renderer* r, SDL_Color c, int alpha = 255) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, static_cast<Uint8>(alpha));
}

}  // namespace

bool Gfx::init(SDL_Renderer* r, const std::string& fontDir) {
    r_ = r;
    if (TTF_Init() != 0) {
        fsx::log_msg("gfx: TTF_Init failed: %s", TTF_GetError());
        return false;
    }
    fontPath_[FONT_PIXEL] = fontDir + "/PressStart2P-Regular.ttf";
    fontPath_[FONT_UI] = fontDir + "/Silkscreen-Regular.ttf";
    fontPath_[FONT_UI_BOLD] = fontDir + "/Silkscreen-Bold.ttf";
    fontPath_[FONT_BODY] = fontDir + "/Lato-Regular.ttf";
    fontPath_[FONT_BODY_BOLD] = fontDir + "/Lato-Bold.ttf";
    return true;
}

void Gfx::shutdown() {
    flushTextCache();
    for (auto& kv : fonts_) {
        if (kv.second) TTF_CloseFont(kv.second);
    }
    fonts_.clear();
    for (auto& kv : roundCache_) {
        if (kv.second) SDL_DestroyTexture(kv.second);
    }
    roundCache_.clear();
    if (TTF_WasInit()) TTF_Quit();
}

void Gfx::flushTextCache() {
    for (auto& kv : textCache_) {
        if (kv.second) SDL_DestroyTexture(kv.second);
    }
    textCache_.clear();
}

void Gfx::updateViewport(int outW, int outH) {
    if (outW <= 0 || outH <= 0) return;
    if (outW == outW_ && outH == outH_) return;
    outW_ = outW;
    outH_ = outH;
    float sx = static_cast<float>(outW) / VW;
    float sy = static_cast<float>(outH) / VH;
    S_ = std::min(sx, sy);
    if (S_ <= 0.1f) S_ = 1.0f;
    offX_ = static_cast<int>(std::lround((outW - VW * S_) * 0.5f));
    offY_ = static_cast<int>(std::lround((outH - VH * S_) * 0.5f));
    // Font sizes and cached text depend on the scale.
    flushTextCache();
    for (auto& kv : fonts_) {
        if (kv.second) TTF_CloseFont(kv.second);
    }
    fonts_.clear();
    fsx::log_msg("gfx: output %dx%d scale=%.3f offset=%d,%d", outW_, outH_, S_, offX_, offY_);
}

void Gfx::beginFrame(SDL_Color clear) {
    if (!r_) return;
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    setColor(r_, clear, 255);
    SDL_RenderClear(r_);
}

void Gfx::present() {
    if (r_) SDL_RenderPresent(r_);
}

void Gfx::fillRect(float x, float y, float w, float h, SDL_Color c) {
    if (!r_) return;
    SDL_Rect rc{offX_ + iround(x * S_), offY_ + iround(y * S_), iround(w * S_), iround(h * S_)};
    setColor(r_, c, c.a);
    SDL_RenderFillRect(r_, &rc);
}

void Gfx::fillRectA(float x, float y, float w, float h, SDL_Color c, int alpha) {
    if (!r_) return;
    SDL_Rect rc{offX_ + iround(x * S_), offY_ + iround(y * S_), iround(w * S_), iround(h * S_)};
    setColor(r_, c, alpha);
    SDL_RenderFillRect(r_, &rc);
}

void Gfx::outlineRect(float x, float y, float w, float h, float thick, SDL_Color c) {
    fillRect(x, y, w, thick, c);
    fillRect(x, y + h - thick, w, thick, c);
    fillRect(x, y + thick, thick, h - 2 * thick, c);
    fillRect(x + w - thick, y + thick, thick, h - 2 * thick, c);
}

void Gfx::circle(float cx, float cy, float radius, SDL_Color c) {
    // Approximate with a square-capped cross of horizontal spans.
    int steps = std::max(8, iround(radius * S_ * 2.0f));
    float rv = radius;
    for (int i = 0; i < steps; ++i) {
        float y = -rv + (2.0f * rv) * (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
        float half = std::sqrt(std::max(0.0f, rv * rv - y * y));
        fillRect(cx - half, cy + y - rv / steps, half * 2.0f, 2.0f * rv / steps + 0.35f, c);
    }
}

SDL_Texture* Gfx::roundTexture(int wpx, int hpx, int rpx) {
    if (wpx <= 0 || hpx <= 0) return nullptr;
    rpx = std::min(rpx, std::min(wpx, hpx) / 2);
    char key[64];
    snprintf(key, sizeof(key), "%dx%dx%d", wpx, hpx, rpx);
    auto it = roundCache_.find(key);
    if (it != roundCache_.end()) return it->second;

    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, wpx, hpx, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return nullptr;
    SDL_LockSurface(surf);
    Uint32* px = static_cast<Uint32*>(surf->pixels);
    const float r = static_cast<float>(rpx);
    for (int y = 0; y < hpx; ++y) {
        float py = static_cast<float>(y) + 0.5f;
        for (int x = 0; x < wpx; ++x) {
            float px_ = static_cast<float>(x) + 0.5f;
            float qx = std::max(r - px_, px_ - (static_cast<float>(wpx) - r));
            float qy = std::max(r - py, py - (static_cast<float>(hpx) - r));
            if (qx < 0.0f) qx = 0.0f;
            if (qy < 0.0f) qy = 0.0f;
            float d = std::sqrt(qx * qx + qy * qy);
            float a = r - d + 0.5f;
            if (a < 0.0f) a = 0.0f;
            if (a > 1.0f) a = 1.0f;
            Uint8 alpha = static_cast<Uint8>(a * 255.0f);
            px[y * (surf->pitch / 4) + x] = (static_cast<Uint32>(alpha) << 24) | 0x00FFFFFFu;
        }
    }
    SDL_UnlockSurface(surf);
    SDL_Texture* tex = SDL_CreateTextureFromSurface(r_, surf);
    SDL_FreeSurface(surf);
    if (tex) {
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
    }
    roundCache_[key] = tex;
    return tex;
}

void Gfx::roundRect(float x, float y, float w, float h, float radius, SDL_Color c) {
    if (!r_ || w <= 0 || h <= 0) return;
    int wpx = std::max(1, iround(w * S_));
    int hpx = std::max(1, iround(h * S_));
    int rpx = std::max(0, iround(radius * S_));
    SDL_Texture* t = roundTexture(wpx, hpx, rpx);
    if (!t) return;
    SDL_Rect dst{offX_ + iround(x * S_), offY_ + iround(y * S_), wpx, hpx};
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_RenderCopy(r_, t, nullptr, &dst);
}

void Gfx::roundPanel(float x, float y, float w, float h, float radius, SDL_Color fill, SDL_Color border,
                     float borderW) {
    roundRect(x, y, w, h, radius, border);
    float b = borderW;
    float ir = std::max(0.0f, radius - b);
    roundRect(x + b, y + b, w - 2 * b, h - 2 * b, ir, fill);
}

TTF_Font* Gfx::getFont(FontId f, int pxPx) {
    if (pxPx < 4) pxPx = 4;
    int key = static_cast<int>(f) * 100000 + pxPx;
    auto it = fonts_.find(key);
    if (it != fonts_.end()) return it->second;
    TTF_Font* font = TTF_OpenFont(fontPath_[f].c_str(), pxPx);
    if (!font) {
        fsx::log_msg("gfx: TTF_OpenFont(%s, %d) failed: %s", fontPath_[f].c_str(), pxPx, TTF_GetError());
    }
    fonts_[key] = font;
    return font;
}

float Gfx::textHeight(FontId f, float px) {
    int pxPx = std::max(4, iround(px * S_));
    TTF_Font* font = getFont(f, pxPx);
    if (!font) return px;
    return static_cast<float>(TTF_FontHeight(font)) / S_;
}

float Gfx::textWidth(FontId f, float px, const std::string& s) {
    if (s.empty()) return 0.0f;
    int pxPx = std::max(4, iround(px * S_));
    TTF_Font* font = getFont(f, pxPx);
    if (!font) return 0.0f;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(font, s.c_str(), &w, &h) != 0) return 0.0f;
    return static_cast<float>(w) / S_;
}

void Gfx::text(FontId f, float px, const std::string& s, float x, float y, SDL_Color c, int align) {
    if (!r_ || s.empty()) return;
    int pxPx = std::max(4, iround(px * S_));
    TTF_Font* font = getFont(f, pxPx);
    if (!font) return;

    char keyBuf[64];
    snprintf(keyBuf, sizeof(keyBuf), "%d|%d|%d,%d,%d,%d|", (int)f, pxPx, c.r, c.g, c.b, c.a);
    std::string key = keyBuf + s;
    SDL_Texture* tex = nullptr;
    int tw = 0, th = 0;
    auto it = textCache_.find(key);
    if (it != textCache_.end()) {
        tex = it->second;
        SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
    } else {
        SDL_Surface* surf = TTF_RenderUTF8_Blended(font, s.c_str(), rgba(255, 255, 255, 255));
        if (!surf) return;
        tex = SDL_CreateTextureFromSurface(r_, surf);
        tw = surf->w;
        th = surf->h;
        SDL_FreeSurface(surf);
        if (!tex) return;
        SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(tex, c.a);
        if (textCache_.size() > 2500) flushTextCache();
        textCache_[key] = tex;
    }
    if (!tex) return;
    SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(tex, c.a);
    float wv = static_cast<float>(tw) / S_;
    float dx = x;
    if (align == 1) dx -= wv * 0.5f;
    else if (align == 2) dx -= wv;
    SDL_Rect dst{offX_ + iround(dx * S_), offY_ + iround(y * S_), tw, th};
    SDL_RenderCopy(r_, tex, nullptr, &dst);
}

std::string Gfx::ellipsize(FontId f, float px, const std::string& s, float maxW) {
    if (textWidth(f, px, s) <= maxW) return s;
    const std::string dots = "...";
    float dotsW = textWidth(f, px, dots);
    if (dotsW >= maxW) return "";
    std::string cur = s;
    while (!cur.empty() && textWidth(f, px, cur) + dotsW > maxW) {
        // Drop one UTF-8 code point.
        size_t i = cur.size();
        do { --i; } while (i > 0 && (static_cast<unsigned char>(cur[i]) & 0xC0) == 0x80);
        cur.resize(i);
    }
    return cur + dots;
}

void Gfx::textWrapped(FontId f, float px, const std::string& s, float x, float y, float maxW, SDL_Color c,
                      float lineMul, int maxLines) {
    std::string line;
    float lineH = textHeight(f, px) * lineMul;
    int lines = 0;
    size_t i = 0;
    while (i <= s.size()) {
        size_t sp = s.find(' ', i);
        std::string word = sp == std::string::npos ? s.substr(i) : s.substr(i, sp - i);
        std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(f, px, cand) > maxW) {
            if (maxLines > 0 && lines == maxLines - 1) {
                text(f, px, ellipsize(f, px, cand, maxW), x, y + lines * lineH, c);
                return;
            }
            text(f, px, line, x, y + lines * lineH, c);
            ++lines;
            line = word;
        } else {
            line = cand;
        }
        if (sp == std::string::npos) break;
        i = sp + 1;
    }
    if (!line.empty()) text(f, px, line, x, y + lines * lineH, c);
}

SDL_Texture* Gfx::createTextureFromSurface(SDL_Surface* surf, int* w, int* h) {
    if (!r_ || !surf) return nullptr;
    if (w) *w = surf->w;
    if (h) *h = surf->h;
    return SDL_CreateTextureFromSurface(r_, surf);
}

SDL_Texture* Gfx::createTextureFromRGBA(const uint8_t* pixels, int w, int h) {
    if (!r_ || !pixels || w <= 0 || h <= 0) return nullptr;
    SDL_Texture* t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, pixels, w * 4);
    return t;
}

void Gfx::destroyTexture(SDL_Texture*& t) {
    if (t) {
        SDL_DestroyTexture(t);
        t = nullptr;
    }
}

void Gfx::drawTexture(SDL_Texture* t, float x, float y, float w, float h, int alpha, bool linear) {
    drawTexturePart(t, nullptr, x, y, w, h, alpha, linear);
}

void Gfx::drawTextureOpaque(SDL_Texture* t, float x, float y, float w, float h, bool linear) {
    if (!r_ || !t) return;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(t, linear ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    SDL_Rect dst{offX_ + iround(x * S_), offY_ + iround(y * S_), iround(w * S_), iround(h * S_)};
    SDL_RenderCopy(r_, t, nullptr, &dst);
}

void Gfx::drawTexturePart(SDL_Texture* t, const SDL_Rect* src, float x, float y, float w, float h, int alpha,
                          bool linear) {
    if (!r_ || !t) return;
    SDL_SetTextureAlphaMod(t, static_cast<Uint8>(std::max(0, std::min(255, alpha))));
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, linear ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    SDL_Rect dst{offX_ + iround(x * S_), offY_ + iround(y * S_), iround(w * S_), iround(h * S_)};
    SDL_RenderCopy(r_, t, src, &dst);
}
