# Called at build time from the source root, including for incremental builds.
set(revision "unknown")
if(GIT_EXECUTABLE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --verify HEAD
    OUTPUT_VARIABLE sha OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(sha MATCHES "^[0-9a-f]+$")
    set(revision "${sha}")
    execute_process(COMMAND "${GIT_EXECUTABLE}" diff-index --quiet HEAD --
      RESULT_VARIABLE changed)
    if(changed EQUAL 1)
      string(APPEND revision " (modified)")
    endif()
  endif()
endif()

set(build "local")
if("$ENV{GITHUB_ACTIONS}" STREQUAL "true")
  if(revision STREQUAL "unknown" AND "$ENV{GITHUB_SHA}" MATCHES "^[0-9a-f]+$")
    set(revision "$ENV{GITHUB_SHA}")
  endif()
  if(revision STREQUAL "unknown")
    message(FATAL_ERROR "Missing commit ID for GitHub Actions build")
  endif()
  set(build "GitHub Actions #$ENV{GITHUB_RUN_NUMBER} run $ENV{GITHUB_RUN_ID} attempt $ENV{GITHUB_RUN_ATTEMPT}")
elseif(revision STREQUAL "unknown")
  string(TIMESTAMP stamp "%Y-%m-%d %H:%M:%S UTC" UTC)
  string(APPEND build " ${stamp}")
endif()
file(CONFIGURE OUTPUT "${OUT}" CONTENT [=[
#define AFU_BUILD_INFO "commit @revision@, @build@"
]=] @ONLY)
