#include "core_host.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "fs_utils.h"
#include "n64_gl.h"
#include "settings.h"

#if defined(__SWITCH__)
// ARM64 recompiler arena helpers exported by the patched Mupen64Plus-Next core
// (defined in new_dynarec.c when built for Switch 2 with kaiHEN JIT support).
extern "C" int ns64_prepare_jit(void);
extern "C" void ns64_release_jit(void);
#endif

// FCEUmm, Snes9x, mGBA, Genesis Plus GX, Beetle VB, gw-libretro, PokeMini,
// Yabause and Mupen64Plus-Next libretro entry points are renamed at compile
// time (third_party/*/rename_libretro.h) so all the cores can live in one binary:
//   Gambatte:        retro_*          (not renamed)
//   FCEUmm:          nes_retro_*      (NES / Famicom)
//   Snes9x:          snes_retro_*     (SNES / Super Famicom)
//   mGBA:            gba_retro_*      (Game Boy Advance)
//   Genesis Plus GX: md_retro_*       (Mega Drive / Genesis / Master System / Game Gear)
//   Beetle VB:       vb_retro_*       (Virtual Boy)
//   gw-libretro:     gw_retro_*       (Game & Watch)
//   PokeMini:        pmini_retro_*    (Pokemon Mini)
//   Yabause:         sat_retro_*      (Sega Saturn)
//   Mupen64Plus-Next:n64_retro_*      (Nintendo 64)
#define DECL_CORE_API(p) \
    void p##_set_environment(retro_environment_t cb); \
    void p##_set_video_refresh(retro_video_refresh_t cb); \
    void p##_set_audio_sample(retro_audio_sample_t cb); \
    void p##_set_audio_sample_batch(retro_audio_sample_batch_t cb); \
    void p##_set_input_poll(retro_input_poll_t cb); \
    void p##_set_input_state(retro_input_state_t cb); \
    void p##_set_controller_port_device(unsigned port, unsigned device); \
    void p##_init(void); \
    void p##_deinit(void); \
    void p##_reset(void); \
    void p##_run(void); \
    void p##_get_system_av_info(struct retro_system_av_info* info); \
    bool p##_load_game(const struct retro_game_info* info); \
    void p##_unload_game(void); \
    size_t p##_serialize_size(void); \
    bool p##_serialize(void* data, size_t size); \
    bool p##_unserialize(const void* data, size_t size); \
    void* p##_get_memory_data(unsigned type); \
    size_t p##_get_memory_size(unsigned type);

extern "C" {
DECL_CORE_API(nes_retro)
DECL_CORE_API(snes_retro)
DECL_CORE_API(gba_retro)
DECL_CORE_API(md_retro)
DECL_CORE_API(vb_retro)
DECL_CORE_API(gw_retro)
DECL_CORE_API(pmini_retro)
DECL_CORE_API(sat_retro)
#if defined(__SWITCH__)
DECL_CORE_API(n64_retro)
#endif
#undef DECL_CORE_API
}

namespace {

// One table of libretro entry points per core; both the original names
// (Gambatte) and the renamed ones have identical signatures.
struct RetroApi {
    void (*set_environment)(retro_environment_t);
    void (*set_video_refresh)(retro_video_refresh_t);
    void (*set_audio_sample)(retro_audio_sample_t);
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*set_input_poll)(retro_input_poll_t);
    void (*set_input_state)(retro_input_state_t);
    void (*set_controller_port_device)(unsigned, unsigned);
    void (*init)(void);
    void (*deinit)(void);
    void (*reset)(void);
    void (*run)(void);
    void (*get_system_av_info)(struct retro_system_av_info*);
    bool (*load_game)(const struct retro_game_info*);
    void (*unload_game)(void);
    size_t (*serialize_size)(void);
    bool (*serialize)(void*, size_t);
    bool (*unserialize)(const void*, size_t);
    void* (*get_memory_data)(unsigned);
    size_t (*get_memory_size)(unsigned);
};

const RetroApi kCoreApis[CORE_COUNT] = {
    // CORE_GAMBATTE
    {retro_set_environment, retro_set_video_refresh, retro_set_audio_sample, retro_set_audio_sample_batch,
     retro_set_input_poll, retro_set_input_state, retro_set_controller_port_device, retro_init, retro_deinit,
     retro_reset, retro_run, retro_get_system_av_info, retro_load_game, retro_unload_game, retro_serialize_size,
     retro_serialize, retro_unserialize, retro_get_memory_data, retro_get_memory_size},
    // CORE_FCEUMM
    {nes_retro_set_environment, nes_retro_set_video_refresh, nes_retro_set_audio_sample,
     nes_retro_set_audio_sample_batch, nes_retro_set_input_poll, nes_retro_set_input_state,
     nes_retro_set_controller_port_device, nes_retro_init, nes_retro_deinit, nes_retro_reset, nes_retro_run,
     nes_retro_get_system_av_info, nes_retro_load_game, nes_retro_unload_game, nes_retro_serialize_size,
     nes_retro_serialize, nes_retro_unserialize, nes_retro_get_memory_data, nes_retro_get_memory_size},
    // CORE_SNES9X
    {snes_retro_set_environment, snes_retro_set_video_refresh, snes_retro_set_audio_sample,
     snes_retro_set_audio_sample_batch, snes_retro_set_input_poll, snes_retro_set_input_state,
     snes_retro_set_controller_port_device, snes_retro_init, snes_retro_deinit, snes_retro_reset, snes_retro_run,
     snes_retro_get_system_av_info, snes_retro_load_game, snes_retro_unload_game, snes_retro_serialize_size,
     snes_retro_serialize, snes_retro_unserialize, snes_retro_get_memory_data, snes_retro_get_memory_size},
    // CORE_MGBA
    {gba_retro_set_environment, gba_retro_set_video_refresh, gba_retro_set_audio_sample,
     gba_retro_set_audio_sample_batch, gba_retro_set_input_poll, gba_retro_set_input_state,
     gba_retro_set_controller_port_device, gba_retro_init, gba_retro_deinit, gba_retro_reset, gba_retro_run,
     gba_retro_get_system_av_info, gba_retro_load_game, gba_retro_unload_game, gba_retro_serialize_size,
     gba_retro_serialize, gba_retro_unserialize, gba_retro_get_memory_data, gba_retro_get_memory_size},
    // CORE_GENESIS (Genesis Plus GX)
    {md_retro_set_environment, md_retro_set_video_refresh, md_retro_set_audio_sample,
     md_retro_set_audio_sample_batch, md_retro_set_input_poll, md_retro_set_input_state,
     md_retro_set_controller_port_device, md_retro_init, md_retro_deinit, md_retro_reset, md_retro_run,
     md_retro_get_system_av_info, md_retro_load_game, md_retro_unload_game, md_retro_serialize_size,
     md_retro_serialize, md_retro_unserialize, md_retro_get_memory_data, md_retro_get_memory_size},
    // CORE_BEETLE_VB (Beetle VB)
    {vb_retro_set_environment, vb_retro_set_video_refresh, vb_retro_set_audio_sample,
     vb_retro_set_audio_sample_batch, vb_retro_set_input_poll, vb_retro_set_input_state,
     vb_retro_set_controller_port_device, vb_retro_init, vb_retro_deinit, vb_retro_reset, vb_retro_run,
     vb_retro_get_system_av_info, vb_retro_load_game, vb_retro_unload_game, vb_retro_serialize_size,
     vb_retro_serialize, vb_retro_unserialize, vb_retro_get_memory_data, vb_retro_get_memory_size},
#if defined(__SWITCH__)
    // CORE_N64 (Mupen64Plus-Next + GLideN64; entry points renamed to n64_retro_*)
    {n64_retro_set_environment, n64_retro_set_video_refresh, n64_retro_set_audio_sample,
     n64_retro_set_audio_sample_batch, n64_retro_set_input_poll, n64_retro_set_input_state,
     n64_retro_set_controller_port_device, n64_retro_init, n64_retro_deinit, n64_retro_reset, n64_retro_run,
     n64_retro_get_system_av_info, n64_retro_load_game, n64_retro_unload_game, n64_retro_serialize_size,
     n64_retro_serialize, n64_retro_unserialize, n64_retro_get_memory_data, n64_retro_get_memory_size},
#else
    // CORE_N64 is not compiled in the desktop host harness.
    {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
     nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr},
#endif
    // CORE_GW (gw-libretro: Game & Watch)
    {gw_retro_set_environment, gw_retro_set_video_refresh, gw_retro_set_audio_sample,
     gw_retro_set_audio_sample_batch, gw_retro_set_input_poll, gw_retro_set_input_state,
     gw_retro_set_controller_port_device, gw_retro_init, gw_retro_deinit, gw_retro_reset, gw_retro_run,
     gw_retro_get_system_av_info, gw_retro_load_game, gw_retro_unload_game, gw_retro_serialize_size,
     gw_retro_serialize, gw_retro_unserialize, gw_retro_get_memory_data, gw_retro_get_memory_size},
    // CORE_POKEMINI (PokeMini: Pokemon Mini)
    {pmini_retro_set_environment, pmini_retro_set_video_refresh, pmini_retro_set_audio_sample,
     pmini_retro_set_audio_sample_batch, pmini_retro_set_input_poll, pmini_retro_set_input_state,
     pmini_retro_set_controller_port_device, pmini_retro_init, pmini_retro_deinit, pmini_retro_reset,
     pmini_retro_run, pmini_retro_get_system_av_info, pmini_retro_load_game, pmini_retro_unload_game,
     pmini_retro_serialize_size, pmini_retro_serialize, pmini_retro_unserialize, pmini_retro_get_memory_data,
     pmini_retro_get_memory_size},
    // CORE_SATURN (Yabause: Sega Saturn)
    {sat_retro_set_environment, sat_retro_set_video_refresh, sat_retro_set_audio_sample,
     sat_retro_set_audio_sample_batch, sat_retro_set_input_poll, sat_retro_set_input_state,
     sat_retro_set_controller_port_device, sat_retro_init, sat_retro_deinit, sat_retro_reset, sat_retro_run,
     sat_retro_get_system_av_info, sat_retro_load_game, sat_retro_unload_game, sat_retro_serialize_size,
     sat_retro_serialize, sat_retro_unserialize, sat_retro_get_memory_data, sat_retro_get_memory_size},
};

const char* coreKindName(int kind) {
    switch (kind) {
        case CORE_FCEUMM: return "FCEUmm (NES)";
        case CORE_SNES9X: return "Snes9x (SNES)";
        case CORE_MGBA: return "mGBA (GBA)";
        case CORE_GENESIS: return "Genesis Plus GX (Mega Drive / Master System / Game Gear)";
        case CORE_BEETLE_VB: return "Beetle VB (Virtual Boy)";
        case CORE_N64: return "Mupen64Plus-Next (N64)";
        case CORE_GW: return "gw-libretro (Game & Watch)";
        case CORE_POKEMINI: return "PokeMini (Pokemon Mini)";
        case CORE_SATURN: return "Yabause (Sega Saturn)";
        default: return "Gambatte (GB/GBC)";
    }
}

const char* coreSystemTag(int kind) {
    switch (kind) {
        case CORE_FCEUMM: return "NES/Famicom";
        case CORE_SNES9X: return "SNES/Super Famicom";
        case CORE_MGBA: return "GBA";
        case CORE_GENESIS: return "Mega Drive/Genesis";
        case CORE_BEETLE_VB: return "Virtual Boy";
        case CORE_N64: return "Nintendo 64";
        case CORE_GW: return "Game & Watch";
        case CORE_POKEMINI: return "Pokemon Mini";
        case CORE_SATURN: return "Sega Saturn";
        default: return "GB/DMG";
    }
}

}  // namespace

CoreHost* CoreBridge::host = nullptr;

void CoreBridge::log(enum retro_log_level level, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    if (host) {
        host->lastLog_ = buf;
        if (strstr(buf, "connected to client") || strstr(buf, "connected to server")) host->linkConnected_ = true;
        else if (strstr(buf, "Stopping GameLink") || strstr(buf, "Error connecting") || strstr(buf, "Error reading") ||
                 strstr(buf, "Error writing") || strstr(buf, "Error on accept") || strstr(buf, "Error opening socket"))
            host->linkConnected_ = false;
    }
    const char* tag = "INFO";
    if (level == RETRO_LOG_WARN) tag = "WARN";
    else if (level == RETRO_LOG_ERROR) tag = "ERROR";
    else if (level == RETRO_LOG_DEBUG) tag = "DEBUG";
    fsx::log_msg("core[%s] %s", tag, buf);
}

bool CoreBridge::env(unsigned cmd, void* data) {
    CoreHost* h = host;
    if (!h) return false;
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            if (data) *static_cast<bool*>(data) = true;
            return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            if (!data) return false;
            enum retro_pixel_format f = *static_cast<enum retro_pixel_format*>(data);
            // Software-rendered cores output RGB565; the N64 core uses GLES3
            // hardware rendering and may still query XRGB8888 during init.
            bool ok = f == RETRO_PIXEL_FORMAT_RGB565 ||
                      (h->coreKind_ == CORE_N64 && f == RETRO_PIXEL_FORMAT_XRGB8888);
            fsx::log_msg("core env: SET_PIXEL_FORMAT %d -> %s", (int)f, ok ? "aceptado" : "rechazado");
            return ok;
        }
        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            if (!data || h->coreKind_ != CORE_N64) return false;
            auto* cb = static_cast<retro_hw_render_callback*>(data);
            if (cb->context_type != RETRO_HW_CONTEXT_OPENGLES3 &&
                !(cb->context_type == RETRO_HW_CONTEXT_OPENGLES_VERSION && cb->version_major == 3 &&
                  cb->version_minor <= 9)) {
                fsx::log_msg("core env: SET_HW_RENDER contexto no soportado (%d %u.%u)", (int)cb->context_type,
                             (unsigned)cb->version_major, (unsigned)cb->version_minor);
                return false;
            }
            cb->get_current_framebuffer = +[](void) -> uintptr_t { return N64Gl::instance().framebuffer(); };
            cb->get_proc_address = +[](const char* name) -> retro_proc_address_t {
                return reinterpret_cast<retro_proc_address_t>(N64Gl::instance().procAddress(name));
            };
            h->hwRender_ = *cb;
            h->hwRenderSet_ = true;
            fsx::log_msg("core env: SET_HW_RENDER GLES%u.%u aceptado (bottom_left=%d, depth=%d, stencil=%d)",
                         (unsigned)cb->version_major, (unsigned)cb->version_minor, cb->bottom_left_origin ? 1 : 0,
                         cb->depth ? 1 : 0, cb->stencil ? 1 : 0);
            return true;
        }
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = h->systemDir_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (!data) return false;
            *static_cast<const char**>(data) = h->saveDir_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            if (!data) return false;
            struct retro_variable* v = static_cast<struct retro_variable*>(data);
            if (!v->key) return false;
            auto it = h->vars_.find(v->key);
            if (it == h->vars_.end()) {
                v->value = nullptr;
                return false;
            }
            v->value = it->second.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
            if (!data) return false;
            *static_cast<bool*>(data) = h->varsDirty_;
            h->varsDirty_ = false;
            return true;
        }

        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
            if (!data) return false;
            struct retro_log_callback* cb = static_cast<struct retro_log_callback*>(data);
            cb->log = &CoreBridge::log;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_LANGUAGE:
            if (!data) return false;
            *static_cast<unsigned*>(data) = RETRO_LANGUAGE_SPANISH;
            return true;
        case 0x10051: // RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE (experimental 81)
            if (!data) return false;
            *static_cast<unsigned*>(data) = 48000;
            return true;
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
            // Cores usually pass NULL here: the return value says whether the
            // frontend supports JOYPAD_MASK. CoreBridge::inputState answers
            // both per-button and mask queries (needed by Mupen64Plus-Next).
            if (data) *static_cast<bool*>(data) = true;
            return true;
        case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION:
            if (!data) return false;
            *static_cast<unsigned*>(data) = 1;
            return true;
        case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
            if (data) {
                struct retro_message_ext* m = static_cast<struct retro_message_ext*>(data);
                if (m->msg) fsx::log_msg("core msg: %s", m->msg);
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_MESSAGE: {
            if (data) {
                struct retro_message* m = static_cast<struct retro_message*>(data);
                if (m->msg) fsx::log_msg("core msg: %s", m->msg);
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            if (!data) return false;
            struct retro_system_av_info* av = static_cast<struct retro_system_av_info*>(data);
            if (av->timing.fps > 0.0) h->fps_ = av->timing.fps;
            if (av->timing.sample_rate > 0.0) h->sampleRate_ = av->timing.sample_rate;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_GEOMETRY:
            // Some cores pass only a retro_game_geometry here: do not read it as
            // a retro_system_av_info. Frame sizes come from the video callback.
            return true;
        case RETRO_ENVIRONMENT_GET_OVERSCAN:
            if (data) *static_cast<bool*>(data) = false;
            return true;
        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
            if (data) *static_cast<unsigned*>(data) = 0;
            return true;
        case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
            if (data) *static_cast<int*>(data) = 1;
            return true;
        case RETRO_ENVIRONMENT_SET_VARIABLES: {
            // Legacy format: "Title; default|other|..." — keep the default value
            // for every option the app has not set explicitly.
            const retro_variable* vars = static_cast<const retro_variable*>(data);
            if (vars) {
                for (int i = 0; vars[i].key; ++i) {
                    if (h->vars_.find(vars[i].key) != h->vars_.end() || !vars[i].value) continue;
                    const char* semi = strchr(vars[i].value, ';');
                    if (!semi) continue;
                    const char* p = semi + 1;
                    while (*p == ' ') ++p;
                    const char* bar = strchr(p, '|');
                    h->vars_[vars[i].key] = bar ? std::string(p, bar - p) : std::string(p);
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: {
            const retro_core_option_definition* defs = static_cast<const retro_core_option_definition*>(data);
            if (defs) {
                for (int i = 0; defs[i].key; ++i) {
                    if (defs[i].default_value && h->vars_.find(defs[i].key) == h->vars_.end())
                        h->vars_[defs[i].key] = defs[i].default_value;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: {
            const retro_core_options_intl* intl = static_cast<const retro_core_options_intl*>(data);
            const retro_core_option_definition* defs = intl ? intl->us : nullptr;
            if (defs) {
                for (int i = 0; defs[i].key; ++i) {
                    if (defs[i].default_value && h->vars_.find(defs[i].key) == h->vars_.end())
                        h->vars_[defs[i].key] = defs[i].default_value;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: {
            const retro_core_options_v2* opts = static_cast<const retro_core_options_v2*>(data);
            if (opts && opts->definitions) {
                for (int i = 0; opts->definitions[i].key; ++i) {
                    if (opts->definitions[i].default_value &&
                        h->vars_.find(opts->definitions[i].key) == h->vars_.end())
                        h->vars_[opts->definitions[i].key] = opts->definitions[i].default_value;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: {
            const retro_core_options_v2_intl* intl = static_cast<const retro_core_options_v2_intl*>(data);
            const retro_core_options_v2* opts = intl ? intl->us : nullptr;
            if (opts && opts->definitions) {
                for (int i = 0; opts->definitions[i].key; ++i) {
                    if (opts->definitions[i].default_value &&
                        h->vars_.find(opts->definitions[i].key) == h->vars_.end())
                        h->vars_[opts->definitions[i].key] = opts->definitions[i].default_value;
                }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: {
            // Keep our own copy of the descriptor array: the core may hand us
            // a stack buffer, while the pointers inside still refer to its
            // memory. RetroAchievements maps achievement addresses through it.
            const auto* mmap = static_cast<const retro_memory_map*>(data);
            h->memoryDescriptors_.clear();
            h->memoryMapValid_ = false;
            if (mmap && mmap->descriptors && mmap->num_descriptors > 0) {
                h->memoryDescriptors_.assign(mmap->descriptors, mmap->descriptors + mmap->num_descriptors);
                h->memoryMap_.descriptors = h->memoryDescriptors_.data();
                h->memoryMap_.num_descriptors = static_cast<unsigned>(h->memoryDescriptors_.size());
                h->memoryMapValid_ = true;
                fsx::log_msg("core env: SET_MEMORY_MAPS %u descriptores", h->memoryMap_.num_descriptors);
            }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
        case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
            return true;
        default: {
            // Log unknown/unsupported environment calls once per command.
            static unsigned seen[16] = {0};
            unsigned slot = cmd & 15u;
            unsigned bit = 1u << ((cmd >> 4) & 7u);
            if ((seen[slot] & bit) == 0) {
                seen[slot] |= bit;
                fsx::log_msg("core env: comando no soportado 0x%x (devuelve false)", cmd);
            }
            return false;
        }
    }
}

void CoreBridge::video(const void* data, unsigned width, unsigned height, size_t pitch) {
    CoreHost* h = host;
    if (!h) return;
    if (h->coreKind_ == CORE_N64) {
        // Hardware-rendered core (GLES3): frames live in the N64Gl FBO and are
        // read back in CoreHost::runFrame(). NULL = duplicate previous frame.
        if (data == RETRO_HW_FRAME_BUFFER_VALID && width > 0 && height > 0 && width <= 1024 && height <= 1024) {
            h->frameW_ = static_cast<int>(width);
            h->frameH_ = static_cast<int>(height);
            h->framePitch_ = static_cast<int>(width) * 4;
            h->hwFramePending_ = true;
        }
        return;
    }
    if (!data) return; // duplicated frame: keep the previous converted picture
    if (width == 0 || height == 0 || width > 1024 || height > 1024) return;
    static bool loggedFirstFrame = false;
    if (!loggedFirstFrame) {
        loggedFirstFrame = true;
        fsx::log_msg("core video: primer fotograma %ux%u pitch=%u bytes, datos=%p", width, height, (unsigned)pitch,
                     data);
    }
    // The core outputs RGB565 (one uint16_t per pixel, see VIDEO_RGB565 in
    // its Makefile). Convert it to ARGB8888 for SDL and for save thumbnails.
    const uint16_t* src = static_cast<const uint16_t*>(data);
    const size_t srcPitch = pitch / sizeof(uint16_t);
    h->converted_.resize(static_cast<size_t>(width) * height);
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            uint16_t c = src[y * srcPitch + x];
            uint32_t r5 = (c >> 11) & 0x1F;
            uint32_t g6 = (c >> 5) & 0x3F;
            uint32_t b5 = c & 0x1F;
            uint32_t r8 = (r5 << 3) | (r5 >> 2);
            uint32_t g8 = (g6 << 2) | (g6 >> 4);
            uint32_t b8 = (b5 << 3) | (b5 >> 2);
            h->converted_[y * width + x] = (r8 << 16) | (g8 << 8) | b8;
        }
    }
    h->frameW_ = static_cast<int>(width);
    h->frameH_ = static_cast<int>(height);
    h->framePitch_ = static_cast<int>(width * sizeof(uint32_t));
}

void CoreBridge::audioSample(int16_t left, int16_t right) {
    int16_t frame[2] = {left, right};
    CoreHost* h = host;
    if (h && h->audioSink_) h->audioSink_(frame, 1, h->audioUser_);
}

size_t CoreBridge::audioBatch(const int16_t* data, size_t frames) {
    CoreHost* h = host;
    if (h && h->audioSink_ && data) h->audioSink_(data, frames, h->audioUser_);
    return frames;
}

void CoreBridge::inputPoll() {}

int16_t CoreBridge::inputState(unsigned port, unsigned device, unsigned index, unsigned id) {
    CoreHost* h = host;
    if (!h || port >= CoreHost::kMaxPorts) return 0;
    if (device == RETRO_DEVICE_ANALOG) {
        if (index < 2 && id < 2) return h->axes_[port][index * 2 + id];
        return 0;
    }
    if (device != RETRO_DEVICE_JOYPAD) return 0;
    uint32_t mask = h->buttons_[port];
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<int16_t>(mask & 0xFFFF);
    if (id > 31) return 0;
    return (mask >> id) & 1;
}

CoreHost::CoreHost() {}
CoreHost::~CoreHost() { unload(); }

void CoreHost::setButton(int port, unsigned id, bool down) {
    if (port < 0 || port >= kMaxPorts || id >= 32) return;
    if (down) buttons_[port] |= (1u << id);
    else buttons_[port] &= ~(1u << id);
}

void CoreHost::setAxis(int port, unsigned index, unsigned id, int value) {
    if (port < 0 || port >= kMaxPorts || index >= 2 || id >= 2) return;
    if (value < -32768) value = -32768;
    if (value > 32767) value = 32767;
    axes_[port][index * 2 + id] = static_cast<int16_t>(value);
}

void CoreHost::setVariable(const std::string& key, const std::string& value) {
    vars_[key] = value;
    varsDirty_ = true;
}

void CoreHost::clearVariables() {
    vars_.clear();
    varsDirty_ = false;
}

bool CoreHost::load(const std::vector<uint8_t>& rom, const std::string& romPath, int coreKind,
                    std::string& error) {
    if (loaded_) unload();
    if (coreKind < CORE_GAMBATTE || coreKind >= CORE_COUNT) coreKind = CORE_GAMBATTE;
    if (coreKind == CORE_N64 && !kN64CoreBuilt) {
        error = "El nucleo de Nintendo 64 no esta incluido en esta compilacion";
        fsx::log_msg("core: N64 no compilado en el arnes de escritorio");
        return false;
    }
    coreKind_ = coreKind;
    const bool n64 = coreKind_ == CORE_N64;
    const RetroApi& api = kCoreApis[coreKind_];
    CoreBridge::host = this;
    clearButtons();
    converted_.clear();
    hwRender_ = retro_hw_render_callback{};
    hwRenderSet_ = false;
    hwFramePending_ = false;
    memoryDescriptors_.clear();
    memoryMap_ = retro_memory_map{};
    memoryMapValid_ = false;
    n64GlAcquired_ = false;
    readbackWarned_ = false;
    if (n64) {
        fps_ = 60.0;
        sampleRate_ = 44100.0;
        frameW_ = 640;
        frameH_ = 480;
    }
    framePitch_ = frameW_ * 4;
    varsDirty_ = false;
    linkConnected_ = false;
    lastLog_.clear();

#if defined(__SWITCH__)
    if (n64) {
        if (!N64Gl::instance().acquire(640, 480)) {
            error = "No se pudo crear el contexto GLES3 para Nintendo 64";
            fsx::log_msg("core: N64Gl::acquire FALLO");
            CoreBridge::host = nullptr;
            return false;
        }
        n64GlAcquired_ = true;
        N64Gl::instance().makeCurrent();
        // Reserve the kaiHEN JIT arena before retro_init and choose the CPU
        // core accordingly (same logic as NS2xN64-Enhanced).
        const int jitOk = ns64_prepare_jit();
        vars_["mupen64plus-cpucore"] = jitOk ? "dynamic_recompiler" : "cached_interpreter";
        varsDirty_ = true;
        fsx::log_msg("core: N64 JIT %s", jitOk ? "disponible (dynamic_recompiler)" : "no disponible (cached_interpreter)");
    }
#endif

    fsx::log_msg("core: paso 1 - registrando callbacks (%s)", coreKindName(coreKind_));
    api.set_environment(&CoreBridge::env);
    api.set_video_refresh(&CoreBridge::video);
    api.set_audio_sample(&CoreBridge::audioSample);
    api.set_audio_sample_batch(&CoreBridge::audioBatch);
    api.set_input_poll(&CoreBridge::inputPoll);
    api.set_input_state(&CoreBridge::inputState);

    fsx::log_msg("core: paso 2 - retro_init()");
    api.init();
    fsx::log_msg("core: paso 3 - retro_init() hecho");

    struct retro_game_info info;
    memset(&info, 0, sizeof(info));
    info.path = romPath.c_str();
    info.data = rom.data();
    info.size = rom.size();
    info.meta = nullptr;

    if (n64) {
        // Mupen64Plus-Next expects the controller ports to be configured
        // between retro_init() and retro_load_game().
        for (unsigned p = 0; p < 4; ++p) api.set_controller_port_device(p, RETRO_DEVICE_JOYPAD);
    }
    fsx::log_msg("core: paso 4 - retro_load_game() (%u bytes, datos=%p)", (unsigned)rom.size(),
                 (const void*)rom.data());
    if (!api.load_game(&info)) {
        error = std::string("El nucleo ") + coreKindName(coreKind_) + " no pudo cargar la ROM";
        fsx::log_msg("core: retro_load_game FALLO (%s)", lastLog_.c_str());
        api.deinit();
#if defined(__SWITCH__)
        if (n64) {
            if (n64GlAcquired_) {
                N64Gl::instance().release();
                n64GlAcquired_ = false;
            }
            ns64_release_jit();
        }
#endif
        CoreBridge::host = nullptr;
        return false;
    }
    fsx::log_msg("core: paso 5 - retro_load_game() hecho");

#if defined(__SWITCH__)
    if (n64) {
        if (!hwRenderSet_) {
            error = "El nucleo de Nintendo 64 no solicito render GLES3";
            fsx::log_msg("core: N64 sin SET_HW_RENDER");
            api.unload_game();
            api.deinit();
            N64Gl::instance().release();
            n64GlAcquired_ = false;
            ns64_release_jit();
            CoreBridge::host = nullptr;
            return false;
        }
        // The core creates its GL resources in context_reset with the FBO bound.
        N64Gl::instance().bindFramebuffer();
        if (hwRender_.context_reset) hwRender_.context_reset();
    }
#endif

    struct retro_system_av_info av;
    memset(&av, 0, sizeof(av));
    api.get_system_av_info(&av);
    // Controller layout per console: four-player adapters are enabled
    // automatically when three or four pads are connected.
    const unsigned kSubJoypad = RETRO_DEVICE_JOYPAD | (1u << 8);
    const unsigned kSnesMultitap = RETRO_DEVICE_JOYPAD | (1u << 8);
    const unsigned kMdTeamplayer6B = RETRO_DEVICE_JOYPAD | (6u << 8);
    const unsigned kMsMasterTap = RETRO_DEVICE_JOYPAD | (7u << 8);
    const bool fourPads = playerCount_ >= 3;
    if (coreKind_ == CORE_FCEUMM) {
        // Four Score (standard NES) or Famicom 4-player adapter.
        api.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
        api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
        api.set_controller_port_device(2, kSubJoypad);
        api.set_controller_port_device(3, kSubJoypad);
        fsx::log_msg("core: NES con soporte de 4 jugadores (Four Score)");
    } else if (coreKind_ == CORE_SNES9X) {
        // Multitap on the first SNES port: libretro ports 0..3 are its four
        // slots and libretro port 4 is the console's second controller port.
        api.set_controller_port_device(0, kSnesMultitap);
        api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
        fsx::log_msg("core: SNES con Multitap (4 jugadores)");
    } else if (coreKind_ == CORE_GENESIS) {
        if (consoleId_ == CON_SMS && fourPads) {
            api.set_controller_port_device(0, kMsMasterTap);
            api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
            fsx::log_msg("core: Master System con Master Tap (4 jugadores)");
        } else if (consoleId_ != CON_SMS && consoleId_ != CON_GG && fourPads) {
            api.set_controller_port_device(0, kMdTeamplayer6B);
            api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
            fsx::log_msg("core: Mega Drive con Teamplayer (4 jugadores)");
        } else {
            api.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
            api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
        }
    } else if (n64) {
        for (unsigned p = 0; p < 4; ++p) api.set_controller_port_device(p, RETRO_DEVICE_JOYPAD);
    } else {
        api.set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
        api.set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
    }
    if (av.timing.fps > 0.0) fps_ = av.timing.fps;
    if (av.timing.sample_rate > 0.0) sampleRate_ = av.timing.sample_rate;
    if (av.geometry.base_width > 0) frameW_ = static_cast<int>(av.geometry.base_width);
    if (av.geometry.base_height > 0) frameH_ = static_cast<int>(av.geometry.base_height);
    if (n64) {
        if (!(fps_ >= 40.0 && fps_ <= 70.0)) fps_ = 60.0;
        if (!(sampleRate_ >= 8000.0 && sampleRate_ <= 192000.0)) sampleRate_ = 44100.0;
    }
    framePitch_ = frameW_ * 4;
#if defined(__SWITCH__)
    if (n64) N64Gl::instance().restore();
#endif

    cgbGame_ = coreKind_ == CORE_GAMBATTE && rom.size() > 0x143 && (rom[0x143] & 0x80) != 0;
    loaded_ = true;
    const char* sysTag = coreSystemTag(coreKind_);
    if (coreKind_ == CORE_GAMBATTE && cgbGame_) sysTag = "GBC";
    fsx::log_msg("core: paso 6 - cargado %s (%u bytes, %s, %.3f fps, %.1f Hz, %dx%d)", romPath.c_str(),
                 (unsigned)rom.size(), sysTag, fps_, sampleRate_, frameW_, frameH_);
    return true;
}

void CoreHost::unload() {
    const bool n64 = coreKind_ == CORE_N64;
#if defined(__SWITCH__)
    if (n64 && n64GlAcquired_) N64Gl::instance().makeCurrent();
#endif
    if (loaded_) {
        kCoreApis[coreKind_].unload_game();
        loaded_ = false;
    }
    if (CoreBridge::host == this) {
        kCoreApis[coreKind_].deinit();
#if defined(__SWITCH__)
        if (n64 && n64GlAcquired_) {
            if (hwRender_.context_destroy) hwRender_.context_destroy();
            ns64_release_jit();
            N64Gl::instance().release(); // destroys our context and restores SDL's
            n64GlAcquired_ = false;
        }
#endif
        CoreBridge::host = nullptr;
    }
    converted_.clear();
    clearButtons();
    hwFramePending_ = false;
    hwRenderSet_ = false;
    hwRender_ = retro_hw_render_callback{};
    linkConnected_ = false;
}

void CoreHost::reset() {
    if (!loaded_) return;
#if defined(__SWITCH__)
    if (coreKind_ == CORE_N64) {
        N64Gl::instance().makeCurrent();
        N64Gl::instance().bindFramebuffer();
        kCoreApis[CORE_N64].reset();
        N64Gl::instance().restore();
        return;
    }
#endif
    kCoreApis[coreKind_].reset();
}

void CoreHost::runFrame() {
    if (!loaded_) return;
#if defined(__SWITCH__)
    if (coreKind_ == CORE_N64) {
        N64Gl& gl = N64Gl::instance();
        gl.makeCurrent();
        gl.bindFramebuffer();
        hwFramePending_ = false;
        kCoreApis[CORE_N64].run();
        if (hwFramePending_) {
            const int w = frameW_, h = frameH_;
            int ow = 0, oh = 0;
            if (gl.readPixels(w, h, hwRender_.bottom_left_origin != 0, converted_, ow, oh)) {
                frameW_ = ow;
                frameH_ = oh;
                framePitch_ = ow * 4;
                hwFramePending_ = false;
            } else if (!readbackWarned_) {
                readbackWarned_ = true;
                fsx::log_msg("core: N64 glReadPixels fallo (w=%d h=%d)", w, h);
            }
        }
        gl.restore();
        return;
    }
#endif
    kCoreApis[coreKind_].run();
}

size_t CoreHost::stateSize() {
    if (!loaded_) return 0;
#if defined(__SWITCH__)
    if (coreKind_ == CORE_N64) {
        N64Gl::instance().makeCurrent();
        N64Gl::instance().bindFramebuffer();
        size_t sz = kCoreApis[CORE_N64].serialize_size();
        N64Gl::instance().restore();
        return sz;
    }
#endif
    return kCoreApis[coreKind_].serialize_size();
}

bool CoreHost::serialize(std::vector<uint8_t>& out) {
    if (!loaded_) return false;
#if defined(__SWITCH__)
    if (coreKind_ == CORE_N64) {
        N64Gl::instance().makeCurrent();
        N64Gl::instance().bindFramebuffer();
        size_t sz = kCoreApis[CORE_N64].serialize_size();
        if (sz == 0) {
            N64Gl::instance().restore();
            return false;
        }
        out.resize(sz);
        bool ok = kCoreApis[CORE_N64].serialize(out.data(), sz);
        N64Gl::instance().restore();
        if (!ok) {
            out.clear();
            return false;
        }
        return true;
    }
#endif
    size_t sz = kCoreApis[coreKind_].serialize_size();
    if (sz == 0) return false;
    out.resize(sz);
    if (!kCoreApis[coreKind_].serialize(out.data(), sz)) {
        out.clear();
        return false;
    }
    return true;
}

bool CoreHost::unserialize(const uint8_t* data, size_t size) {
    if (!loaded_ || !data || size == 0) return false;
#if defined(__SWITCH__)
    if (coreKind_ == CORE_N64) {
        N64Gl::instance().makeCurrent();
        N64Gl::instance().bindFramebuffer();
        bool ok = kCoreApis[CORE_N64].unserialize(data, size);
        N64Gl::instance().restore();
        return ok;
    }
#endif
    return kCoreApis[coreKind_].unserialize(data, size);
}

uint8_t* CoreHost::saveRam(size_t& size) {
    size = 0;
    if (!loaded_) return nullptr;
    const RetroApi& api = kCoreApis[coreKind_];
    void* p = api.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size = api.get_memory_size(RETRO_MEMORY_SAVE_RAM);
    return static_cast<uint8_t*>(p);
}

uint8_t* CoreHost::rtc(size_t& size) {
    size = 0;
    if (!loaded_) return nullptr;
    const RetroApi& api = kCoreApis[coreKind_];
    void* p = api.get_memory_data(RETRO_MEMORY_RTC);
    size = api.get_memory_size(RETRO_MEMORY_RTC);
    return p ? static_cast<uint8_t*>(p) : nullptr;
}

void* CoreHost::getMemoryData(unsigned id) const {
    if (!loaded_) return nullptr;
    const RetroApi& api = kCoreApis[coreKind_];
    if (!api.get_memory_data) return nullptr;
    return api.get_memory_data(id);
}

size_t CoreHost::getMemorySize(unsigned id) const {
    if (!loaded_) return 0;
    const RetroApi& api = kCoreApis[coreKind_];
    if (!api.get_memory_size) return 0;
    return api.get_memory_size(id);
}
