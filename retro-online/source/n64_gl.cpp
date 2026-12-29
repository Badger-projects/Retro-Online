// Off-screen GLES3 context + FBO readback for the Mupen64Plus-Next core.
// Based on the known-working EGL setup of NS2xN64-Enhanced (EGL default display
// + ES3 context on nwindowGetDefault, FBO RGBA8 + depth24_stencil8), but the
// frame is read back with glReadPixels and presented through Retro Online's
// existing SDL renderer instead of drawing directly to the window.
#include "n64_gl.h"

#include <cstdio>
#include <cstring>

#include "fs_utils.h"

#if defined(__SWITCH__) && !defined(RETRO_NO_N64)
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <switch.h>

struct N64Gl::Impl {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    EGLConfig config = nullptr;
    // SDL's EGL state, restored after every core GL call.
    EGLDisplay savedDisplay = EGL_NO_DISPLAY;
    EGLContext savedContext = EGL_NO_CONTEXT;
    EGLSurface savedDraw = EGL_NO_SURFACE;
    EGLSurface savedRead = EGL_NO_SURFACE;
    bool haveSaved = false;
    GLuint fbo = 0;
    GLuint tex = 0;
    GLuint depth = 0;
    int w = 0, h = 0;
    bool current = false;
    bool ownsSurface = false;
    bool restoreWarned = false;
    std::vector<uint8_t> rgba;
};

namespace {

void logEglError(const char* where, int err) {
    fsx::log_msg("n64gl: %s fallo (EGL error 0x%x)", where, err);
}

}  // namespace

N64Gl& N64Gl::instance() {
    static N64Gl inst;
    return inst;
}

N64Gl::N64Gl() = default;
N64Gl::~N64Gl() { release(); }

bool N64Gl::active() const { return impl_ && impl_->context != EGL_NO_CONTEXT && impl_->fbo != 0; }

void* N64Gl::procAddress(const char* name) const {
    return reinterpret_cast<void*>(eglGetProcAddress(name));
}

uintptr_t N64Gl::framebuffer() const { return impl_ ? static_cast<uintptr_t>(impl_->fbo) : 0; }
void N64Gl::bindFramebuffer() {
    if (impl_ && impl_->current && impl_->fbo) glBindFramebuffer(GL_FRAMEBUFFER, impl_->fbo);
}
int N64Gl::width() const { return impl_ ? impl_->w : 0; }
int N64Gl::height() const { return impl_ ? impl_->h : 0; }

void N64Gl::makeCurrent() {
    if (!impl_ || !impl_->context || impl_->current) return;
    if (eglMakeCurrent(impl_->display, impl_->surface, impl_->surface, impl_->context) == EGL_FALSE) {
        logEglError("eglMakeCurrent(N64)", eglGetError());
        return;
    }
    impl_->current = true;
}

void N64Gl::restore() {
    if (!impl_ || !impl_->current) return;
    bool ok = false;
    if (impl_->haveSaved && impl_->savedDisplay != EGL_NO_DISPLAY && impl_->savedContext != EGL_NO_CONTEXT) {
        EGLSurface draw = impl_->savedDraw;
        EGLSurface read = impl_->savedRead != EGL_NO_SURFACE ? impl_->savedRead : draw;
        if (draw != EGL_NO_SURFACE) {
            ok = eglMakeCurrent(impl_->savedDisplay, draw, read, impl_->savedContext) == EGL_TRUE;
        } else {
            ok = eglMakeCurrent(impl_->savedDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, impl_->savedContext) == EGL_TRUE;
        }
    }
    if (!ok) {
        // No SDL EGL context saved (or restore failed): at least detach ours.
        eglMakeCurrent(impl_->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (impl_->haveSaved && !impl_->restoreWarned) {
            impl_->restoreWarned = true;
            fsx::log_msg("n64gl: no se pudo restaurar el contexto EGL de SDL (error 0x%x)", eglGetError());
        }
    }
    impl_->current = false;
}

bool N64Gl::acquire(int width, int height) {
    if (active() && impl_->w == width && impl_->h == height) return true;
    release();
    if (width <= 0 || height <= 0) return false;

    impl_ = new Impl();
    impl_->w = width;
    impl_->h = height;
    Impl* g = impl_;

    // Remember SDL's current EGL context/surface so the UI can continue using
    // its own renderer between core frames.
    g->savedDisplay = eglGetCurrentDisplay();
    g->savedContext = eglGetCurrentContext();
    g->savedDraw = eglGetCurrentSurface(EGL_DRAW);
    g->savedRead = eglGetCurrentSurface(EGL_READ);
    g->haveSaved = (g->savedDisplay != EGL_NO_DISPLAY && g->savedContext != EGL_NO_CONTEXT);
    fsx::log_msg("n64gl: EGL de SDL display=%p context=%p surface=%p", (void*)g->savedDisplay,
                 (void*)g->savedContext, (void*)g->savedDraw);

    g->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g->display == EGL_NO_DISPLAY) {
        logEglError("eglGetDisplay", eglGetError());
        release();
        return false;
    }
    EGLint major = 0, minor = 0;
    if (eglInitialize(g->display, &major, &minor) == EGL_FALSE) {
        logEglError("eglInitialize", eglGetError());
        release();
        return false;
    }
    eglBindAPI(EGL_OPENGL_ES_API);

    // 1) Preferred: a tiny pbuffer surface on an ES3 config (pure off-screen
    //    context; does not touch SDL's window surface on nwindowGetDefault).
    {
        const EGLint pcfgAttr[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                                   EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                                   EGL_NONE};
        EGLConfig pcfg = nullptr;
        EGLint pn = 0;
        if (eglChooseConfig(g->display, pcfgAttr, &pcfg, 1, &pn) == EGL_TRUE && pn > 0 && pcfg) {
            const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
            EGLSurface s = eglCreatePbufferSurface(g->display, pcfg, pb);
            if (s != EGL_NO_SURFACE) {
                g->config = pcfg;
                g->surface = s;
                fsx::log_msg("n64gl: surface pbuffer 16x16");
            }
        }
    }
    // 2) Fallback: a window surface on the default nwindow (same approach as
    //    NS2xN64-Enhanced). The FBO is still all we render to.
    if (g->surface == EGL_NO_SURFACE) {
        const EGLint cfgAttr[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                                  EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
        EGLConfig wcfg = nullptr;
        EGLint ncfg = 0;
        if (eglChooseConfig(g->display, cfgAttr, &wcfg, 1, &ncfg) == EGL_TRUE && ncfg > 0 && wcfg) {
            g->config = wcfg;
            g->surface = eglCreateWindowSurface(g->display, wcfg, nwindowGetDefault(), nullptr);
            fsx::log_msg("n64gl: surface de ventana -> %s (error 0x%x)",
                         g->surface != EGL_NO_SURFACE ? "ok" : "no disponible",
                         g->surface != EGL_NO_SURFACE ? 0 : eglGetError());
        }
    }
    if (!g->config) {
        logEglError("eglChooseConfig(ES3)", eglGetError());
        release();
        return false;
    }
    g->ownsSurface = (g->surface != EGL_NO_SURFACE);

    const EGLint ctxAttr[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    g->context = eglCreateContext(g->display, g->config, EGL_NO_CONTEXT, ctxAttr);
    if (g->context == EGL_NO_CONTEXT) {
        logEglError("eglCreateContext(ES3)", eglGetError());
        release();
        return false;
    }
    bool made = false;
    if (g->surface != EGL_NO_SURFACE) {
        made = eglMakeCurrent(g->display, g->surface, g->surface, g->context) == EGL_TRUE;
    }
    if (!made) {
        // 3) Last resort: surfaceless context (EGL_KHR_surfaceless_context).
        made = eglMakeCurrent(g->display, EGL_NO_SURFACE, EGL_NO_SURFACE, g->context) == EGL_TRUE;
    }
    if (!made) {
        logEglError("eglMakeCurrent(N64)", eglGetError());
        release();
        return false;
    }
    g->current = true;
    fsx::log_msg("n64gl: contexto GLES3 creado (%s), EGL %d.%d", g->surface != EGL_NO_SURFACE ? "surface" : "surfaceless",
                 major, minor);

    // FBO + RGBA8 texture + depth24-stencil8 renderbuffer (same layout as
    // NS2xN64's game surface).
    glGenTextures(1, &g->tex);
    glBindTexture(GL_TEXTURE_2D, g->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenRenderbuffers(1, &g->depth);
    glBindRenderbuffer(GL_RENDERBUFFER, g->depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glGenFramebuffers(1, &g->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g->tex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g->depth);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        fsx::log_msg("n64gl: FBO incompleto (0x%x, %dx%d)", status, width, height);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        restore();
        release();
        return false;
    }
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    fsx::log_msg("n64gl: FBO %u listo (%dx%d)", (unsigned)g->fbo, width, height);
    restore();
    return true;
}

void N64Gl::release() {
    if (!impl_) return;
    Impl* g = impl_;
    if (g->context != EGL_NO_CONTEXT) {
        // Make our context current to delete its GL objects safely.
        if (!g->current) {
            bool made = false;
            if (g->surface != EGL_NO_SURFACE)
                made = eglMakeCurrent(g->display, g->surface, g->surface, g->context) == EGL_TRUE;
            if (!made) made = eglMakeCurrent(g->display, EGL_NO_SURFACE, EGL_NO_SURFACE, g->context) == EGL_TRUE;
            g->current = made;
        }
        if (g->current) {
            if (g->fbo) glDeleteFramebuffers(1, &g->fbo);
            if (g->depth) glDeleteRenderbuffers(1, &g->depth);
            if (g->tex) glDeleteTextures(1, &g->tex);
            g->fbo = g->tex = g->depth = 0;
        }
        eglMakeCurrent(g->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(g->display, g->context);
        g->context = EGL_NO_CONTEXT;
        g->current = false;
    }
    if (g->ownsSurface && g->surface != EGL_NO_SURFACE) {
        eglDestroySurface(g->display, g->surface);
    }
    g->surface = EGL_NO_SURFACE;
    // Restore SDL's context (we never eglTerminate: the display may be shared).
    if (g->haveSaved && g->savedDisplay != EGL_NO_DISPLAY && g->savedContext != EGL_NO_CONTEXT) {
        EGLSurface draw = g->savedDraw;
        EGLSurface read = g->savedRead != EGL_NO_SURFACE ? g->savedRead : draw;
        if (draw != EGL_NO_SURFACE)
            eglMakeCurrent(g->savedDisplay, draw, read, g->savedContext);
        else
            eglMakeCurrent(g->savedDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, g->savedContext);
    }
    delete impl_;
    impl_ = nullptr;
}

bool N64Gl::readPixels(int w, int h, bool bottomLeftOrigin, std::vector<uint32_t>& out, int& outW, int& outH) {
    if (!impl_ || !impl_->current || !impl_->fbo) return false;
    if (w <= 0 || h <= 0) return false;
    if (w > impl_->w) w = impl_->w;
    if (h > impl_->h) h = impl_->h;
    Impl* g = impl_;
    g->rgba.resize(static_cast<size_t>(w) * h * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, g->rgba.data());
    out.resize(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; ++y) {
        // glReadPixels returns rows starting at the GL bottom (y=0). If the
        // core renders GL-style (bottom_left_origin), the game's top row is the
        // last one read, so reverse the rows to get a normal top-down image.
        const int sy = bottomLeftOrigin ? (h - 1 - y) : y;
        const uint8_t* src = g->rgba.data() + static_cast<size_t>(sy) * w * 4;
        uint32_t* dst = out.data() + static_cast<size_t>(y) * w;
        for (int x = 0; x < w; ++x) {
            dst[x] = (static_cast<uint32_t>(src[x * 4]) << 16) | (static_cast<uint32_t>(src[x * 4 + 1]) << 8) |
                     static_cast<uint32_t>(src[x * 4 + 2]);
        }
    }
    outW = w;
    outH = h;
    return true;
}

#else  // Switch 1 build (RETRO_NO_N64) or desktop host harness: no N64 core / EGL

struct N64Gl::Impl {};

N64Gl& N64Gl::instance() {
    static N64Gl inst;
    return inst;
}
N64Gl::N64Gl() = default;
N64Gl::~N64Gl() = default;
bool N64Gl::acquire(int, int) { return false; }
void N64Gl::release() {}
bool N64Gl::active() const { return false; }
void N64Gl::makeCurrent() {}
void N64Gl::restore() {}
uintptr_t N64Gl::framebuffer() const { return 0; }
void N64Gl::bindFramebuffer() {}
int N64Gl::width() const { return 0; }
int N64Gl::height() const { return 0; }
bool N64Gl::readPixels(int, int, bool, std::vector<uint32_t>&, int&, int&) { return false; }
void* N64Gl::procAddress(const char*) const { return nullptr; }

#endif
