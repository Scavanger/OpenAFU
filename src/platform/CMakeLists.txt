add_library(afu-glview STATIC gl_view.cpp)
target_include_directories(afu-glview PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(afu-glview PUBLIC afu-dos SDL3::SDL3)

add_executable(openafu WIN32 main.cpp)
target_link_libraries(openafu PRIVATE afu-glview)
target_compile_definitions(openafu PRIVATE AFU_VERSION="${AFU_VERSION_TEXT}")

# Draws a saved 3D frame (dos_run "ms:g" with AFU_R3D) with OpenGL into a picture, for checking the
# graphics-card drawing against the software one without the game.
add_executable(afu-gl-test gl_view_test.cpp)
target_link_libraries(afu-gl-test PRIVATE afu-glview)

# The away-team screen in the native engine (no original program code), as it is being built.
add_executable(openafu-away WIN32 away_preview.cpp film_player.cpp combat_screen.cpp watchdog.cpp)
target_link_libraries(openafu-away PRIVATE afu-game SDL3::SDL3)
