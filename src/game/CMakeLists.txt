add_library(afu-game STATIC language.cpp language_install.cpp text_import.cpp program_texts.cpp game.cpp script/condition.cpp script/alter.cpp script/react.cpp script/command.cpp script/screen.cpp script/small.cpp script/misc.cpp script/object_ops.cpp script/runner.cpp script/event.cpp script/setup.cpp conversation/store.cpp conversation/step.cpp sprite/player.cpp sprite/render.cpp away/room.cpp away/walk.cpp away/load.cpp away/panel.cpp away/script_host.cpp away/screen_text.cpp away/speech.cpp away/savegame.cpp away/save_slots.cpp away/new_game.cpp away/ambient.cpp away/effects.cpp away/tricorder.cpp away/pause_menu.cpp bridge/bridge.cpp bridge/computer.cpp bridge/transporter.cpp astro/universe.cpp astro/planets.cpp astro/chart_text.cpp astro/fractal.cpp
  away/side_controls.cpp bridge/ship_console.cpp bridge/stations.cpp engineering/systems.cpp engineering/screen.cpp engineering/sim.cpp astro/astro.cpp
  space/view3d.cpp space/math3d.cpp space/render3d.cpp space/emit.cpp space/clip.cpp space/raster.cpp space/pipeline.cpp space/camera3d.cpp space/camera.cpp space/stars.cpp space/flight.cpp
  space/engineering.cpp space/fx.cpp space/ai.cpp space/weapons.cpp space/sensors.cpp space/panels.cpp space/scanner.cpp space/damage.cpp
  space/space_loop.cpp
  space/submesh_program.cpp space/gfx.cpp space/ui.cpp space/lists.cpp space/models.cpp space/release.cpp space/levels.cpp space/tactics.cpp
    space/menu.cpp space/widgets.cpp space/host.cpp space/arena.cpp space/buttons.cpp space/warp.cpp space/help.cpp space/viewport.cpp space/decode.cpp space/setup.cpp space/sound.cpp space/gpu_capture.cpp space/program.cpp)
target_include_directories(afu-game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(afu-game PUBLIC afu-formats)
