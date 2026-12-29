// 2D drawing helpers over SDL_Renderer with a virtual 1280x720 canvas.
#pragma once

#include <SDL.h>
#include <SDL_ttf.h>

#include <string>
#include <unordered_map>

enum FontId { FONT_PIXEL = 0, FONT_UI, FONT_UI_BOLD, FONT_BODY, FONT_BODY_BOLD, FONT_COUNT };

inline SDL_Color rgba(int r, int g, int b, int a = 255) {
    SDL_Color c;
    c.r = static_cast<Uint8>(r);
    c.g = static_cast<Uint8>(g);
    c.b = static_cast<Uint8>(b);
    c.a = static_cast<Uint8>(a);
    return c;
}

class Gfx {
public:
    static const int VW = 1280;
    static const int VH = 720;

    bool init(SDL_Renderer* r, const std::string& fontDir);
    void shutdown();
    void updateViewport(int outW, int outH);

    int outW() const { return outW_; }
    int outH() const { return outH_; }
    float scale() const { return S_; }

    void beginFrame(SDL_Color clear);
    void present();

    void fillRect(float x, float y, float w, float h, SDL_Color c);
    void fillRectA(float x, float y, float w, float h, SDL_Color c, int alpha);
    void outlineRect(float x, float y, float w, float h, float thick, SDL_Color c);
    void roundRect(float x, float y, float w, float h, float radius, SDL_Color c);
    void roundPanel(float x, float y, float w, float h, float radius, SDL_Color fill, SDL_Color border,
                    float borderW = 2.0f);
    void circle(float cx, float cy, float radius, SDL_Color c);

    float textWidth(FontId f, float px, const std::string& s);
    float textHeight(FontId f, float px);
    void text(FontId f, float px, const std::string& s, float x, float y, SDL_Color c, int align = 0);
    void textWrapped(FontId f, float px, const std::string& s, float x, float y, float maxW, SDL_Color c,
                     float lineMul = 1.35f, int maxLines = 0);
    std::string ellipsize(FontId f, float px, const std::string& s, float maxW);

    SDL_Texture* createTextureFromSurface(SDL_Surface* surf, int* w = nullptr, int* h = nullptr);
    SDL_Texture* createTextureFromRGBA(const uint8_t* pixels, int w, int h); // RGBA8888
    void destroyTexture(SDL_Texture*& t);
    void drawTexture(SDL_Texture* t, float x, float y, float w, float h, int alpha = 255, bool linear = false);
    // Draws ignoring the texture's alpha channel (the emulator frame is XRGB8888).
    void drawTextureOpaque(SDL_Texture* t, float x, float y, float w, float h, bool linear = false);
    void drawTexturePart(SDL_Texture* t, const SDL_Rect* src, float x, float y, float w, float h, int alpha = 255,
                         bool linear = false);

    SDL_Renderer* renderer() { return r_; }
    void flushTextCache();

private:
    SDL_Texture* roundTexture(int wpx, int hpx, int rpx);
    TTF_Font* getFont(FontId f, int pxPx);

    SDL_Renderer* r_ = nullptr;
    int outW_ = 1280, outH_ = 720;
    float S_ = 1.0f;
    int offX_ = 0, offY_ = 0;
    std::string fontPath_[FONT_COUNT];
    std::unordered_map<int, TTF_Font*> fonts_;
    std::unordered_map<std::string, SDL_Texture*> roundCache_;
    std::unordered_map<std::string, SDL_Texture*> textCache_;
};
