// Off-screen GLES3 context for the Mupen64Plus-Next / GLideN64 core.
// The core renders into an FBO; each frame is read back into CPU memory so the
// rest of the app keeps using its SDL2 software/GLES2 renderer. Only available
// on Switch (the desktop host harness compiles a stub that always fails).
#pragma once

#include <cstdint>
#include <vector>

class N64Gl {
public:
    static N64Gl& instance();

    // Creates the EGL/GLES3 context and the FBO (width x height, typically
    // 640x480). Returns false if EGL/GLES3 is unavailable.
    bool acquire(int width, int height);
    void release();
    bool active() const;

    // Switches the current EGL context to the N64 one / back to SDL's.
    void makeCurrent();
    void restore();

    uintptr_t framebuffer() const;
    // Binds the FBO as the current GL_FRAMEBUFFER (context must be current).
    void bindFramebuffer();
    int width() const;
    int height() const;

    // Reads the (w x h) region at the bottom-left of the FBO and converts it to
    // ARGB8888 top-down pixels. bottomLeftOrigin mirrors the libretro
    // retro_hw_render_callback flag (GL-style origin needs a vertical flip).
    bool readPixels(int w, int h, bool bottomLeftOrigin, std::vector<uint32_t>& out, int& outW, int& outH);

    void* procAddress(const char* name) const;

private:
    N64Gl();
    ~N64Gl();
    N64Gl(const N64Gl&) = delete;
    N64Gl& operator=(const N64Gl&) = delete;

    struct Impl;
    Impl* impl_ = nullptr;
};
