// Software post-processing "shaders" for the emulator frame:
//   0 none (pass-through), 1 scanlines, 2 LCD pixel grid, 3 Pixel Transparency (GBC)
// plus optional temporal ghosting. The frame is expanded to src*k x src*k
// (k = physical output height / 144) so the grid lines land on real pixels.
#pragma once

#include <SDL.h>

#include <cstdint>
#include <vector>

class FrameShader {
public:
    ~FrameShader();

    void shutdown();
    void resetHistory();
    void setRenderer(SDL_Renderer* r) { ren_ = r; }

    // mode: 0 none, 1 scanlines, 2 LCD grid, 3 Pixel Transparency (GBC)
    // ghost: 0..1 blend factor with the previous frame
    // intensity: 0..1 overall strength of the shader (0 = off, 1 = full effect)
    // Returns the processed texture (caller must not destroy it), or nullptr on failure.
    SDL_Texture* process(const uint32_t* src, int srcW, int srcH, int physicalOutH, int mode, float ghost,
                         float intensity);
    int outputScale() const { return k_; }

private:
    void ensureTexture(int w, int h);
    void buildCoverage(int k);

    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* tex_ = nullptr;
    int texW_ = 0, texH_ = 0;
    int k_ = 0;
    std::vector<uint32_t> buf_;   // processed ARGB8888 output (texW x texH)
    std::vector<uint32_t> cells_; // per source pixel colour after transparency/ghost
    std::vector<uint32_t> prev_;  // previous source frame (for ghosting)
    std::vector<float> lum_;      // source luminance 0..1
    std::vector<float> cov_;      // k*k LCD grid coverage (1 = pixel, 0 = gap)
    bool hasPrev_ = false;
};
