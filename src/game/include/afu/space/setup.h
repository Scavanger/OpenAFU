// SPDX-License-Identifier: GPL-3.0-or-later
// The start and end of a battle: the space screen's set-up 0x8166c (ships 0x95595 / 0x95753, the
// panel 0x83436, stars, sensors) and tear-down 0x8136a, and the room 0x80e90 around the main loop.
#pragma once

#include <cstdint>

#include "afu/space/mem.h"
#include "afu/space/pipeline.h"

namespace afu::space {

// 0x751e0(n): sound category n of the table 0x164c4c stopped (with sound on, 0x189558).
void stop_table_category(Mem& m, Fallback& fallback, std::uint32_t n);
// 0x71eb4(ship (0: [0x1896a8]), out): the ship's systems' +0x48 / +0x4c cleared and its power
// readout record `out` set up (the player's systems 0x21, 0x22, 0x20; others 0x11, 0x12, 0x13).
void power_readout_init(Mem& m, std::uint32_t ship, std::uint32_t out);
// 0x7c71b(object, value): every material's +4 and the object's +0x110 set (its fade).
void set_fade(Mem& m, std::uint32_t object, std::uint32_t value);
// 0x7a497: the five preset files 0x210d64 released (0x21655).
void free_presets(Mem& m, Fallback& fallback);
// 0x8f36d: the camera's records 0x211340 / 0x211344 freed.
void free_camera_records(Mem& m, Fallback& fallback);
// 0x91c78: the two target displays (0x211374 / 0x211378) cleared and forgotten.
void clear_target_displays(Mem& m);
// 0x92b94: the message log 0x211370 freed.
void free_message_log(Mem& m, Fallback& fallback);
// 0x956e6: the ship list 0x211380 and the list 0x211384 freed.
void free_ship_list(Mem& m, Fallback& fallback);
// 0x96267(ship, list): the ship's sixteen slots +0xd0 from a list's non-null items.
void ship_slots(Mem& m, std::uint32_t ship, std::uint32_t list);
// 0x9640a: the ships listed on the mono screen (MonoPrint).
void print_ships(Mem& m, Fallback& fallback);
// 0x96723(record): the value of its first dword in the table 0x1680b8 (key, value; -1 ends), or 0.
std::uint32_t lookup_1680b8(Mem& m, std::uint32_t record);
// 0x977aa: the tactics menu emptied and its seven buttons reset.
void reset_menu(Mem& m, Fallback& fallback);
// 0x97f53: the sixteen key bindings 0x211404 from their defaults 0x1680f4.
void default_keys(Mem& m);
// 0xbb638(position, out): a game position to the render frame (x, z, -y).
void to_render_frame(Mem& m, std::uint32_t position, std::uint32_t out);
// 0xbcbdc etc.: the 3D library's small setters.
void set_render_flags(Mem& m, std::uint32_t v);  // 0xbb48c
void add_render_flags(Mem& m, std::uint32_t v);  // 0xbb480
void set_ambient(Mem& m, std::uint32_t v);       // 0xbd8f0
void default_ambient(Mem& m);                    // 0xbd9bc
void clear_caches(Mem& m);                       // 0xba070 (+ 0xc8670)
// 0x8529c / 0x85b0f: the star field / the scanner buffer freed (0x279d0).
void free_stars(Mem& m, Fallback& fallback);
void free_scanner_buffer(Mem& m, Fallback& fallback);
// 0x84e3d: the space screen's picture table and its panel picture resource freed.
void free_screen_pictures(Mem& m, Fallback& fallback);
// 0x852bb: 1500 stars: a colour 0..11 and a place within 0x770 of 0x167748 / 0x16774c.
void scatter_stars(Mem& m);
// 0x85210: the star field allocated (0x279e0), the random seed 0x4bc (0xb1b79), the stars set.
void make_stars(Mem& m, Fallback& fallback);
// 0x85a80: the scanner buffer allocated and cleared.
void make_scanner_buffer(Mem& m, Fallback& fallback);
// 0x6cf07: the engineering screen's five pictures, its table and its resource freed.
void free_engineering_screen(Mem& m, Fallback& fallback);

// 0x7c45d: the debris list 0x210d88 freed (each piece's six entities and their models).
void free_debris(Mem& m, Fallback& fallback);
// 0x7a9d3: debris and the four explosion animations 0x210d78 freed.
void free_explosions(Mem& m, Fallback& fallback);
// 0x7ce40: every ship's tactics script freed, the menu emptied, the lists 0x210dac / 0x210d98 freed.
void free_all_tactics(Mem& m, Fallback& fallback);
// 0x7cd62(object): submeshes 0xc..0x4a hidden, then 0xc..0x14 shown.
void default_submeshes(Mem& m, std::uint32_t object);
// 0x7cfdf(ship, name): the ship's tactics script loaded (0x7d0c1, through the guest for now).
void attach_tactics(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t name);
// 0x86f39 / 0x888b2(out, k): a gauge record for the player's system k (its fill in percent).
void system_gauge(Mem& m, std::uint32_t out, std::uint32_t k, std::uint32_t scale);
// 0x894b4: every ship's sensor record (0x8955b) and the sensor area 0x2110b8..0x211274.
void sensors_init(Mem& m);
void sensor_record(Mem& m, std::uint32_t ship, std::uint32_t a, std::uint32_t b);  // 0x8955b
// 0x8f250: the camera's records allocated.
void make_camera_records(Mem& m, Fallback& fallback);
// 0x8f86e(esp): the camera placed behind the target (or the player's ship); 0x8faf8 moves it out of a ship.
void place_camera(Mem& m, std::uint32_t esp);
void camera_out_of_ships(Mem& m, std::uint32_t esp);  // 0x8faf8
// 0x786bc(name, esp): an animation ("TRPS") from a resource; 0x78830 reads its frames.
std::uint32_t load_anim(Mem& m, Fallback& fallback, std::uint32_t name, std::uint32_t esp);
// 0x78c4a(anim, file): its frames unpacked into one block.
void unpack_anim(Mem& m, Fallback& fallback, std::uint32_t anim, std::uint32_t file);
// 0x93a0d(ship, name, esp): the ship's shield flash animation.
void load_shield_anim(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t name, std::uint32_t esp);
// 0x94bc4(ship, position) / 0x94c31(ship, a, b, c): a ship placed / turned with its render objects.
void place_ship(Mem& m, std::uint32_t ship, std::uint32_t position);
void turn_ship(Mem& m, std::uint32_t ship, std::uint32_t a, std::uint32_t b, std::uint32_t c);
// 0x962ea: every ship's sensor blip (+0xcc) placed.
void place_blips(Mem& m);
// 0x96c73(model, scale): a model's vertices scaled.
void scale_model(Mem& m, std::uint32_t model, float scale);

// 0x7a941(esp): the four explosion animations 0x210d78 loaded and unpacked.
void load_explosions(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x85b38(ship, name, esp): the ship's phaser emitter model, materials and animated texture.
void make_phaser_emitter(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t name, std::uint32_t esp);
// 0x79164: the conn panel's six sliders (buttons 0x1f..0x24 of [0x1896a4]+0x18) at 100.
void full_sliders(Mem& m);
// 0x79303(on): shields raised (systems of kind 7 at full; their gauges at 100) or lowered.
void raise_shields(Mem& m, Fallback& fallback, bool on);
// 0x7a025(level, esp): the power preset `level` chosen from its button (sounds, battle stations at 4).
void choose_power_level(Mem& m, Fallback& fallback, std::int32_t level, std::uint32_t esp);

// 0x882a1(ship, name, esp): the ship's phaser banks by its type (+0x18): emitter places and beams
// from tables, one emitter model per bank, the beam animation; 0 for an unknown type.
std::uint8_t make_phaser_banks(Mem& m, Fallback& fallback, std::uint32_t ship, std::uint32_t name, std::uint32_t esp);
// 0x84cd6: the space screen's picture resource (0x210dfc) opened and its pictures listed in [0x1896a4]+0xc.
void load_screen_pictures(Mem& m, Fallback& fallback);
// 0x84ec5(esp): the space screen's background shown and the panelled 3D view set up.
void show_space_screen(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x964d2(name, flags): a ship kind from its name (names over 10 characters are cut at 10), its
// flags or'ed in; -2 for the exit / warp / enter markers, -1 unknown.
std::int32_t ship_kind_of(Mem& m, std::uint32_t name, std::uint32_t flags);
// 0x932db(esp): every ship's description (+0x14) into its message log, split at "\n".
void ship_descriptions(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x88da0(name, esp): a texture from a picture file (IMG / LBM / PCX by its extension), or 0.
std::uint32_t load_picture_texture(Mem& m, Fallback& fallback, std::uint32_t name, std::uint32_t esp);
// 0x7aa35(name, esp): a texture set file (count, 0x24-byte entries naming pictures), or 0.
std::uint32_t load_texture_set(Mem& m, Fallback& fallback, std::uint32_t name, std::uint32_t esp);

// 0xb2860 strcmp: 0, or -1 / 1 by the first differing byte (unsigned).
std::int32_t str_cmp(Mem& m, std::uint32_t a, std::uint32_t b);
// 0xbb1c4: the loaded model with this name, or 0.
std::uint32_t find_model(Mem& m, std::uint32_t name);
// 0xbcbdc: the 3D library's work and depth buffers and default state; 1 if out of memory.
std::uint32_t start_3d(Mem& m, Fallback& fallback);
// 0xbd8b0(r, g, b): the light colour and its shading table (0xc0384).
void set_light_colour(Mem& m, std::int32_t r, std::int32_t g, std::int32_t b);
void build_shade_table(Mem& m);  // 0xc0384
// 0xbd8fc / 0xbd970 (x, y, z): a directional (normalised) / point light; 0 when there are 10.
std::uint32_t add_direction_light(Mem& m, std::uint32_t x, std::uint32_t y, float z);
std::uint32_t add_point_light(Mem& m, std::uint32_t x, std::uint32_t y, float z);
// 0xc00c8(palette): the 3D library's colour tables for a 256-colour palette.
void set_3d_palette(Mem& m, Fallback& fallback, std::uint32_t pal);
void build_colour_cube(Mem& m);                                    // 0xc065c
void build_blend_table(Mem& m);                                    // 0xbfca0
void build_fade_table(Mem& m);                                     // 0xbfff4
void build_haze_table(Mem& m, std::int32_t r, std::int32_t g, std::int32_t b);  // 0xc01f4

// Engineering records (0x9c-byte systems at +0x20, their count at +0x24).
// 0x70513(ship): a new engineering record for a ship (the player's, kind 2, reuses [0x1896a8]).
std::uint32_t make_engineering(Mem& m, Fallback& fallback, std::uint32_t ship);
// 0x70220(record): its power readout pairs, then its system lists (0x70a96) and a reset (0x71968).
void engineering_readouts(Mem& m, Fallback& fallback, std::uint32_t record);
void engineering_lists(Mem& m, Fallback& fallback, std::uint32_t record);  // 0x70a96
void systems_full(Mem& m, std::uint32_t record);                            // 0x76240
// 0x708ba(record, type, percent): systems of one type (0x100e: all) scaled.
void scale_systems(Mem& m, std::uint32_t record, std::uint32_t type, std::int32_t percent);

// 0x76705(systems, list, f): the listed systems' current level (+0x98) cut by that fraction, not below 0.
void cut_systems(Mem& m, std::uint32_t systems, std::uint32_t list, float f);
// 0x76794(systems, list, f): +0x98 = their capacity (+0x38) times f, at least +0x90.
void level_systems(Mem& m, std::uint32_t systems, std::uint32_t list, float f);
// 0x76aea(ship): every system of the ship repaired to its capacity.
void repair_all(Mem& m, std::uint32_t ship);
// 0x7696e(thing): its script hook (+0xd8) run, then the script effects (0x76ca6).
bool run_hook_effects(Mem& m, Fallback& fallback, std::uint32_t thing);
// 0x78e8c: the space screen's button handlers.
void install_space_handlers(Mem& m);

std::uint32_t game_clock(Mem& m);  // 0x13b74: [0x102ac4]
// 0x14840(x0, y0, x1, y1): the clip rectangle (0x1896b4) set and handed to the screen library.
void set_clip(Mem& m, Fallback& fallback, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d);
void mouse_track_on(Mem& m);   // 0x28274 (+ 0x36b7e)
void mouse_track_off(Mem& m);  // 0x28294 (+ 0x36b9c)
void clear_target_slot(Mem& m);  // 0x8f5ed

// 0x83436: the space screen's six panels and their widgets, from the screen layout ([0x1896a4]+0xc).
std::uint8_t build_space_panels(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0xa0da4(mission, esp): the mission's sector data (into [0x2115b8]+0xd0 / +0xdc for missions 1..9)
// and its encounter list (one 0x2c+4n record per encounter group), or 0.
std::uint32_t load_encounters(Mem& m, Fallback& fallback, std::int32_t mission, std::uint32_t esp);
// 0x95595(esp): the ship list (0x211380, 0x40 bytes) and encounter list (0x211384) made anew.
void new_ship_lists(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x27a08: a copy of a string in a new block.
std::uint32_t str_dup(Mem& m, Fallback& fallback, std::uint32_t s);
// 0x93ac8(kind, flags, tactics name, shield, esp): a ship of a kind (0..10) with its models,
// materials, engineering, shield and weapon animations, sounds and tactics; its record.
std::uint32_t create_ship(Mem& m, Fallback& fallback, std::int32_t kind, std::uint32_t flags, std::uint32_t tactics,
                          std::uint32_t shield, std::uint32_t esp);

// 0x95753(screen, esp): the encounter of that screen set up: its ships created and placed, the
// player's ship (kind 2) first, the 3D palette from it, the camera behind it, then Engage(2).
void setup_encounter(Mem& m, Fallback& fallback, std::uint32_t screen, std::uint32_t esp);

// 0x9a387(esp): the options file (savegame\options.dat) read: detail, music, palette, sound.
void load_options(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x6231d(mode): the bridge's voice and picture resources released (mode 1) or marked (else).
void release_bridge_sounds(Mem& m, Fallback& fallback, std::int16_t mode);

// 0x7d0c1(name): a tactics file loaded ("TACTICS" header, its pages; the "kernel" page's start
// at +0x14) and put on the list 0x210d98; 0 if it cannot be loaded or is not one.
std::uint32_t load_tactics_file(Mem& m, Fallback& fallback, std::uint32_t name);

// 0x8166c(esp): the space screen set up: 3D library, pictures, panels, the encounter's ships,
// view, lights, explosions, readouts and the options; 1.
std::uint8_t room_setup(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x8136a(esp): the space screen taken down: scripts told of the ships still there, everything
// freed; 1.
std::uint8_t room_teardown(Mem& m, Fallback& fallback, std::uint32_t esp);
// 0x80e90(esp): room 7, the battle: set up, prepared, fought (0x827c4), taken down; the next room.
std::uint32_t combat_room(Mem& m, Fallback& fallback, std::uint32_t esp);

// 0x76fb9(event): a ship object's kill list run once (phaser data +0x18), the object marked
// killed (+5 bit 0x40) and not active, then the script effects (0x76ca6).
void kill_event(Mem& m, Fallback& fallback, std::uint32_t event);

}  // namespace afu::space
