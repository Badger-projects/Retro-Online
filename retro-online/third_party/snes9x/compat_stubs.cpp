// Small glue so Snes9x's libretro core can be linked without pulling in the
// newer libretro-common VFS/zip helpers:
// - vfs_hybrid_init() is only an optimization for frontends exposing
//   RETRO_ENVIRONMENT_GET_VFS_INTERFACE (ours does not); plain stdio through
//   libgambatte_core.a's libretro-common is used instead.
// - rinflate_* is only used when loading zipped ROMs; the app only opens
//   loose .sfc/.smc files, so the stubs are never reached.
#include <cstddef>
#include <cstdint>

#include <libretro.h>

extern "C" {
void vfs_hybrid_init(retro_environment_t env_cb, retro_log_printf_t log) {
    (void)env_cb;
    (void)log;
}

void* rinflate_new(int window_bits) {
    (void)window_bits;
    return nullptr;
}
void rinflate_free(void* stream) { (void)stream; }
void rinflate_reset(void* stream, int window_bits) {
    (void)stream;
    (void)window_bits;
}
void rinflate_set_in(void* stream, const uint8_t* in, size_t in_size) {
    (void)stream;
    (void)in;
    (void)in_size;
}
void rinflate_set_out(void* stream, uint8_t* out, size_t out_size) {
    (void)stream;
    (void)out;
    (void)out_size;
}
void rinflate_extend_out(void* stream, size_t out_size) {
    (void)stream;
    (void)out_size;
}
void rinflate_set_dictionary(void* stream, const uint8_t* dict, size_t len) {
    (void)stream;
    (void)dict;
    (void)len;
}
void rinflate_set_stop_at_block(void* stream, int stop) {
    (void)stream;
    (void)stop;
}
uint64_t rinflate_tell_bits(const void* stream) {
    (void)stream;
    return 0;
}
void rinflate_set_start_bit(void* stream, int bits) {
    (void)stream;
    (void)bits;
}
int rinflate_process(void* stream, size_t* read, size_t* wrote) {
    (void)stream;
    if (read) *read = 0;
    if (wrote) *wrote = 0;
    return -1;
}
}

#if defined(__SWITCH__)
#include <strings.h>
extern "C" int stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
extern "C" int strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }
#endif
