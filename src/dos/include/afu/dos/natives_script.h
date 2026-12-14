// SPDX-License-Identifier: GPL-3.0-or-later
// Script-layer ports connected to the running game (see natives_script.cpp).
#pragma once
#include <cstdint>

#include "afu/dos/shadow.h"

namespace afu::dos {

uint64_t native_evaluate_condition(NativeCall& c);  // EvaluateCondition 0xa5939
uint64_t native_exec_beam_down(NativeCall& c);      // ExecBeamDown 0xa49bb
uint64_t native_exec_trigger(NativeCall& c);        // ExecTrigger 0xa4a86
uint64_t native_exec_planet(NativeCall& c);         // ExecPlanet 0xa5047
uint64_t native_exec_conversation(NativeCall& c);  // ExecConversation 0xa4cd4
uint64_t native_exec_communicate(NativeCall& c);   // ExecCommunicate 0xa4b4f
uint64_t native_sprite_step(NativeCall& c);
uint64_t native_project_vertex(NativeCall& c);     // ProjectVertex 0xc87b8 (natives_space.cpp)
uint64_t native_sin_cos(NativeCall& c);            // SinCos 0xb8004
uint64_t native_distance(NativeCall& c);           // Distance 0xb81ec
uint64_t native_rotation_matrix(NativeCall& c);    // RotationMatrix 0xb82c0
uint64_t native_inverse_rotation_matrix(NativeCall& c);  // InverseRotationMatrix 0xb83b8
uint64_t native_transform(NativeCall& c);          // Transform 0xb84b8
uint64_t native_multiply(NativeCall& c);           // Multiply 0xb8510
uint64_t native_box_in_view(NativeCall& c);        // BoxInView 0xc86c0
uint64_t native_transform_vertices(NativeCall& c); // TransformVertices 0xbb74c
uint64_t native_face_visibility(NativeCall& c);    // FaceVisibility 0xbb938
uint64_t native_length(NativeCall& c);             // Length 0xb8228
uint64_t native_normalize(NativeCall& c);          // Normalize 0xb8250
uint64_t native_light_level(NativeCall& c);        // LightLevel 0xbdbd0
uint64_t native_emit_polygons(NativeCall& c);      // EmitPolygons 0xbbbe8
uint64_t native_transform_all_vertices(NativeCall& c);  // 0xbb6c8
uint64_t native_lights_for_object(NativeCall& c);  // 0xbd9d4
uint64_t native_render_submeshes(NativeCall& c);   // 0xbb7ec
uint64_t native_render_object(NativeCall& c);      // 0xbb504
uint64_t native_shade_colour(NativeCall& c);       // 0xbdac4
uint64_t native_grow_screen_box(NativeCall& c);    // 0xb9bb0
uint64_t native_clip_polygon(NativeCall& c);       // 0xc8fb8
uint64_t native_draw_polygon(NativeCall& c);       // 0xbcd70
uint64_t native_draw_polygon_2(NativeCall& c);     // 0xbceb8
uint64_t native_begin_frame(NativeCall& c);        // 0xbcd34
uint64_t native_fill_triangle(NativeCall& c);      // 0xbde24
uint64_t native_render_object_chain(NativeCall& c);  // 0xbb504, all native
uint64_t native_look_along(NativeCall& c);
uint64_t native_update_stars(NativeCall& c);
uint64_t native_clear_rows(NativeCall& c);
uint64_t native_vline(NativeCall& c);
uint64_t native_engine_speed(NativeCall& c);
uint64_t native_move_ship(NativeCall& c);
uint64_t native_may_collide(NativeCall& c);
uint64_t native_system_power(NativeCall& c);
uint64_t native_system_repair(NativeCall& c);
uint64_t native_system_units(NativeCall& c);
uint64_t native_system_restore(NativeCall& c);
uint64_t native_gauge_wanted(NativeCall& c);
uint64_t native_gauge_working(NativeCall& c);
uint64_t native_power_plant(NativeCall& c);
uint64_t native_object_effects_on(NativeCall& c);
uint64_t native_object_effects_off(NativeCall& c);
uint64_t native_effect_timer(NativeCall& c);
uint64_t native_ship_tactics(NativeCall& c);
uint64_t native_computer_engineer(NativeCall& c);
uint64_t native_engineer_decides(NativeCall& c);
uint64_t native_enemy_condition(NativeCall& c);
uint64_t native_ship_frame(NativeCall& c);
uint64_t native_shield_effect(NativeCall& c);
uint64_t native_explosion_effect(NativeCall& c);
uint64_t native_detonation_countdown(NativeCall& c);
uint64_t native_draw_phasers(NativeCall& c);
uint64_t native_torpedo_damage(NativeCall& c);
uint64_t native_shield_damage(NativeCall& c);
uint64_t native_camera_turned_behind(NativeCall& c);
uint64_t native_camera_beside(NativeCall& c);
uint64_t native_camera_beside_mode(NativeCall& c, std::uint32_t turn, bool mirror);
uint64_t native_camera_circle(NativeCall& c, bool behind);
uint64_t native_camera_hold(NativeCall& c);
uint64_t native_camera_above_ships(NativeCall& c);
uint64_t native_cycle_camera(NativeCall& c);
uint64_t native_cycle_target(NativeCall& c);
uint64_t native_gfx_set_colours(NativeCall& c);
uint64_t native_gfx_save_state(NativeCall& c);
uint64_t native_gfx_restore_state(NativeCall& c);
uint64_t native_gfx_set_target(NativeCall& c);
uint64_t native_gfx_text(NativeCall& c);
uint64_t native_draw_sprite(NativeCall& c);
uint64_t native_button_picture(NativeCall& c);
uint64_t native_draw_label(NativeCall& c);
uint64_t native_draw_label_plain(NativeCall& c);
uint64_t native_draw_frame(NativeCall& c);
uint64_t native_draw_switch_picture(NativeCall& c);
uint64_t native_draw_still(NativeCall& c);
uint64_t native_draw_slider_pictures(NativeCall& c);
uint64_t native_draw_light(NativeCall& c);
uint64_t native_draw_pair_pictures(NativeCall& c);
uint64_t native_draw_cleared_box(NativeCall& c);
uint64_t native_draw_caption_button(NativeCall& c);
uint64_t native_draw_gauge(NativeCall& c);
uint64_t native_draw_text_box(NativeCall& c);
uint64_t native_put_picture(NativeCall& c);
uint64_t native_draw_items(NativeCall& c);
uint64_t native_button_ready(NativeCall& c);
uint64_t native_slider_ready(NativeCall& c);
uint64_t native_button_blink(NativeCall& c);
uint64_t native_box_timer(NativeCall& c);
uint64_t native_toggle_button(NativeCall& c);
uint64_t native_refresh_group(NativeCall& c);
uint64_t native_next_key(NativeCall& c);
uint64_t native_list_node_alloc(NativeCall& c);
uint64_t native_list_node_free(NativeCall& c);
uint64_t native_list_push_front(NativeCall& c);
uint64_t native_list_free_all(NativeCall& c);
uint64_t native_list_remove(NativeCall& c);
uint64_t native_load_model(NativeCall& c);
uint64_t native_release_model(NativeCall& c);
uint64_t native_create_entity(NativeCall& c);
uint64_t native_free_entity(NativeCall& c);
uint64_t native_remove_ship(NativeCall& c);
uint64_t native_clear_blip(NativeCall& c);
uint64_t native_cut_engineering(NativeCall& c);
uint64_t native_reset_power(NativeCall& c);
uint64_t native_free_engineering_lists(NativeCall& c);
uint64_t native_free_engineering(NativeCall& c);
uint64_t native_drop_camera_requests(NativeCall& c);
uint64_t native_wipe_sensor_marker(NativeCall& c);
uint64_t native_free_texture_swaps(NativeCall& c);
uint64_t native_free_texture(NativeCall& c);
uint64_t native_free_anim(NativeCall& c);
uint64_t native_free_shield_anim(NativeCall& c);
uint64_t native_free_torpedo_launcher(NativeCall& c);
uint64_t native_stop_torpedoes_of(NativeCall& c);
uint64_t native_free_phasers(NativeCall& c);
uint64_t native_detach_tactics(NativeCall& c);
uint64_t native_free_tactics(NativeCall& c);
uint64_t native_set_power_level(NativeCall& c);
uint64_t native_battle_stations(NativeCall& c);
uint64_t native_run_tactics(NativeCall& c);
uint64_t native_tactics_step(NativeCall& c);
uint64_t native_tactics_events(NativeCall& c);
uint64_t native_tactics_event(NativeCall& c);
uint64_t native_play_sound(NativeCall& c);
uint64_t native_free_channel(NativeCall& c);
uint64_t native_sound_busy(NativeCall& c);
uint64_t native_sound_by_id(NativeCall& c);
uint64_t native_sound_later(NativeCall& c);
uint64_t native_stop_category(NativeCall& c);
uint64_t native_sound_after(NativeCall& c);
uint64_t native_sound_service(NativeCall& c);
uint64_t native_channel_queues(NativeCall& c);
uint64_t native_delayed_sounds(NativeCall& c);
uint64_t native_load_materials(NativeCall& c);
uint64_t native_load_texture(NativeCall& c);
uint64_t native_release_materials(NativeCall& c);
uint64_t native_release_texture(NativeCall& c);
uint64_t native_read_key_event(NativeCall& c);
uint64_t native_toggle_delegate(NativeCall& c);
uint64_t native_delegate_slider(NativeCall& c);
uint64_t native_toggle_weapons_lock(NativeCall& c);
uint64_t native_weapon_buttons_off(NativeCall& c);
uint64_t native_weapon_buttons_on(NativeCall& c);
uint64_t native_reset_panel_buttons(NativeCall& c);
uint64_t native_new_message_logs(NativeCall& c);
uint64_t native_system_percent(NativeCall& c);
uint64_t native_shields_percent(NativeCall& c);
uint64_t native_engineering_voice(NativeCall& c);
uint64_t native_double_view(NativeCall& c);
uint64_t native_t7ea1b(NativeCall& c);
uint64_t native_t7ec6f(NativeCall& c);
uint64_t native_t7efc6(NativeCall& c);
uint64_t native_t7f2b1(NativeCall& c);
uint64_t native_t7fcda(NativeCall& c);
uint64_t native_t7ff9c(NativeCall& c);
uint64_t native_t80700(NativeCall& c);
uint64_t native_t809d1(NativeCall& c);
uint64_t native_t80be4(NativeCall& c);
uint64_t native_redraw_space_screen(NativeCall& c);
uint64_t native_set_system_levels(NativeCall& c);
uint64_t native_passage_frame(NativeCall& c);
uint64_t native_view_layout(NativeCall& c);
uint64_t native_view_projection(NativeCall& c);
uint64_t native_view_rectangle(NativeCall& c);
uint64_t native_view_detail(NativeCall& c);
uint64_t native_depth_buffer(NativeCall& c);
uint64_t native_screen_view(NativeCall& c);
uint64_t native_load_screen_picture(NativeCall& c);
uint64_t native_toggle_view(NativeCall& c);
uint64_t native_power_bars(NativeCall& c);
uint64_t native_decode_gif(NativeCall& c);
uint64_t native_decode_lbm(NativeCall& c);
uint64_t native_decode_pcx(NativeCall& c);
uint64_t native_shut_down_3d(NativeCall& c);
uint64_t native_stop_table_category(NativeCall& c);
uint64_t native_power_readout_init(NativeCall& c);
uint64_t native_set_fade(NativeCall& c);
uint64_t native_free_presets(NativeCall& c);
uint64_t native_free_camera(NativeCall& c);
uint64_t native_clear_target_displays(NativeCall& c);
uint64_t native_free_message_log(NativeCall& c);
uint64_t native_free_ship_list(NativeCall& c);
uint64_t native_ship_slots(NativeCall& c);
uint64_t native_print_ships(NativeCall& c);
uint64_t native_lookup1680b8(NativeCall& c);
uint64_t native_reset_menu(NativeCall& c);
uint64_t native_default_keys(NativeCall& c);
uint64_t native_to_render_frame(NativeCall& c);
uint64_t native_set_render_flags(NativeCall& c);
uint64_t native_add_render_flags(NativeCall& c);
uint64_t native_set_ambient(NativeCall& c);
uint64_t native_default_ambient(NativeCall& c);
uint64_t native_clear_caches(NativeCall& c);
uint64_t native_free_stars(NativeCall& c);
uint64_t native_free_scanner_buffer(NativeCall& c);
uint64_t native_free_screen_pictures(NativeCall& c);
uint64_t native_scatter_stars(NativeCall& c);
uint64_t native_make_stars(NativeCall& c);
uint64_t native_make_scanner_buffer(NativeCall& c);
uint64_t native_free_engineering_screen(NativeCall& c);
uint64_t native_free_debris(NativeCall& c);
uint64_t native_free_explosions(NativeCall& c);
uint64_t native_free_all_tactics(NativeCall& c);
uint64_t native_default_submeshes(NativeCall& c);
uint64_t native_attach_tactics(NativeCall& c);
uint64_t native_system_gauge_a(NativeCall& c);
uint64_t native_system_gauge_b(NativeCall& c);
uint64_t native_sensors_init(NativeCall& c);
uint64_t native_sensor_record(NativeCall& c);
uint64_t native_make_camera_records(NativeCall& c);
uint64_t native_place_camera(NativeCall& c);
uint64_t native_camera_out_of_ships(NativeCall& c);
uint64_t native_load_anim(NativeCall& c);
uint64_t native_unpack_anim(NativeCall& c);
uint64_t native_load_shield_anim(NativeCall& c);
uint64_t native_place_ship(NativeCall& c);
uint64_t native_turn_ship(NativeCall& c);
uint64_t native_place_blips(NativeCall& c);
uint64_t native_scale_model(NativeCall& c);
uint64_t native_load_explosions(NativeCall& c);
uint64_t native_make_phaser_emitter(NativeCall& c);
uint64_t native_full_sliders(NativeCall& c);
uint64_t native_raise_shields(NativeCall& c);
uint64_t native_choose_power_level(NativeCall& c);
uint64_t native_make_phaser_banks(NativeCall& c);
uint64_t native_load_screen_pictures(NativeCall& c);
uint64_t native_show_space_screen(NativeCall& c);
uint64_t native_ship_kind_of(NativeCall& c);
uint64_t native_ship_descriptions(NativeCall& c);
uint64_t native_load_picture_texture(NativeCall& c);
uint64_t native_load_texture_set(NativeCall& c);
uint64_t native_str_cmp_wrap(NativeCall& c);
uint64_t native_find_model(NativeCall& c);
uint64_t native_start3d(NativeCall& c);
uint64_t native_build_shade_table(NativeCall& c);
uint64_t native_set_light_colour(NativeCall& c);
uint64_t native_add_direction_light(NativeCall& c);
uint64_t native_add_point_light(NativeCall& c);
uint64_t native_build_colour_cube(NativeCall& c);
uint64_t native_build_blend_table(NativeCall& c);
uint64_t native_build_fade_table(NativeCall& c);
uint64_t native_build_haze_table(NativeCall& c);
uint64_t native_set3d_palette(NativeCall& c);
uint64_t native_make_engineering(NativeCall& c);
uint64_t native_engineering_lists(NativeCall& c);
uint64_t native_systems_full(NativeCall& c);
uint64_t native_engineering_readouts(NativeCall& c);
uint64_t native_scale_systems(NativeCall& c);
uint64_t native_cut_systems(NativeCall& c);
uint64_t native_level_systems(NativeCall& c);
uint64_t native_repair_all(NativeCall& c);
uint64_t native_run_hook_effects(NativeCall& c);
uint64_t native_install_space_handlers(NativeCall& c);
uint64_t native_game_clock(NativeCall& c);
uint64_t native_set_clip(NativeCall& c);
uint64_t native_mouse_track_on(NativeCall& c);
uint64_t native_mouse_track_off(NativeCall& c);
uint64_t native_clear_target_slot(NativeCall& c);
uint64_t native_panel_init(NativeCall& c);
uint64_t native_add_sliders(NativeCall& c);
uint64_t native_add_labels(NativeCall& c);
uint64_t native_add_hotspots(NativeCall& c);
uint64_t native_add_buttons(NativeCall& c);
uint64_t native_add_toggles(NativeCall& c);
uint64_t native_add_areas(NativeCall& c);
uint64_t native_add_area(NativeCall& c);
uint64_t native_add_drop_areas(NativeCall& c);
uint64_t native_add_lists(NativeCall& c);
uint64_t native_add_picture(NativeCall& c);
uint64_t native_add_frame(NativeCall& c);
uint64_t native_add_button(NativeCall& c);
uint64_t native_add_meter(NativeCall& c);
uint64_t native_ring_widgets(NativeCall& c);
uint64_t native_build_space_panels(NativeCall& c);
uint64_t native_load_encounters(NativeCall& c);
uint64_t native_new_ship_lists(NativeCall& c);
uint64_t native_str_dup(NativeCall& c);
uint64_t native_create_ship(NativeCall& c);
uint64_t native_setup_encounter(NativeCall& c);
uint64_t native_load_options(NativeCall& c);
uint64_t native_help_screen(NativeCall& c);
uint64_t native_help_open(NativeCall& c);
uint64_t native_help_loop(NativeCall& c);
uint64_t native_help_close(NativeCall& c);
uint64_t native_help_key_name(NativeCall& c);
uint64_t native_help_key_rows(NativeCall& c);
uint64_t native_help_key_row(NativeCall& c);
uint64_t native_help_key_row_error(NativeCall& c);
uint64_t native_help_duplicates(NativeCall& c);
uint64_t native_help_switch(NativeCall& c);
uint64_t native_help_detail_lines(NativeCall& c);
uint64_t native_help_sound(NativeCall& c);
uint64_t native_help_switch_press(NativeCall& c);
uint64_t native_help_button_press(NativeCall& c);
uint64_t native_help_save_options(NativeCall& c);
uint64_t native_release_bridge_sounds(NativeCall& c);
uint64_t native_load_tactics_file(NativeCall& c);
uint64_t native_room_setup(NativeCall& c);
uint64_t native_room_teardown(NativeCall& c);
uint64_t native_combat_room(NativeCall& c);
uint64_t native_empty71e95(NativeCall& c);
uint64_t native_empty75682(NativeCall& c);
uint64_t native_empty75693(NativeCall& c);
uint64_t native_kill_event(NativeCall& c);
uint64_t native_engage(NativeCall& c);
uint64_t native_restart_tactics(NativeCall& c);
uint64_t native_unpack_picture(NativeCall& c);
uint64_t native_menu_rebuild(NativeCall& c);
uint64_t native_menu_add_group(NativeCall& c);
uint64_t native_menu_end_group(NativeCall& c);
uint64_t native_menu_add_entry(NativeCall& c);
uint64_t native_menu_remove_entry(NativeCall& c);
uint64_t native_menu_open_group(NativeCall& c);
uint64_t native_menu_close_group(NativeCall& c);
uint64_t native_target_arrow(NativeCall& c);
uint64_t native_cloak_step(NativeCall& c);
uint64_t native_weapons_lock(NativeCall& c);
uint64_t native_sensor_zoom_in(NativeCall& c);
uint64_t native_sensor_zoom_out(NativeCall& c);
uint64_t native_key_binding(NativeCall& c);
uint64_t native_start_evasion(NativeCall& c);
uint64_t native_object_under_mouse(NativeCall& c);
uint64_t native_space_input(NativeCall& c);
uint64_t native_space_frame(NativeCall& c);
uint64_t native_fill_triangle_no_depth(NativeCall& c);
uint64_t native_submesh_program(NativeCall& c);
uint64_t native_clear_panel_area(NativeCall& c);
uint64_t native_space_start(NativeCall& c);
uint64_t native_space_panel(NativeCall& c);
uint64_t native_space_leave(NativeCall& c);
uint64_t native_target_display(NativeCall& c);
uint64_t native_message_log_display(NativeCall& c);
uint64_t native_relative_angles(NativeCall& c);
uint64_t native_facing_system(NativeCall& c);
uint64_t native_player_readings(NativeCall& c);
uint64_t native_enemy_readings(NativeCall& c);
uint64_t native_enemy_escaped(NativeCall& c);
uint64_t native_self_destruct_countdown(NativeCall& c);
uint64_t native_turn_camera(NativeCall& c);
uint64_t native_redraw_panels(NativeCall& c);
uint64_t native_camera_look_at_point(NativeCall& c);
uint64_t native_camera_fly_in(NativeCall& c);
uint64_t native_camera_front(NativeCall& c);
uint64_t native_camera_saved_view(NativeCall& c);
uint64_t native_camera_top_view(NativeCall& c);
uint64_t native_camera_saved_view_request(NativeCall& c);
uint64_t native_flight_keys(NativeCall& c);
uint64_t native_wreck_frame(NativeCall& c);
uint64_t native_clear_script_request(NativeCall& c);
uint64_t native_script_effects(NativeCall& c);
uint64_t native_core_damage(NativeCall& c);
uint64_t native_hurt_entries(NativeCall& c);
uint64_t native_new_anim_texture(NativeCall& c);
uint64_t native_free_anim_texture(NativeCall& c);
uint64_t native_find_material(NativeCall& c);
uint64_t native_attach_anim_texture(NativeCall& c);
uint64_t native_push_camera_request(NativeCall& c);
uint64_t native_fight_standing(NativeCall& c);
uint64_t native_ship_event(NativeCall& c);
uint64_t native_ship_status(NativeCall& c);
uint64_t native_launcher_offset(NativeCall& c);
uint64_t native_torpedo_tube(NativeCall& c);
uint64_t native_fire_torpedoes(NativeCall& c);
uint64_t native_can_fire(NativeCall& c);
uint64_t native_phaser_accuracy(NativeCall& c);
uint64_t native_fire_phasers(NativeCall& c);
uint64_t native_choose_target(NativeCall& c);
uint64_t native_acquire_target(NativeCall& c);
uint64_t native_strongest_shield(NativeCall& c);
uint64_t native_weakest_shield(NativeCall& c);
uint64_t native_face_strong_shield(NativeCall& c);
uint64_t native_flank_weak_shield(NativeCall& c);
uint64_t native_sudden_impact(NativeCall& c);
uint64_t native_warp_away(NativeCall& c);
uint64_t native_delegate_script(NativeCall& c);
uint64_t native_alert_off(NativeCall& c);
uint64_t native_alert_on(NativeCall& c);
uint64_t native_parts_on_deck(NativeCall& c);
uint64_t native_pick_part(NativeCall& c);
uint64_t native_concussion(NativeCall& c);
uint64_t native_shield_leak(NativeCall& c);
uint64_t native_ship_condition(NativeCall& c);
uint64_t native_damage_voice(NativeCall& c);
uint64_t native_destroy_ship(NativeCall& c);
uint64_t native_phaser_beams(NativeCall& c);
uint64_t native_start_explosion(NativeCall& c);
uint64_t native_shield_hit(NativeCall& c);
uint64_t native_fade_effect(NativeCall& c);
uint64_t native_swap_texture(NativeCall& c);
uint64_t native_torpedoes(NativeCall& c);
uint64_t native_hit_side(NativeCall& c);
uint64_t native_retarget_torpedo(NativeCall& c);
uint64_t native_sensor_grid(NativeCall& c);
uint64_t native_sensor_positions(NativeCall& c);
uint64_t native_sensor_trail(NativeCall& c);
uint64_t native_sensor_marks(NativeCall& c);
uint64_t native_sensor_display(NativeCall& c);
uint64_t native_weapon_readouts(NativeCall& c);
uint64_t native_scanner_status(NativeCall& c);
uint64_t native_select_target(NativeCall& c);
uint64_t native_log_message(NativeCall& c);
uint64_t native_system_gauges(NativeCall& c);
uint64_t native_sensor_torpedoes(NativeCall& c);
uint64_t native_draw_line(NativeCall& c);
uint64_t native_sensor_efficiency(NativeCall& c);
uint64_t native_homing_step(NativeCall& c);
uint64_t native_engineering_update(NativeCall& c);

uint64_t native_ship_motion(NativeCall& c);
uint64_t native_steer_towards(NativeCall& c);
uint64_t native_smooth_steering(NativeCall& c);
uint64_t native_push_speed_sample(NativeCall& c);
uint64_t native_engine_load(NativeCall& c);
uint64_t native_apply_turn(NativeCall& c);
uint64_t native_hline(NativeCall& c);
uint64_t native_mark_dirty_rows(NativeCall& c);
uint64_t native_move_stars(NativeCall& c);
uint64_t native_camera_turn(NativeCall& c);
uint64_t native_angle_of(NativeCall& c);
uint64_t native_put_pixel(NativeCall& c);
uint64_t native_update_camera(NativeCall& c);
uint64_t native_pick_camera_request(NativeCall& c);
uint64_t native_request_camera(NativeCall& c);
uint64_t native_ship_at_camera(NativeCall& c);
uint64_t native_free_camera_records(NativeCall& c);
uint64_t native_camera_behind(NativeCall& c);
uint64_t native_camera_chase(NativeCall& c);
uint64_t native_camera_over_shoulder(NativeCall& c);
uint64_t native_angles_of(NativeCall& c);
uint64_t native_basis_from(NativeCall& c);
uint64_t native_camera_angles(NativeCall& c);
uint64_t native_camera_angles_matrix(NativeCall& c);
uint64_t native_camera_position(NativeCall& c);
uint64_t native_fog_colour(NativeCall& c);         // 0xc0154        // SpriteStep 0x25029 (natives_sprite.cpp)
uint64_t native_exec_path(NativeCall& c);          // ExecPath 0xa45f0
uint64_t native_exec_encounter(NativeCall& c);      // ExecEncounter 0xa50a6 (takes no arguments)

}  // namespace afu::dos
