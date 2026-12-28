find_package(Git QUIET)
set(_commit "unknown")
set(_dirty "1")
if(GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" rev-parse --short=12 HEAD
    RESULT_VARIABLE _rc OUTPUT_VARIABLE _head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)

  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" ls-files --error-unmatch CMakeLists.txt
    RESULT_VARIABLE _tracked OUTPUT_QUIET ERROR_QUIET)
  if(_rc EQUAL 0 AND _tracked EQUAL 0)
    set(_commit "${_head}")
    execute_process(
      COMMAND "${GIT_EXECUTABLE}" --no-optional-locks -C "${SOURCE_DIR}" status --porcelain
              --untracked-files=no
      RESULT_VARIABLE _rc OUTPUT_VARIABLE _changes ERROR_QUIET)
    if(_rc EQUAL 0 AND _changes STREQUAL "")
      set(_dirty "0")
    endif()
  endif()
endif()
file(CONFIGURE OUTPUT "${OUT}" CONTENT
  "#define TASTY_BUILD_COMMIT \"@_commit@\"\n#define TASTY_BUILD_DIRTY \"@_dirty@\"\n" @ONLY)
