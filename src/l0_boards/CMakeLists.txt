add_library(mister_boards STATIC
  src/agilex5/agilex5_bridges.cpp
  src/agilex5/agilex5_entered_marker.cpp
  src/agilex5/agilex5_fabric_reach.cpp
  src/agilex5/agilex5_fb_scanout.cpp
  src/agilex5/agilex5_gated_pair_link.cpp
  src/agilex5/agilex5_integer_pll.cpp
  src/agilex5/agilex5_load_token.cpp
  src/agilex5/agilex5_manifest.cpp
  src/agilex5/agilex5_ocram_platform.cpp
  src/agilex5/agilex5_pclk_page.cpp
  src/agilex5/agilex5_programmer.cpp
  src/agilex5/agilex5_shell.cpp
  src/cyclone_v/cyclone_v_bridges.cpp
  src/cyclone_v/cyclone_v_ocram_platform.cpp
  src/cyclone_v/cyclone_v_uboot_handoff_page.cpp
  src/cyclone_v/cyclone_v_programmer.cpp
  src/refusing_bridges.cpp
  src/refusing_board_link.cpp
  src/refusing_pixel_pll.cpp
  src/refusing_programmer.cpp
)
target_include_directories(mister_boards PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_boards
  PUBLIC mister_hal
  PRIVATE tasty_options)
target_link_libraries(mister_boards PUBLIC mister_infra mister_infra_xthread mister_os)

tasty_add_header_checks(tasty_boards_header_checks LIB mister_boards HEADERS
  boards/agilex5/agilex5_bridges.h
  boards/agilex5/agilex5_entered_marker.h
  boards/agilex5/agilex5_fabric_reach.h
  boards/agilex5/agilex5_fb_scanout.h
  boards/agilex5/agilex5_gated_pair_link.h
  boards/agilex5/agilex5_integer_pll.h
  boards/agilex5/agilex5_load_token.h
  boards/agilex5/agilex5_settled_load.h
  boards/agilex5/agilex5_manifest.h
  boards/agilex5/agilex5_ocram_platform.h
  boards/agilex5/agilex5_pair_stat.h
  boards/agilex5/agilex5_pclk_page.h
  boards/agilex5/agilex5_programmer.h
  boards/agilex5/agilex5_shell.h
  boards/agilex5/agilex5_shell_map.h
  boards/cyclone_v/cyclone_v_bridges.h
  boards/cyclone_v/cyclone_v_ocram_platform.h
  boards/cyclone_v/cyclone_v_rstmgr.h
  boards/cyclone_v/cyclone_v_sysmgr.h
  boards/cyclone_v/cyclone_v_uboot_handoff_page.h
  boards/cyclone_v/cyclone_v_programmer.h
  boards/cyclone_v/cyclone_v_windows.h
  boards/refusing_bridges.h
  boards/refusing_board_link.h
  boards/refusing_pixel_pll.h
  boards/refusing_programmer.h
)

