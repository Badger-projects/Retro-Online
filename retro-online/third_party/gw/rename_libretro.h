/* Renames the Game & Watch libretro (gw-libretro) entry points (gw_retro_*) and
 * its few global callbacks so the core can be linked alongside Gambatte,
 * FCEUmm, Snes9x, mGBA, Genesis Plus GX and Beetle VB in a single binary. */
#ifndef GW_RENAME_LIBRETRO_H
#define GW_RENAME_LIBRETRO_H

#define retro_api_version gw_retro_api_version
#define retro_set_environment gw_retro_set_environment
#define retro_set_video_refresh gw_retro_set_video_refresh
#define retro_set_audio_sample gw_retro_set_audio_sample
#define retro_set_audio_sample_batch gw_retro_set_audio_sample_batch
#define retro_set_input_poll gw_retro_set_input_poll
#define retro_set_input_state gw_retro_set_input_state
#define retro_set_controller_port_device gw_retro_set_controller_port_device
#define retro_init gw_retro_init
#define retro_deinit gw_retro_deinit
#define retro_reset gw_retro_reset
#define retro_run gw_retro_run
#define retro_get_system_info gw_retro_get_system_info
#define retro_get_system_av_info gw_retro_get_system_av_info
#define retro_load_game gw_retro_load_game
#define retro_load_game_special gw_retro_load_game_special
#define retro_unload_game gw_retro_unload_game
#define retro_serialize_size gw_retro_serialize_size
#define retro_serialize gw_retro_serialize
#define retro_unserialize gw_retro_unserialize
#define retro_cheat_reset gw_retro_cheat_reset
#define retro_cheat_set gw_retro_cheat_set
#define retro_get_memory_data gw_retro_get_memory_data
#define retro_get_memory_size gw_retro_get_memory_size
#define retro_get_region gw_retro_get_region

/* Non-static callbacks defined by src/libretro.c (same names as other cores). */
#define log_cb gw_log_cb
#define env_cb gw_env_cb

/* Bundled bzip2 decoder: prefix its public symbols so they never collide with
 * the system libbz2 that SDL_image/libpng may pull in. */
#define BZ2_blockSort gw_BZ2_blockSort
#define BZ2_bsInitWrite gw_BZ2_bsInitWrite
#define BZ2_bzBuffToBuffCompress gw_BZ2_bzBuffToBuffCompress
#define BZ2_bzBuffToBuffDecompress gw_BZ2_bzBuffToBuffDecompress
#define BZ2_bzCompress gw_BZ2_bzCompress
#define BZ2_bzCompressEnd gw_BZ2_bzCompressEnd
#define BZ2_bzCompressInit gw_BZ2_bzCompressInit
#define BZ2_bzDecompress gw_BZ2_bzDecompress
#define BZ2_bzDecompressEnd gw_BZ2_bzDecompressEnd
#define BZ2_bzDecompressInit gw_BZ2_bzDecompressInit
#define BZ2_bzlibVersion gw_BZ2_bzlibVersion
#define BZ2_compressBlock gw_BZ2_compressBlock
#define BZ2_crc32Table gw_BZ2_crc32Table
#define BZ2_decompress gw_BZ2_decompress
#define BZ2_hbAssignCodes gw_BZ2_hbAssignCodes
#define BZ2_hbCreateDecodeTables gw_BZ2_hbCreateDecodeTables
#define BZ2_hbMakeCodeLengths gw_BZ2_hbMakeCodeLengths
#define BZ2_indexIntoF gw_BZ2_indexIntoF
#define BZ2_rNums gw_BZ2_rNums
#define bz_internal_error gw_bz_internal_error
#define bzalloc gw_bzalloc
#define bzfree gw_bzfree

#endif
