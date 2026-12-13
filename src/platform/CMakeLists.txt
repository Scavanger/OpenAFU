add_library(afu-glview STATIC gl_view.cpp)
target_include_directories(afu-glview PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(afu-glview PUBLIC afu-dos SDL3::SDL3)

# The earlier version: the original program (STTNG.OVL) run in OpenAFU's own x86 emulator. Kept for
# developers, to compare the game against the original; not part of the player downloads.
add_executable(openafu-emu WIN32 emu_main.cpp)
target_link_libraries(openafu-emu PRIVATE afu-glview)
target_compile_definitions(openafu-emu PRIVATE AFU_VERSION="${AFU_VERSION_TEXT}")

# Draws a saved 3D frame (dos_run "ms:g" with AFU_R3D) with OpenGL into a picture, for checking the
# graphics-card drawing against the software one without the game.
add_executable(afu-gl-test gl_view_test.cpp)
target_link_libraries(afu-gl-test PRIVATE afu-glview)

# The game: OpenAFU's own engine (no original program code).
add_executable(openafu WIN32 game.cpp film_player.cpp combat_screen.cpp watchdog.cpp)
target_link_libraries(openafu PRIVATE afu-game SDL3::SDL3)
target_compile_definitions(openafu PRIVATE AFU_VERSION="${AFU_VERSION_TEXT}")
