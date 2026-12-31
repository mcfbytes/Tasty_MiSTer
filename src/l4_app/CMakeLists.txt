set(_tasty_logo_png "${CMAKE_SOURCE_DIR}/src/l4_app/assets/logo.png")
set(_tasty_logo_table "${CMAKE_CURRENT_BINARY_DIR}/front_end_logo_table.cpp")
add_custom_command(
  OUTPUT "${_tasty_logo_table}"
  COMMAND python3 "${CMAKE_SOURCE_DIR}/src/tools/embed_logo.py"
          "${_tasty_logo_png}" "${_tasty_logo_table}"
  DEPENDS "${_tasty_logo_png}" "${CMAKE_SOURCE_DIR}/src/tools/embed_logo.py"
          "${CMAKE_SOURCE_DIR}/src/tools/embed_splash.py"
  VERBATIM)
set_source_files_properties("${_tasty_logo_table}" PROPERTIES GENERATED TRUE)

add_library(mister_app_base STATIC
  src/core_names_load.cpp
  src/docs_folders.cpp
  src/play_refusal.cpp
  src/rbf_resolve.cpp
  src/card_file.cpp
  src/front_end_image.cpp
  src/remembered_path.cpp
  src/replay_status.cpp
  src/stream_io.cpp
)
target_include_directories(mister_app_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_base
  PUBLIC mister_cores
  PRIVATE tasty_options)
target_link_libraries(mister_app_base PUBLIC mister_cores_base mister_hal_types mister_infra mister_infra_xthread mister_os_types mister_proto mister_reactor_types mister_svc mister_svc_input mister_svc_video)

add_library(mister_app_display STATIC
  src/block_fb_scanout.cpp
  src/hps_framebuffer.cpp
  src/link_fb_scanout.cpp
)
target_include_directories(mister_app_display PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_display
  PUBLIC mister_app_base
  PRIVATE tasty_options)
target_link_libraries(mister_app_display PUBLIC mister_hal mister_infra mister_infra_xthread mister_os mister_proto_types mister_svc_types mister_svc_video)

add_library(mister_app_channels STATIC
  src/card_check.cpp
  src/image_tools.cpp
  src/core_frame_counter.cpp
  src/core_input_binding.cpp
  src/file_bytes.cpp
  src/identity_latch.cpp
  src/link_router.cpp
  src/screenshot_pump.cpp
  src/baud_menu.cpp
  src/baud_table.cpp
  src/uart_binding.cpp
  src/uart_persist.cpp
)
target_include_directories(mister_app_channels PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_channels
  PUBLIC mister_app_base mister_cores_tas
  PRIVATE tasty_options)
target_link_libraries(mister_app_channels PUBLIC mister_cores_base mister_hal_types mister_infra mister_infra_xthread mister_os mister_os_types mister_proto mister_proto_link mister_svc mister_svc_input)

add_library(mister_app_hd STATIC
  src/hd/backdrop_sampler.cpp
  src/hd/backdrop_scaler.cpp
  src/hd/hd_backdrop_driver.cpp
  src/hd/hd_canvas.cpp
  src/hd/hd_crumb.cpp
  src/hd/hd_dirty_ledger.cpp
  src/hd/hd_osd_main.cpp
  src/hd/hd_osd_screen.cpp
  src/hd/hd_panel_painter.cpp
  src/hd/hd_glass.cpp
  src/hd/front_end_logo.cpp
  src/hd/wallpaper_pattern.cpp
  src/hd/hd_renderer.cpp
  src/hd/backdrop_job.cpp
  src/hd/hd_theme.cpp
  ${_tasty_logo_table}
)
target_include_directories(mister_app_hd PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_hd
  PUBLIC mister_app_display mister_app_input mister_app_base
  PRIVATE tasty_options)
target_link_libraries(mister_app_hd PUBLIC mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os mister_proto_types mister_svc)

add_library(mister_app_capture STATIC
  src/capture/avi_encoder.cpp
  src/capture/avi_format.cpp
  src/capture/avi_writer.cpp
  src/capture/capture_main.cpp
  src/capture/cscd_codec.cpp
  src/capture/deflate_stream.cpp
  src/capture/encode_main.cpp
  src/capture/frame_arena.cpp
  src/capture/frame_codec.cpp
  src/capture/frame_copier.cpp
  src/capture/frame_numbering.cpp
  src/capture/frame_hasher.cpp
  src/capture/half_scaler.cpp
  src/capture/bmp_encoder.cpp
  src/capture/png_encoder.cpp
  src/capture/rec_options.cpp
  src/capture/rec_write_main.cpp
  src/capture/recorder_status.cpp
  src/capture/scale_governor.cpp
  src/capture/scaler_frame_source.cpp
  src/capture/sidecar_writer.cpp
  src/capture/zmbv_codec.cpp
)
target_include_directories(mister_app_capture PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

find_package(ZLIB REQUIRED)
target_link_libraries(mister_app_capture
  PUBLIC mister_app_base mister_app_channels
  PRIVATE tasty_options ZLIB::ZLIB)
target_link_libraries(mister_app_capture PUBLIC mister_hal mister_infra mister_infra_xthread mister_os mister_proto_types mister_svc)

add_library(mister_app_launcher STATIC
  src/launcher/launcher_host.cpp
  src/launcher/launcher_main.cpp
  src/launcher/launcher_screen.cpp
  src/launcher/scanout_lease.cpp
  src/launcher/scanout_packet.cpp
  src/launcher/scanout_relay.cpp
)
target_include_directories(mister_app_launcher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_launcher
  PUBLIC mister_app_display mister_app_base mister_app_channels
  PRIVATE tasty_options)
target_link_libraries(mister_app_launcher PUBLIC mister_hal_types mister_infra mister_infra_xthread mister_os mister_proto_types mister_svc_types)

add_library(mister_app_recents STATIC
  src/recents/recents_store.cpp
  src/recents/played_history.cpp
  src/recents/ui_write_lane.cpp
  src/recents/recent_games.cpp
)
target_include_directories(mister_app_recents PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_recents
  PUBLIC mister_app_base
  PRIVATE tasty_options)
target_link_libraries(mister_app_recents PUBLIC mister_infra mister_infra_xthread mister_os_types mister_proto_types mister_svc)

add_library(mister_app_replay STATIC
  src/replay/hash_stage.cpp
  src/replay/replay_feeder.cpp
  src/replay/replay_gate.cpp
  src/replay/replay_play.cpp
  src/replay/rom_hasher.cpp
  src/replay/run_stage.cpp
  src/replay/scan_stage.cpp
  src/replay/settle_stage.cpp
)
target_include_directories(mister_app_replay PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_replay
  PUBLIC mister_app_channels mister_app_base mister_cores_tas
  PRIVATE tasty_options)
target_link_libraries(mister_app_replay PUBLIC mister_cores_base_types mister_hal_types mister_infra mister_infra_xthread mister_os_types mister_proto mister_proto_link mister_reactor mister_svc mister_svc_input)

add_library(mister_app_input STATIC
  src/input/autofire.cpp
  src/input/bt_idle_watch.cpp
  src/input/capture_frame.cpp
  src/input/chord_capture.cpp
  src/input/device_roster.cpp
  src/input/roster_publisher.cpp
  src/input/host_led_watch.cpp
  src/input/input_build.cpp
  src/input/input_capture.cpp
  src/input/input_decode.cpp
  src/input/input_emit.cpp
  src/input/input_epoll.cpp
  src/input/input_main.cpp
  src/input/input_stats.cpp
  src/input/joy_level_emitter.cpp
  src/input/menu_claim.cpp
  src/input/menu_edges.cpp
  src/input/kbd_emu_cycle.cpp
  src/input/kbd_lights.cpp
  src/input/joycon_gesture.cpp
  src/input/pad_lights.cpp
  src/input/stick_level_emitter.cpp
  src/input/launcher_key_bridge.cpp
  src/input/link_pad_sink.cpp
  src/input/mouse_divider.cpp
  src/input/mouse_emu.cpp
  src/input/pad_egress.cpp
  src/input/ps2_egress.cpp
  src/input/reset_combo_watch.cpp
  src/input/rumble_relay.cpp
  src/input/rumble_test.cpp
  src/input/touchpad_toggle.cpp
  src/input/wheel_force_relay.cpp
  src/input/dial_emitter.cpp
  src/input/lw_pad_endpoint.cpp
)
target_include_directories(mister_app_input PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_input
  PUBLIC mister_app_channels mister_app_base mister_os_connect
  PRIVATE tasty_options)
target_link_libraries(mister_app_input PUBLIC mister_cores mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os mister_proto mister_proto_link mister_svc mister_svc_input)

add_library(mister_app_pcm STATIC
  src/pcm/companion_host.cpp
  src/pcm/mailbox_relay.cpp
  src/pcm/pcm_main.cpp
  src/pcm/pcm_ring_feeder.cpp
  src/pcm/pcm_ring_worker.cpp
)
target_include_directories(mister_app_pcm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_pcm
  PUBLIC mister_app_base
  PRIVATE tasty_options)
target_link_libraries(mister_app_pcm PUBLIC mister_cores mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os_types mister_proto_types mister_proto_link mister_svc_types)

add_library(mister_app_carrier STATIC
  src/block_line.cpp
  src/disc_frame_source.cpp
  src/disk_lane.cpp
  src/evt_pump.cpp
  src/load_window.cpp
  src/lw_host_enable.cpp
  src/lw_osd_endpoint.cpp
  src/lw_reach.cpp
  src/lw_sector_endpoint.cpp
  src/lw_stage_endpoint.cpp
  src/lw_sys_endpoint.cpp
  src/ocram_event_relay.cpp
  src/ocram_frame_lane.cpp
  src/ocram_host_enable.cpp
  src/ocram_lane_writer.cpp
  src/ocram_osd_endpoint.cpp
  src/ocram_reply_reader.cpp
  src/ocram_sector_endpoint.cpp
  src/osd_wire.cpp
  src/proven_lw_reach.cpp
  src/save_slot_blocks.cpp
  src/spi_encoder.cpp
  src/spi_osd_rows.cpp
)
target_include_directories(mister_app_carrier PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_carrier
  PUBLIC mister_app_channels mister_app_base
  PRIVATE tasty_options)
target_link_libraries(mister_app_carrier PUBLIC mister_cores mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os mister_proto mister_proto_link mister_reactor mister_svc mister_svc_disc mister_svc_input mister_svc_video)

add_library(mister_app_corebuild STATIC
  src/aperture_window_map.cpp
  src/bitstream_programmer.cpp
  src/board_lw_reach.cpp
  src/core_builder.cpp
  src/core_window.cpp
  src/link_binder.cpp
  src/share_lane.cpp
  src/share_page.cpp
)
target_include_directories(mister_app_corebuild PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_corebuild
  PUBLIC mister_app_carrier mister_app_pcm mister_app_channels mister_app_base mister_cores mister_cores_tas
  PRIVATE tasty_options)
target_link_libraries(mister_app_corebuild PUBLIC mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os_types mister_proto mister_proto_link mister_reactor mister_svc mister_svc_disc)

add_library(mister_app STATIC
  src/board_ops.cpp
  src/addon_send.cpp
  src/audio_pump.cpp
  src/bitstream_resolve.cpp
  src/board_reboot.cpp
  src/servant_save_hold.cpp
  src/cheat_catalog_pack.cpp
  src/cheat_link.cpp
  src/cheat_store.cpp
  src/cmd_fifo.cpp
  src/cmd_line.cpp
  src/companion_walk.cpp
  src/config_apply.cpp
  src/host_settings_writer.cpp
  src/host_settings_desk.cpp
  src/content_pick.cpp
  src/load_belt.cpp
  src/ladder_host_adapter.cpp
  src/bind_tail.cpp
  src/config_saves.cpp
  src/settings_view.cpp
  src/settings_writer.cpp
  src/live_apply.cpp
  src/core_ini_dac.cpp
  src/trial_overlay.cpp
  src/cmos_keeper.cpp
  src/companion_slot.cpp
  src/machine_servant.cpp
  src/sidecar_slot.cpp
  src/owner_push.cpp
  src/core_init.cpp
  src/core_switch.cpp
  src/core_option_cells.cpp
  src/core_tenancy.cpp
  src/doc_read_lane.cpp
  src/fb_terminal_host.cpp
  src/fabric_state.cpp
  src/file_tx_pieces.cpp
  src/game_id_pump.cpp
  src/identity_record.cpp
  src/idle_blank.cpp
  src/info_decoder.cpp
  src/input_map_files.cpp
  src/ini_parse.cpp
  src/intern_exact.cpp
  src/launcher_latch.cpp
  src/link_session.cpp
  src/nvram_upload.cpp
  src/held_transfer.cpp
  src/boot_arm.cpp
  src/boot_handoff.cpp
  src/core_ini.cpp
  src/reboot_answer.cpp
  src/load_key.cpp
  src/load_ladder.cpp
  src/load_walk.cpp
  src/manifest_ladder.cpp
  src/disk_relay.cpp
  src/disk_relays.cpp
  src/disk_turns.cpp
  src/flat_save_servant.cpp
  src/save_upload_relay.cpp
  src/mgl_player.cpp
  src/mgl_pump.cpp
  src/mount_queue.cpp
  src/card_desk.cpp
  src/cd_save_notices.cpp
  src/mlink_mt32_link.cpp
  src/mt32_usb_desk.cpp
  src/mirror_fill.cpp
  src/servant_mounts.cpp
  src/save_owner_mounts.cpp
  src/slot_shelf.cpp
  src/name_config.cpp
  src/negotiated_core.cpp
  src/nic_setup_watch.cpp
  src/frame_stall.cpp
  src/window_stall.cpp
  src/owner_ladder.cpp
  src/rtc_cadence.cpp
  src/prelude_composer.cpp
  src/process_integration.cpp
  src/quiesce_ack.cpp
  src/readiness_watch.cpp
  src/recorder_control.cpp
  src/romset_alias_reader.cpp
  src/rt_main.cpp
  src/rt_park.cpp
  src/save_image_source.cpp
  src/session_bindings.cpp
  src/session_machine.cpp
  src/slot_bindings.cpp
  src/session_rows.cpp
  src/save_stage_director.cpp
  src/session_owner.cpp
  src/script_run_child.cpp
  src/start_chain.cpp
  src/stdout_router.cpp
  src/uart_view.cpp
  src/uart_mode.cpp
  src/uart_performer.cpp
  src/adv7513_seat.cpp
  src/adv7513_seat_picture.cpp
  src/adv7513_seat_vrr.cpp
  src/bootcore_owner.cpp
  src/cec_pump.cpp
  src/picture_place_desk.cpp
  src/video_filter_desk.cpp
  src/video_ini.cpp
  src/mode_resolver.cpp
  src/video_pump.cpp
  src/video_pump_cec.cpp
  src/video_pump_display.cpp
  src/video_pump_picture.cpp
  src/video_pump_vrr.cpp
  src/vrr_link.cpp
  src/scaling_desk.cpp
  src/video_stager.cpp
  src/video_wire.cpp
  src/video_wire_cells.cpp
  src/window_job_service.cpp
  src/save_state_attach.cpp
)
target_include_directories(mister_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app
  PUBLIC mister_app_corebuild mister_app_carrier mister_app_launcher mister_app_capture mister_app_display mister_app_recents mister_app_replay mister_app_input mister_app_base mister_app_channels mister_app_pcm mister_cores mister_cores_tas
  PRIVATE tasty_options)
target_link_libraries(mister_app PUBLIC mister_cores_base mister_cores_mra mister_hal mister_infra mister_infra_xthread mister_os mister_proto mister_proto_link mister_reactor mister_svc mister_svc_disc mister_svc_input mister_svc_video)

add_library(mister_app_connect STATIC
  src/connect/connect_main.cpp
)
target_include_directories(mister_app_connect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_connect
  PUBLIC mister_svc_connect mister_svc mister_app_input
  PRIVATE tasty_options)
target_link_libraries(mister_app_connect PUBLIC mister_infra mister_infra_xthread mister_os mister_os_connect)

add_library(mister_app_api STATIC
  src/api/api_client.cpp
  src/api/api_host.cpp
  src/api/api_main.cpp
  src/api/api_request.cpp
  src/api/api_topics.cpp
  src/api/notice_log.cpp
  src/api/path_gate.cpp
)
target_include_directories(mister_app_api PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_app_api
  PUBLIC mister_app mister_app_base mister_app_channels mister_svc mister_os_connect mister_reactor mister_proto mister_os mister_infra mister_infra_xthread
  PRIVATE tasty_options)

target_include_directories(mister_app_capture SYSTEM PRIVATE ${TASTY_LZO_INCLUDE_DIR})
target_link_libraries(mister_app_capture PRIVATE ${TASTY_LZO_LIBRARY})

set(_hdosd "${CMAKE_CURRENT_BINARY_DIR}/hdosd")
file(MAKE_DIRECTORY "${_hdosd}")
foreach(_face pixel-operator/PixelOperator8.ttf pixel-operator/PixelOperator8-Bold.ttf
             noto-sans/NotoSans-Regular.ttf noto-sans/NotoSans-Bold.ttf)
  get_filename_component(_face_name "${_face}" NAME)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/fonts/${_face}"
                 "${_hdosd}/${_face_name}" COPYONLY)
endforeach()
file(GLOB _slint_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/slint/*.slint")
foreach(_slint_file IN LISTS _slint_files)
  get_filename_component(_slint_name "${_slint_file}" NAME)
  configure_file("${_slint_file}" "${_hdosd}/${_slint_name}" COPYONLY)
endforeach()
target_sources(mister_app_hd PRIVATE src/hd/slint_raster.cpp)

target_compile_definitions(mister_app_hd PUBLIC TASTY_HD_OSD=1)
set_property(TARGET mister_app_hd PROPERTY SLINT_EMBED_RESOURCES embed-files)
slint_target_sources(mister_app_hd "${_hdosd}/hd_menu.slint")
add_custom_target(tasty_hd_slint_codegen DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/hd_menu.h")
find_package(Threads REQUIRED)
target_link_libraries(mister_app_hd PRIVATE Slint::Slint Threads::Threads ${CMAKE_DL_LIBS})
get_target_property(_slint_inc Slint::Slint INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(mister_app_hd SYSTEM BEFORE PRIVATE
  "${CMAKE_CURRENT_BINARY_DIR}" ${_slint_inc})
set_source_files_properties(
  "${CMAKE_CURRENT_BINARY_DIR}/slint_generated_hd_menu_1.cpp"
  PROPERTIES COMPILE_OPTIONS "-w")

tasty_add_header_checks(tasty_app_connect_header_checks LIB mister_app_connect HEADERS
  app/connect/connect_cells.h
  app/connect/connect_channel.h
  app/connect/connect_fd_sync.h
  app/connect/connect_host.h
  app/connect/connect_main.h
  app/connect/connect_sink.h
  app/connect/view_mark.h
)
tasty_add_header_checks(tasty_app_api_header_checks LIB mister_app_api HEADERS
  app/api/answer_writer.h
  app/api/api_answer.h
  app/api/api_ask.h
  app/api/api_client.h
  app/api/api_host.h
  app/api/api_main.h
  app/api/api_method.h
  app/api/api_notice.h
  app/api/api_reason.h
  app/api/api_request.h
  app/api/api_session.h
  app/api/api_slot.h
  app/api/api_topics.h
  app/api/client_key.h
  app/api/notice_log.h
  app/api/notice_seq.h
  app/api/notice_writer.h
  app/api/path_admission.h
  app/api/path_gate.h
  app/api/request_id.h
  app/api/request_refusal.h
)
tasty_add_header_checks(tasty_app_base_header_checks LIB mister_app_base HEADERS
  app/rbf_resolve.h
  app/fbuf_words.h
  app/load_request.h
  app/core_loading.h
  app/percents.h
  app/core_notice.h
  app/fallback_reason.h
  app/ratio.h
  app/frame_ticks.h
  app/rec_every.h
  app/front_end_image.h
  app/front_end_status.h
  app/hd_look.h
  app/hd_rect.h
  app/indicator_id.h
  app/info_plane.h
  app/info_span.h
  app/path_text.h
  app/play_refusal.h
  app/replay_status.h
  app/prelude_stats.h
  app/types.h
  app/video_modes.h
  app/video_pump_cells.h
  app/video_pump_stats.h
  app/video_geometry_record.h
  app/lat_stat.h
  app/log_clock.h
  app/osd_close.h
  app/output_pixels.h
  app/output_size.h
  app/picture_pixels.h
  app/picture_row.h
  app/picture_size.h
  app/rgb_rows.h
  app/round_words.h
  app/row_bytes.h
  app/core_name.h
  app/declared_save_bits.h
  app/settings_acts.h
  app/core_scope.h
  app/game_id.h
  app/mra_facts.h
  app/output_lock.h
  app/card_file.h
  app/stream_io.h
  app/remembered_path.h
  app/session_identity.h
  app/xml_kind.h
  app/browse_source.h
  app/core_names_load.h
  app/docs_folders.h
  app/vfs_browse_source.h
)
tasty_add_header_checks(tasty_app_display_header_checks LIB mister_app_display HEADERS
  app/block_fb_scanout.h
  app/fb_tenancy.h
  app/fb_view.h
  app/hps_framebuffer.h
  app/crt_console.h
  app/fb_shrink.h
  app/link_fb_scanout.h
  app/output_geometry.h
  app/fixed_output_geometry.h
)
tasty_add_header_checks(tasty_app_channels_header_checks LIB mister_app_channels HEADERS
  app/card_check.h
  app/image_tools.h
  app/baud_menu.h
  app/baud_table.h
  app/baud_token.h
  app/midi_link_facts.h
  app/uart_binding.h
  app/uart_mode_facts.h
  app/uart_modes.h
  app/uart_persist.h
  app/block_grant.h
  app/conf_str_cell.h
  app/manifest_cell.h
  app/option_cell.h
  app/core_frame_counter.h
  app/core_frame_record.h
  app/core_input_binding.h
  app/core_input_facts.h
  app/delivered.h
  app/trial.h
  app/event.h
  app/notice_list.h
  app/notice.h
  app/notice_echo.h
  app/config_follower.h
  app/ui_boot_lends.h
  app/host_vitals.h
  app/status_demand.h
  app/services_view.h
  app/slot_occupancy.h
  app/slot_shelf.h
  app/slot_holding.h
  app/mount_ask.h
  app/content_owed.h
  app/load_choice_ask.h
  app/event_dispatch.h
  app/event_sink.h
  app/file_bytes.h
  app/file_intern.h
  app/refused_file.h
  app/save_ref.h
  app/load_estimate.h
  app/frame_demand.h
  app/identity_latch.h
  app/info_notice.h
  app/interned_file.h
  app/launcher_state.h
  app/link_bytes.h
  app/link_encoder.h
  app/link_event_dispatch.h
  app/link_event_facts.h
  app/link_op_facts.h
  app/slot_moves.h
  app/link_op_pad.h
  app/link_router.h
  app/link_rx_channel.h
  app/link_tx_channel.h
  app/link_tx_reader.h
  app/grant_endpoint.h
  app/pad_grant.h
  app/pad_relay_cell.h
  app/pad_relay_tally.h
  app/pad_route.h
  app/rumble_levels.h
  app/screen_gen.h
  app/screenshot_pump.h
  app/screenshot_queue.h
  app/shot_name.h
  app/shot_outcome.h
  app/shot_ticket.h
  app/mgl_options.h
  app/ui_request.h
  app/ui_request_dispatch.h
  app/ui_request_ring.h
)
tasty_add_header_checks(tasty_app_hd_header_checks LIB mister_app_hd HEADERS
  app/hd/px_plane.h
  app/hd/backdrop_job.h
  app/hd/backdrop_sampler.h
  app/hd/backdrop_scaler.h
  app/hd/band_fade_pattern.h
  app/hd/band_gradient_pattern.h
  app/hd/black_pattern.h
  app/hd/checkers_pattern.h
  app/hd/floor_ratio_walk.h
  app/hd/front_end_logo.h
  app/hd/front_end_pattern.h
  app/hd/spectrum_pattern.h
  app/hd/wallpaper_pattern.h
  app/hd/hd_dirty_ledger.h
  app/hd/hd_flip_slot.h
  app/hd/hd_help.h
  app/hd/hd_layout.h
  app/hd/hd_look_ini.h
  app/hd/hd_metrics.h
  app/hd/hd_px.h
  app/hd/hd_osd_ask.h
  app/hd/hd_reading.h
  app/hd/hd_render_knobs.h
  app/hd/hd_frame_rate.h
  app/hd/front_end_logo_knobs.h
  app/hd/hd_osd_main.h
  app/hd/hd_osd_status.h
  app/hd/hd_osd_screen.h
  app/hd/hd_presence.h
  app/hd/hd_renderer_fault.h
  app/hd/hd_panel_plan.h
  app/hd/hd_raster.h
  app/hd/slint_ordinals.h
  app/hd/slint_raster.h
  app/hd/hd_glass.h
  app/hd/hd_canvas.h
  app/hd/hd_panel_painter.h
  app/hd/hd_backdrop_driver.h
  app/hd/hd_renderer.h
  app/hd/hd_visible_stats.h
  app/hd/hd_style.h
  app/hd/hd_surface.h
  app/hd/slot_pixels.h
  app/hd/hd_template_traits.h
  app/hd/hd_theme.h
  app/hd/hd_themes.h
  app/hd/hd_tick_pacer.h
  app/hd/pause_badge.h
  app/hd/canvas_model.h
  app/hd/axis_bar.h
  app/hd/pad_part.h
  app/hd/pad_parts.h
  app/hd/step_count.h
  app/hd/step_number.h
  app/hd/stick_plot.h
  app/hd/page_description.h
  app/hd/icon_edge.h
  app/hd/pixel_em.h
  app/hd/icon_id.h
  app/hd/row_marks.h
  app/hd/tier_set.h
  app/hd/canvas_gen.h
  app/hd/flip_buffer.h
  app/hd/hd_badge_view.h
  app/hd/hd_motion.h
  app/hd/hd_captions.h
  app/hd/hd_crumb.h
  app/hd/hd_dirty.h
  app/hd/hd_epoch.h
  app/hd/hd_flip_holds.h
  app/hd/hd_flip_seq.h
  app/hd/hd_status_slots.h
  app/hd/hd_visible_window.h
  app/hd/hd_window.h
  app/hd/vec3.h
)
tasty_add_header_checks(tasty_app_capture_header_checks LIB mister_app_capture HEADERS
  app/capture/avi_encoder.h
  app/capture/avi_format.h
  app/capture/avi_frame_count.h
  app/capture/avi_frame_index.h
  app/capture/avi_write_status.h
  app/capture/avi_writer.h
  app/capture/capture_main.h
  app/capture/chunk_dispatch.h
  app/capture/chunk_place.h
  app/capture/chunk_slot.h
  app/capture/cscd_codec.h
  app/capture/deflate_stream.h
  app/capture/frame_codec.h
  app/capture/rec_options.h
  app/capture/zmbv_codec.h
  app/capture/cpu_share.h
  app/capture/encode_main.h
  app/capture/encode_status.h
  app/capture/frame_arena.h
  app/capture/frame_budget.h
  app/capture/frame_copier.h
  app/capture/frame_numbering.h
  app/capture/frame_hasher.h
  app/capture/frame_stamp.h
  app/capture/half_scaler.h
  app/capture/raw_frame_slot.h
  app/capture/rec_control.h
  app/capture/rec_write_main.h
  app/capture/scale_governor.h
  app/capture/step_count.h
  app/capture/rec_write_status.h
  app/capture/recorder_status.h
  app/capture/sidecar_msg.h
  app/capture/sidecar_writer.h
  app/capture/frame_source.h
  app/capture/scaler_frame_source.h
  app/capture/bmp_encoder.h
  app/capture/png_encoder.h
  app/capture/raw_frame_dispatch.h
  app/capture/recording_name.h
  app/capture/segment_index.h
)
tasty_add_header_checks(tasty_app_launcher_header_checks LIB mister_app_launcher HEADERS
  app/launcher/launcher_demand.h
  app/launcher/launcher_fb_ack.h
  app/launcher/launcher_host.h
  app/launcher/launcher_main.h
  app/launcher/launcher_profile.h
  app/launcher/launcher_screen.h
  app/launcher/scanout_channel.h
  app/launcher/scanout_lease.h
  app/launcher/scanout_packet.h
  app/launcher/scanout_relay.h
  app/launcher/uio_burst.h
)
tasty_add_header_checks(tasty_app_recents_header_checks LIB mister_app_recents HEADERS
  app/recents/recents_store.h
  app/recents/text_field.h
  app/recents/recent_games.h
  app/recents/played_history.h
  app/recents/ui_write_lane.h
  app/recents/ui_write_marks.h
  app/recents/write_verdict.h
  app/recents/verdict_sinks.h
)
tasty_add_header_checks(tasty_app_replay_header_checks LIB mister_app_replay HEADERS
  app/replay/epoch_rule.h
  app/replay/frame_reference.h
  app/replay/hash_stage.h
  app/replay/replay_control.h
  app/replay/replay_feeder.h
  app/replay/replay_gate.h
  app/replay/replay_msg.h
  app/replay/replay_play.h
  app/replay/replay_ring.h
  app/replay/replay_stage.h
  app/replay/replay_wiring.h
  app/replay/rom_hasher.h
  app/replay/run_stage.h
  app/replay/scan_stage.h
  app/replay/settle_stage.h
)
tasty_add_header_checks(tasty_app_input_header_checks LIB mister_app_input HEADERS
  app/input/axis_level.h
  app/input/bt_idle_cell.h
  app/input/bt_idle_watch.h
  app/input/capture_arm.h
  app/input/capture_frame.h
  app/input/capture_hit.h
  app/input/captured_chord.h
  app/input/chord_capture.h
  app/input/device_input_state.h
  app/input/device_roster.h
  app/input/roster_entry.h
  app/input/roster_publisher.h
  app/input/device_table_loans.h
  app/input/held_keys_cell.h
  app/input/host_led_watch.h
  app/input/input_build.h
  app/input/input_capture.h
  app/input/input_decode.h
  app/input/input_decode_tally.h
  app/input/input_emit.h
  app/input/input_epoll.h
  app/input/input_gates_cell.h
  app/input/input_key_counts.h
  app/input/input_main.h
  app/input/input_park.h
  app/input/input_stats.h
  app/input/input_sample.h
  app/input/joy_level_emitter.h
  app/input/menu_claim.h
  app/input/menu_code.h
  app/input/menu_edges.h
  app/input/link_pad_sink.h
  app/input/pad_egress.h
  app/input/pad_level_sink.h
  app/input/joy_menu_chords.h
  app/input/joy_menu_chords_impl.h
  app/input/joymap_ends.h
  app/input/key_focus.h
  app/input/key_router.h
  app/input/key_router_impl.h
  app/input/launcher_key_bridge.h
  app/input/mouse_accumulator.h
  app/input/mouse_divider.h
  app/input/ps2_egress.h
  app/input/raw_key_edge.h
  app/input/rumble_players_cell.h
  app/input/rumble_relay.h
  app/input/rumble_test.h
  app/input/touchpad_toggle.h
  app/input/wheel_force_relay.h
  app/input/wheel_players_cell.h
  app/input/stick_level_emitter.h
  app/input/lw_pad_endpoint.h
  app/input/autofire.h
  app/input/input_notice.h
  app/input/kbd_emu_cycle.h
  app/input/kbd_lights.h
  app/input/joycon_ask_cell.h
  app/input/joycon_gesture.h
  app/input/pad_lights.h
  app/input/mouse_emu.h
  app/input/reset_combo_watch.h
  app/input/dial_emitter.h
)
tasty_add_header_checks(tasty_app_pcm_header_checks LIB mister_app_pcm HEADERS
  app/pcm/companion_bind.h
  app/pcm/companion_host.h
  app/pcm/companion_wires.h
  app/pcm/mailbox_act_writer.h
  app/pcm/mailbox_relay.h
  app/pcm/mailbox_slot.h
  app/pcm/pcm_command.h
  app/pcm/pcm_command_dispatch.h
  app/pcm/pcm_feed_wires.h
  app/pcm/pcm_media.h
  app/pcm/pcm_main.h
  app/pcm/pcm_ring_feeder.h
  app/pcm/pcm_ring_worker.h
)
tasty_add_header_checks(tasty_app_carrier_header_checks LIB mister_app_carrier HEADERS
  app/load_window_counts.h
  app/board_reset.h
  app/program_guard.h
  app/carrier.h
  app/mount_slot.h
  app/bay_counts.h
  app/block_line.h
  app/cheat_apply.h
  app/cheat_call.h
  app/core_option_acts.h
  app/encoder_roles.h
  app/fenced_core_signals.h
  app/lane_window_figures.h
  app/echo_rate.h
  app/load_window.h
  app/load_window_map.h
  app/lw_grant_stamp.h
  app/lw_osd.h
  app/lw_osd_endpoint.h
  app/lw_pad.h
  app/lw_reach.h
  app/lw_sector.h
  app/lw_sector_endpoint.h
  app/lw_stage.h
  app/lw_stage_endpoint.h
  app/lw_sys.h
  app/lw_sys_endpoint.h
  app/lw_word.h
  app/lw_words.h
  app/disk_lane.h
  app/disk_lane_grant.h
  app/disk_lane_route.h
  app/disk_pages.h
  app/evt_grant.h
  app/evt_pump.h
  app/evt_route.h
  app/evt_taker.h
  app/ocram_event_relay.h
  app/ocram_evt.h
  app/ocram_frame_grant.h
  app/ocram_frame_lane.h
  app/ocram_host_enable.h
  app/ocram_lane_writer.h
  app/ocram_disk.h
  app/ocram_osd.h
  app/ocram_osd_endpoint.h
  app/ocram_reply_reader.h
  app/ocram_sector.h
  app/osd_grant.h
  app/osd_route.h
  app/osd_row_tally.h
  app/osd_wire.h
  app/proven_lw_reach.h
  app/save_slot_blocks.h
  app/sector_grant.h
  app/session_tally.h
  app/spi_encoder.h
  app/tx_digest_cell.h
  app/sector_route.h
  app/share_grant.h
  app/spi_osd_rows.h
  app/stage_grant.h
  app/stage_route.h
  app/sys_grant.h
  app/sys_route.h
  app/link_op_ctx.h
  app/link_op_wire.h
  app/wire_ctx.h)

tasty_add_header_checks(tasty_app_corebuild_header_checks LIB mister_app_corebuild HEADERS
  app/all_leases_home.h
  app/aperture_window_map.h
  app/bay_releases.h
  app/bitstream_programmer.h
  app/board_lw_reach.h
  app/built_core.h
  app/core_builder.h
  app/core_deleter.h
  app/core_terms.h
  app/core_window.h
  app/core_window_map.h
  app/disk_words.h
  app/link_binder.h
  app/link_rows.h
  app/lw_block_lend.h
  app/lw_lend_key.h
  app/lw_lend_set.h
  app/park_receipt.h
  app/progress_image_sink.h
  app/session_routes.h
  app/share_lane.h
  app/share_page.h
  app/stage_words.h
  app/switch_park.h)

tasty_add_header_checks(tasty_app_header_checks LIB mister_app HEADERS
  app/doc_read_lane.h
  app/game_id_pump.h
  app/fb_terminal_host.h
  app/terminal_recipe.h
  app/terminal_script.h
  app/baud_words.h
  app/mgl_hold.h
  app/bitstream_resolve.h
  app/intern_exact.h
  app/launcher_latch.h
  app/recorder_control.h
  app/board_ops.h
  app/host_settings_writer.h
  app/host_settings_desk.h
  app/host_settings_paths.h
  app/cheat_record.h
  app/cheat_row.h
  app/cheat_store.h
  app/cmd_fifo.h
  app/cmd_line.h
  app/cmd_verb.h
  app/cmd_verb_sink.h
  app/config_slot_cell.h
  app/ladder_cell.h
  app/mount_status_cell.h
  app/nic_setup_watch.h
  app/save_director_status.h
  app/autosave_cells.h
  app/save_extent_cell.h
  app/save_load_cell.h
  app/core_init.h
  app/core_option_cells.h
  app/window_job_service.h
  app/save_state_attach.h
  app/save_state_facts.h
  app/fabric_state.h
  app/quiesce_ack.h
  app/core_switch.h
  app/core_block_roles.h
  app/core_block_row.h
  app/slot_bindings.h
  app/core_tenancy.h
  app/tenancy_ctx.h
  app/reboot_ctx.h
  app/held_transfer.h
  app/ui_write_ticker.h
  app/save_state_ui_ticker.h
  app/ui_round_port.h
  app/ui_pass_work.h
  app/info_sink.h
  app/info_origin.h
  app/map_save_verdict.h
  app/mgl.h
  app/mgl_player.h
  app/mgl_outcome.h
  app/mgl_ticket.h
  app/mgl_pump.h
  app/mgl_pump_stats.h
  app/card_desk.h
  app/cd_save_notices.h
  app/mlink_mt32_link.h
  app/mt32_link.h
  app/mt32_sound.h
  app/mt32_sysex.h
  app/mt32_usb_desk.h
  app/name_config.h
  app/frame_stall.h
  app/leaving_hold.h
  app/window_stall.h
  app/ui_page_kind.h
  app/ui_page_record.h
  app/page_label.h
  app/disk_slot.h
  app/disk_attach_seq.h
  app/disk_relay.h
  app/disk_relays.h
  app/disk_turns.h
  app/flat_save_servant.h
  app/save_upload_slot.h
  app/save_upload_relay.h
  app/companion_walk.h
  app/addon_send.h
  app/romset_alias_reader.h
  app/romset_aliases.h
  app/process_integration.h
  app/rt_main.h
  app/round_budget.h
  app/rt_park.h
  app/session_bindings.h
  app/save_image_source.h
  app/start_chain.h
  app/start_file.h
  app/cmd_router.h
  app/identity_record.h
  app/info_decoder.h
  app/input_map_files.h
  app/map_sources.h
  app/idle_knobs.h
  app/autosave_knobs.h
  app/echo_wait.h
  app/rung.h
  app/rung_edges.h
  app/rung_host.h
  app/rung_rows.h
  app/load_belt.h
  app/cmos_keeper.h
  app/reload_hold.h
  app/ladder_host_adapter.h
  app/answered.h
  app/belt_orders.h
  app/bind_tail.h
  app/config_saves.h
  app/settings_view.h
  app/settings_writer.h
  app/core_mode_cell.h
  app/ini_problems.h
  app/key_map_latch.h
  app/live_apply.h
  app/trial_overlay.h
  app/video_ini_cell.h
  app/companion_slot.h
  app/machine_servant.h
  app/servant_save_hold.h
  app/servant_gens.h
  app/sidecar_slot.h
  app/rung_mask.h
  app/picked_load.h
  app/window_tally.h
  app/ini_cell.h
  app/ini_parse.h
  app/content_request.h
  app/file_tx_pieces.h
  app/file_tx_level.h
  app/session_level.h
  app/load_ladder.h
  app/manifest_ladder.h
  app/cheat_link.h
  app/mount_ctx.h
  app/transfer_ctx.h
  app/link_op_dispatch.h
  app/link_producers.h
  app/osd_endpoint.h
  app/session_machine.h
  app/session_state.h
  app/deadline_miss_log.h
  app/log_lane.h
  app/log_rec.h
  app/log_rec_dispatch.h
  app/session_rows.h
  app/rows_ctx.h
  app/run_policy.h
  app/link_session_cells.h
  app/link_session_parts.h
  app/session_owner.h
  app/script_output.h
  app/script_runner.h
  app/boot_start.h
  app/mirror_fill.h
  app/servant_mounts.h
  app/save_owner_mounts.h
  app/main_pass.h
  app/link_session.h
  app/load_key.h
  app/stdout_paths.h
  app/stdout_router.h
  app/uart_view.h
  app/uart_handoff.h
  app/uart_mode.h
  app/uart_performer.h
  app/adv7513_seat.h
  app/bootcore_offer.h
  app/bootcore_owner.h
  app/cec_pump.h
  app/display_id.h
  app/audio_pump.h
  app/audio_lend.h
  app/prelude_composer.h
  app/composer_sink.h
  app/staged_frame.h
  app/staged_frame_dispatch.h
  app/picture_place_desk.h
  app/video_filter_desk.h
  app/video_ini.h
  app/mode_resolver.h
  app/video_pump.h
  app/vrr_link.h
  app/scaling_desk.h
  app/video_stager.h
  app/video_wire.h
  app/video_wire_cells.h
  app/bound_core.h
  app/prelude_level.h
  app/video_geo_latch.h
  app/act_keys.h
  app/boot_args.h
  app/boot_restore.h
  app/cheat_blob_cell.h
  app/cheat_catalog_cell.h
  app/config_rel.h
  app/diag_counters.h
  app/dip_cell.h
  app/dip_choices.h
  app/dip_labels.h
  app/doorbell_cell.h
  app/fallback_counts.h
  app/link_condition.h
  app/mgl_delay.h
  app/mgl_item.h
  app/mgl_item_dispatch.h
  app/mgl_slot_remember.h
  app/config_value_cell.h
  app/rtc_cadence.h
  app/owed_mount.h
  app/owed_save_bind.h
  app/owed_save_load.h
  app/owner_tally.h
  app/owner_cells.h
  app/owner_io.h
  app/owner_crossings.h
  app/relay_stamp.h
  app/retiree.h
  app/sdram_size_code.h
  app/switch_phase.h
  app/uart_handoff_dispatch.h
  app/ui_admission.h
  app/ui_round_edge.h
)


