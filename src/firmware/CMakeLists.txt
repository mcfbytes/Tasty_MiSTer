find_package(Threads REQUIRED)

add_library(mister_fw_assembly STATIC
  battery_gauge.cpp
  board_parts.cpp
  board_reset.cpp
  boot_run.cpp
  build_stamp.cpp
  capture_block.cpp
  census.cpp
  device_block.cpp
  device_wires.cpp
  disc_wires.cpp
  diag_main.cpp
  disc_io_block.cpp
  diag_sampler.cpp
  load_refusal_log.cpp
  log_lane_drain.cpp
  log_line.cpp
  round_trace_voice.cpp
  host_vitals_probe.cpp
  fabric_gate.cpp
  hub.cpp
  mains.cpp
  residents.cpp
  spine_park.cpp
  input_block.cpp
  input_wires.cpp
  memory_policy_outcome.cpp
  nic_block.cpp
  nic_wires.cpp
  open_verdict.cpp
  pcm_block.cpp
  pcm_wires.cpp
  process_main.cpp
  zone_follow.cpp
  zone_watch.cpp
  process_standup.cpp
  recorder_block.cpp
  recorder_wires.cpp
  replay_block.cpp
  report.cpp
  screenshot_drain.cpp
  surface_block.cpp
  surface_wires.cpp
  rt_setup.cpp
  stack_extent.cpp
  thread_assembly.cpp
  topology_outcome.cpp
  ui_main.cpp
  wires.cpp
)
target_include_directories(mister_fw_assembly PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mister_fw_assembly
  PUBLIC mister_app mister_app_hd mister_app_recents mister_app_connect mister_app_api mister_cores_tas mister_cores mister_boards Threads::Threads
  PRIVATE tasty_options)
target_link_libraries(mister_fw_assembly PUBLIC mister_app_base mister_app_capture mister_app_carrier mister_app_channels mister_app_corebuild mister_app_display mister_app_input mister_app_launcher mister_app_pcm mister_app_replay mister_cores_base mister_hal mister_infra mister_infra_xthread mister_os mister_os_connect mister_proto mister_proto_link mister_reactor mister_svc mister_svc_connect mister_svc_disc mister_svc_input mister_svc_video)

set(_commit_h "${CMAKE_CURRENT_BINARY_DIR}/build_commit.h")
set(_commit_cmd "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}" "-DOUT=${_commit_h}"
    -P "${CMAKE_SOURCE_DIR}/cmake/build_commit.cmake")
execute_process(COMMAND ${_commit_cmd})
add_custom_target(tasty_build_commit COMMAND ${_commit_cmd} BYPRODUCTS "${_commit_h}" VERBATIM)
add_dependencies(mister_fw_assembly tasty_build_commit)
target_include_directories(mister_fw_assembly PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set(_tasty_profile "host")
if(CMAKE_CROSSCOMPILING)
  set(_tasty_profile "cross")
endif()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  string(APPEND _tasty_profile "-debug")
endif()
target_compile_definitions(mister_fw_assembly PRIVATE TASTY_BUILD_PROFILE="${_tasty_profile}")

add_library(mister_fw_menu STATIC
  api_block.cpp
  api_desk.cpp
  connect_block.cpp
  boot_facts.cpp
  hd_osd_block.cpp
  host_facts.cpp
  instance_lock.cpp
  launcher_block.cpp
  launcher_seat.cpp
  menu_block.cpp
  menu_front.cpp
  menu_mode.cpp
  menu_seats.cpp
  ui_config_latch.cpp
  ui_sink.cpp
)
target_include_directories(mister_fw_menu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mister_fw_menu
  PUBLIC mister_fw_assembly mister_ui
  PRIVATE tasty_options)
target_link_libraries(mister_fw_menu PUBLIC mister_app mister_app_base mister_app_carrier mister_app_channels mister_app_connect mister_app_api mister_app_display mister_app_hd mister_app_input mister_app_launcher mister_app_recents mister_hal mister_infra mister_infra_xthread mister_os mister_os_connect mister_proto_types mister_reactor mister_svc mister_svc_connect mister_svc_input)
target_compile_definitions(mister_fw_menu PRIVATE TASTY_VDATE="${TASTY_VDATE}")

add_library(mister_fw_tasty STATIC
  tasty_cli.cpp
  tasty_client.cpp
  tasty_command.cpp
  tasty_entry.cpp
  tasty_home_lane.cpp
  tasty_movie.cpp
  tasty_owner_lock.cpp
  tasty_paths.cpp
  tasty_pid_file.cpp
  tasty_preflight.cpp
  tasty_record.cpp
  replay_mode.cpp
  tasty_registry.cpp
  tasty_return_home.cpp
  tasty_say.cpp
  tasty_sentences.cpp
  tasty_session.cpp
  tasty_sink.cpp
  tasty_splash.cpp
  tasty_status_file.cpp
  tasty_stock_control.cpp
  tasty_usage.cpp
  tasty_writeback.cpp
)
target_include_directories(mister_fw_tasty PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mister_fw_tasty
  PUBLIC mister_fw_assembly
  PRIVATE tasty_options)
target_link_libraries(mister_fw_tasty PUBLIC mister_app mister_app_base mister_app_capture mister_app_carrier mister_app_channels mister_app_connect mister_app_api mister_app_display mister_app_hd mister_app_launcher mister_app_recents mister_app_replay mister_cores mister_cores_base mister_cores_tas mister_hal mister_infra mister_infra_xthread mister_os mister_os_connect mister_proto mister_reactor mister_svc mister_svc_connect mister_svc_input mister_svc_video)
target_compile_definitions(mister_fw_tasty PRIVATE TASTY_VDATE="${TASTY_VDATE}")

if(NOT TASTY_SPLASH_PNG)
  set(TASTY_SPLASH_PNG "${CMAKE_SOURCE_DIR}/art/banner.png")
endif()
if(NOT EXISTS "${TASTY_SPLASH_PNG}")
  message(FATAL_ERROR "splash PNG not found: ${TASTY_SPLASH_PNG}")
endif()
set(_splash_h "${CMAKE_CURRENT_BINARY_DIR}/splash_embed.h")
add_custom_command(
  OUTPUT "${_splash_h}"
  COMMAND python3 "${CMAKE_SOURCE_DIR}/src/tools/embed_splash.py"
          "${TASTY_SPLASH_PNG}" "${_splash_h}"
  DEPENDS "${TASTY_SPLASH_PNG}" "${CMAKE_SOURCE_DIR}/src/tools/embed_splash.py"
  VERBATIM)
add_custom_target(tasty_splash_embed DEPENDS "${_splash_h}")
add_dependencies(mister_fw_tasty tasty_splash_embed)
set_source_files_properties(tasty_splash.cpp PROPERTIES OBJECT_DEPENDS "${_splash_h}")
target_include_directories(mister_fw_tasty PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
find_package(ZLIB REQUIRED)
target_link_libraries(mister_fw_tasty PRIVATE ZLIB::ZLIB)

add_executable(mister_exe main.cpp)
set_target_properties(mister_exe PROPERTIES OUTPUT_NAME MiSTer)
target_link_libraries(mister_exe
  PRIVATE mister_fw_menu mister_fw_tasty mister_fw_assembly mister_ui tasty_options ZLIB::ZLIB)
target_link_libraries(mister_exe PRIVATE mister_infra)
