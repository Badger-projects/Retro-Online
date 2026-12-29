/* Renames the Beetle VB libretro entry points (vb_retro_*) and option table
 * (vb_option_defs_us) so the core can be linked alongside Gambatte, FCEUmm,
 * Snes9x, mGBA and Genesis Plus GX in a single binary. */
#ifndef BEETLE_VB_RENAME_LIBRETRO_H
#define BEETLE_VB_RENAME_LIBRETRO_H

#define retro_api_version vb_retro_api_version
#define retro_set_environment vb_retro_set_environment
#define retro_set_video_refresh vb_retro_set_video_refresh
#define retro_set_audio_sample vb_retro_set_audio_sample
#define retro_set_audio_sample_batch vb_retro_set_audio_sample_batch
#define retro_set_input_poll vb_retro_set_input_poll
#define retro_set_input_state vb_retro_set_input_state
#define retro_set_controller_port_device vb_retro_set_controller_port_device
#define retro_init vb_retro_init
#define retro_deinit vb_retro_deinit
#define retro_reset vb_retro_reset
#define retro_run vb_retro_run
#define retro_get_system_info vb_retro_get_system_info
#define retro_get_system_av_info vb_retro_get_system_av_info
#define retro_load_game vb_retro_load_game
#define retro_load_game_special vb_retro_load_game_special
#define retro_unload_game vb_retro_unload_game
#define retro_serialize_size vb_retro_serialize_size
#define retro_serialize vb_retro_serialize
#define retro_unserialize vb_retro_unserialize
#define retro_cheat_reset vb_retro_cheat_reset
#define retro_cheat_set vb_retro_cheat_set
#define retro_get_memory_data vb_retro_get_memory_data
#define retro_get_memory_size vb_retro_get_memory_size
#define retro_get_region vb_retro_get_region
#define log_cb vb_log_cb
#define option_defs_us vb_option_defs_us

#endif

