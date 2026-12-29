#include "shader.h"

#include <algorithm>
#include <cmath>

namespace {

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline float smoothstepf(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

inline int clamp255(float v) {
    int i = static_cast<int>(v + 0.5f);
    return i < 0 ? 0 : (i > 255 ? 255 : i);
}

inline uint32_t packRgb(int r, int g, int b) {
    return (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
}

inline float hash2(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
}

inline float valueNoise(float x, float y) {
    int xi = static_cast<int>(std::floor(x));
    int yi = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(xi);
    float fy = y - static_cast<float>(yi);
    float u = fx * fx * (3.0f - 2.0f * fx);
    float v = fy * fy * (3.0f - 2.0f * fy);
    float a = hash2(xi, yi);
    float b = hash2(xi + 1, yi);
    float c = hash2(xi, yi + 1);
    float d = hash2(xi + 1, yi + 1);
    return (a + (b - a) * u) * (1.0f - v) + (c + (d - c) * u) * v;
}

}  // namespace

FrameShader::~FrameShader() { shutdown(); }

void FrameShader::shutdown() {
    if (tex_) {
        SDL_DestroyTexture(tex_);
        tex_ = nullptr;
    }
    texW_ = texH_ = 0;
    k_ = 0;
    buf_.clear();
    cells_.clear();
    prev_.clear();
    lum_.clear();
    cov_.clear();
    hasPrev_ = false;
}

void FrameShader::resetHistory() {
    hasPrev_ = false;
    std::fill(prev_.begin(), prev_.end(), 0u);
}

void FrameShader::ensureTexture(int w, int h) {
    if (tex_ && w == texW_ && h == texH_) return;
    if (tex_) {
        SDL_DestroyTexture(tex_);
        tex_ = nullptr;
    }
    tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (tex_) {
        texW_ = w;
        texH_ = h;
        buf_.assign(static_cast<size_t>(w) * h, 0u);
    } else {
        texW_ = texH_ = 0;
    }
}

void FrameShader::buildCoverage(int k) {
    cov_.assign(static_cast<size_t>(k) * k, 1.0f);
    const float gapHalf = 0.080f; // half width of a grid line, in cell units
    const float soft = 0.070f;    // softness of the edge
    for (int py = 0; py < k; ++py) {
        float fy = (static_cast<float>(py) + 0.5f) / static_cast<float>(k);
        float dy = 0.5f - std::fabs(fy - 0.5f); // 0 at the boundary, 0.5 at the cell centre
        float ay = smoothstepf(gapHalf, gapHalf + soft, dy);
        for (int px = 0; px < k; ++px) {
            float fx = (static_cast<float>(px) + 0.5f) / static_cast<float>(k);
            float dx = 0.5f - std::fabs(fx - 0.5f);
            float ax = smoothstepf(gapHalf, gapHalf + soft, dx);
            cov_[static_cast<size_t>(py) * k + px] = ax * ay;
        }
    }
}

SDL_Texture* FrameShader::process(const uint32_t* src, int srcW, int srcH, int physicalOutH, int mode, float ghost,
                                  float intensity) {
    if (!ren_ || !src || srcW <= 0 || srcH <= 0) return nullptr;
    const float ti = clamp01(intensity); // 0 = shader off, 1 = full effect
    int k = static_cast<int>(std::floor(static_cast<float>(physicalOutH) / static_cast<float>(srcH)));
    if (k < 2) k = 2;
    if (k > 8) k = 8;
    k_ = k;
    const int W = srcW * k;
    const int H = srcH * k;
    ensureTexture(W, H);
    if (!tex_) return nullptr;
    if (static_cast<int>(cov_.size()) != k * k) buildCoverage(k);

    const size_t n = static_cast<size_t>(srcW) * srcH;
    if (lum_.size() != n) {
        lum_.assign(n, 0.0f);
        prev_.assign(n, 0u);
        hasPrev_ = false;
    }
    cells_.resize(n);

    for (size_t i = 0; i < n; ++i) {
        uint32_t c = src[i];
        float r = static_cast<float>((c >> 16) & 0xFF) / 255.0f;
        float g = static_cast<float>((c >> 8) & 0xFF) / 255.0f;
        float b = static_cast<float>(c & 0xFF) / 255.0f;
        lum_[i] = 0.299f * r + 0.587f * g + 0.114f * b;
    }

    const bool doGhost = ghost > 0.001f && hasPrev_;
    const float gm = clamp01(ghost);

    for (int y = 0; y < srcH; ++y) {
        for (int x = 0; x < srcW; ++x) {
            const size_t idx = static_cast<size_t>(y) * srcW + x;
            uint32_t c = src[idx];
            float r = static_cast<float>((c >> 16) & 0xFF) / 255.0f;
            float g = static_cast<float>((c >> 8) & 0xFF) / 255.0f;
            float b = static_cast<float>(c & 0xFF) / 255.0f;

            if (mode == 3) {
                // Pixel Transparency (inspired by the GBC "pixel transparency" look):
                // bright pixels are unlit/transparent areas where the reflective
                // backing of the LCD shows through, slightly textured and dimmer
                // than pure white; dark pixels cast a soft drop shadow on it.
                const float l = lum_[idx];
                const float w = smoothstepf(0.46f, 0.95f, l) * 0.64f * ti;
                if (w > 0.001f) {
                    const float n1 = valueNoise(x * 0.33f, y * 0.33f);
                    const float n2 = hash2(x + 17, y + 31);
                    const float sheen = 0.5f + 0.5f * std::sin(x * 0.055f + y * 0.085f);
                    const float vx = (x + 0.5f) / srcW - 0.5f;
                    const float vy = (y + 0.5f) / srcH - 0.5f;
                    const float vig = 1.0f - 0.5f * (vx * vx + vy * vy) * 1.4f;
                    const float m = (0.88f + 0.10f * n1 + 0.05f * sheen) * (0.93f + 0.09f * vig) +
                                    0.03f * (n2 - 0.5f);
                    const float br = 0.68f * m;
                    const float bg = 0.73f * m;
                    const float bb = 0.64f * m;

                    float sh = 0.0f;
                    if (x > 0) {
                        float nl = lum_[idx - 1];
                        if (nl < 0.45f) sh = std::max(sh, (0.45f - nl) * 0.85f);
                    }
                    if (y > 0) {
                        float nu = lum_[idx - srcW];
                        if (nu < 0.45f) sh = std::max(sh, (0.45f - nu) * 1.20f);
                    }
                    if (x > 0 && y > 0) {
                        float nul = lum_[idx - srcW - 1];
                        if (nul < 0.45f) sh = std::max(sh, (0.45f - nul) * 0.70f);
                    }
                    sh = std::min(sh, 0.55f) * ti;
                    float shf = 1.0f - sh * w * 1.9f;
                    if (shf < 0.55f) shf = 0.55f;

                    r = r * (1.0f - w) + br * shf * w;
                    g = g * (1.0f - w) + bg * shf * w;
                    b = b * (1.0f - w) + bb * shf * w;
                }
            }

            if (doGhost) {
                uint32_t p = prev_[idx];
                float pr = static_cast<float>((p >> 16) & 0xFF) / 255.0f;
                float pg = static_cast<float>((p >> 8) & 0xFF) / 255.0f;
                float pb = static_cast<float>(p & 0xFF) / 255.0f;
                r = r * (1.0f - gm) + pr * gm;
                g = g * (1.0f - gm) + pg * gm;
                b = b * (1.0f - gm) + pb * gm;
            }

            uint32_t packed = packRgb(clamp255(r * 255.0f), clamp255(g * 255.0f), clamp255(b * 255.0f));
            cells_[idx] = packed;
            prev_[idx] = packed;
        }
    }
    hasPrev_ = true;

    // per-subpixel multiplier/offset for the chosen mode
    float fac[64];
    float add[64];
    for (int i = 0; i < k * k; ++i) {
        fac[i] = 1.0f;
        add[i] = 0.0f;
    }
    if (mode == 1) {
        // Smooth scanlines: the lower part of every emulated row is darkened.
        // At intensity 0 there is no change at all (factor 1.0).
        for (int py = 0; py < k; ++py) {
            float rf = (static_cast<float>(py) + 0.5f) / static_cast<float>(k);
            float full = 1.02f - 0.44f * smoothstepf(0.30f, 0.95f, rf);
            float s = 1.0f + ti * (full - 1.0f);
            for (int px = 0; px < k; ++px) fac[py * k + px] = s;
        }
    } else if (mode == 2) {
        // LCD pixel grid: dark seams between cells, slight brightness compensation.
        for (int i = 0; i < k * k; ++i) {
            float c = cov_[i];
            float fullFac = (0.16f * (1.0f - c) + c) * 1.06f;
            float fullAdd = 6.0f * (1.0f - c);
            fac[i] = 1.0f + ti * (fullFac - 1.0f);
            add[i] = ti * fullAdd;
        }
    } else if (mode == 3) {
        // Pixel Transparency: the grid seams show the darker backing material.
        for (int i = 0; i < k * k; ++i) {
            float c = cov_[i];
            float fullFac = (0.36f * (1.0f - c) + c) * 1.03f;
            fac[i] = 1.0f + ti * (fullFac - 1.0f);
            add[i] = 0.0f;
        }
    }

    for (int y = 0; y < srcH; ++y) {
        for (int x = 0; x < srcW; ++x) {
            uint32_t c = cells_[static_cast<size_t>(y) * srcW + x];
            float cr = static_cast<float>((c >> 16) & 0xFF);
            float cg = static_cast<float>((c >> 8) & 0xFF);
            float cb = static_cast<float>(c & 0xFF);
            for (int py = 0; py < k; ++py) {
                uint32_t* out = &buf_[static_cast<size_t>(y * k + py) * W + x * k];
                for (int px = 0; px < k; ++px) {
                    int i = py * k + px;
                    float f = fac[i];
                    float a = add[i];
                    out[px] = packRgb(clamp255(cr * f + a), clamp255(cg * f + a), clamp255(cb * f + a));
                }
            }
        }
    }

    SDL_UpdateTexture(tex_, nullptr, buf_.data(), W * static_cast<int>(sizeof(uint32_t)));
    return tex_;
}
