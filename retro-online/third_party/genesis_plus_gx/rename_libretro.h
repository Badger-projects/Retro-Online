/* Renames the Genesis Plus GX libretro entry points (md_retro_*) and option
 * tables (md_option_*) so the core can be linked alongside Gambatte, FCEUmm,
 * Snes9x, mGBA and Beetle VB in a single binary. */
#ifndef GENESIS_RENAME_LIBRETRO_H
#define GENESIS_RENAME_LIBRETRO_H

#define retro_api_version md_retro_api_version
#define retro_set_environment md_retro_set_environment
#define retro_set_video_refresh md_retro_set_video_refresh
#define retro_set_audio_sample md_retro_set_audio_sample
#define retro_set_audio_sample_batch md_retro_set_audio_sample_batch
#define retro_set_input_poll md_retro_set_input_poll
#define retro_set_input_state md_retro_set_input_state
#define retro_set_controller_port_device md_retro_set_controller_port_device
#define retro_init md_retro_init
#define retro_deinit md_retro_deinit
#define retro_reset md_retro_reset
#define retro_run md_retro_run
#define retro_get_system_info md_retro_get_system_info
#define retro_get_system_av_info md_retro_get_system_av_info
#define retro_load_game md_retro_load_game
#define retro_load_game_special md_retro_load_game_special
#define retro_unload_game md_retro_unload_game
#define retro_serialize_size md_retro_serialize_size
#define retro_serialize md_retro_serialize
#define retro_unserialize md_retro_unserialize
#define retro_cheat_reset md_retro_cheat_reset
#define retro_cheat_set md_retro_cheat_set
#define retro_get_memory_data md_retro_get_memory_data
#define retro_get_memory_size md_retro_get_memory_size
#define retro_get_region md_retro_get_region
#define log_cb md_log_cb
#define option_cats_us md_option_cats_us
#define option_defs_us md_option_defs_us
#define options_us md_options_us

#endif

