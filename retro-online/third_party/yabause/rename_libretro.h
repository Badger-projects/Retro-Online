/* Renames the Yabause (Sega Saturn) libretro entry points (sat_retro_*) and
 * the globals that would clash with the other cores linked in the same
 * binary (libretro-common helpers, option tables, log callback). */
#ifndef YABAUSE_RENAME_LIBRETRO_H
#define YABAUSE_RENAME_LIBRETRO_H

#define retro_api_version sat_retro_api_version
#define retro_set_environment sat_retro_set_environment
#define retro_set_video_refresh sat_retro_set_video_refresh
#define retro_set_audio_sample sat_retro_set_audio_sample
#define retro_set_audio_sample_batch sat_retro_set_audio_sample_batch
#define retro_set_input_poll sat_retro_set_input_poll
#define retro_set_input_state sat_retro_set_input_state
#define retro_set_controller_port_device sat_retro_set_controller_port_device
#define retro_init sat_retro_init
#define retro_deinit sat_retro_deinit
#define retro_reset sat_retro_reset
#define retro_run sat_retro_run
#define retro_get_system_info sat_retro_get_system_info
#define retro_get_system_av_info sat_retro_get_system_av_info
#define retro_load_game sat_retro_load_game
#define retro_load_game_special sat_retro_load_game_special
#define retro_unload_game sat_retro_unload_game
#define retro_serialize_size sat_retro_serialize_size
#define retro_serialize sat_retro_serialize
#define retro_unserialize sat_retro_unserialize
#define retro_cheat_reset sat_retro_cheat_reset
#define retro_cheat_set sat_retro_cheat_set
#define retro_get_memory_data sat_retro_get_memory_data
#define retro_get_memory_size sat_retro_get_memory_size
#define retro_get_region sat_retro_get_region

#define log_cb sat_log_cb
#define option_cats_us sat_option_cats_us
#define option_defs_us sat_option_defs_us
#define options_us sat_options_us
#define libretro_set_core_options sat_set_core_options

/* Musashi 68000 core: Genesis Plus GX links its own copy with these names. */
#define m68k_get_reg sat_m68k_get_reg
#define m68k_init sat_m68k_init
#define m68k_pulse_halt sat_m68k_pulse_halt
#define m68k_pulse_reset sat_m68k_pulse_reset
#define m68k_set_irq sat_m68k_set_irq
#define m68k_set_reg sat_m68k_set_reg

/* CD block reset helper (same name in Genesis Plus GX's cd_hw/cdd.c). */
#define cdd_reset sat_cdd_reset

/* libretro perf interface (also defined by Mednafen-based cores). */
#define perf_cb sat_perf_cb
#define perf_get_cpu_features_cb sat_perf_get_cpu_features_cb

#endif
