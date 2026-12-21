add_library(mister_reactor STATIC
  src/executive.cpp
  src/frame_clock.cpp
  src/frame_main.cpp
  src/notifier.cpp
  src/round_recorder.cpp
  src/round_timer.cpp
)
target_include_directories(mister_reactor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_reactor
  PUBLIC mister_os mister_infra_xthread
  PRIVATE tasty_options)

add_library(mister_reactor_types INTERFACE)
target_include_directories(mister_reactor_types INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mister_reactor_types INTERFACE mister_infra mister_os_types)
target_link_libraries(mister_reactor PUBLIC mister_reactor_types mister_infra)

tasty_add_header_checks(tasty_reactor_header_checks LIB mister_reactor HEADERS
  reactor/cause_decode.h
  reactor/core_state.h
  reactor/executive.h
  reactor/frame_clock.h
  reactor/frame_record.h
  reactor/frame_main.h
  reactor/notifier.h
  reactor/round_recorder.h
  reactor/round_timer.h
  reactor/round_timing.h
  reactor/round_trace.h
  reactor/tick_deadline.h
  reactor/tick_no.h
  reactor/round_lifecycle.h
)

tasty_add_header_checks(tasty_reactor_types_header_checks LIB mister_reactor_types HEADERS
  reactor/cause_set.h
  reactor/core_token.h
  reactor/deadline_miss.h
  reactor/deadline_miss_sink.h
  reactor/link_decoder.h
  reactor/link_decoder_decl.h
  reactor/service_slot.h
  reactor/tick.h
  reactor/types.h
)

