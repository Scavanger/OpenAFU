// SPDX-License-Identifier: GPL-3.0-or-later
// Morassia: pale, shallow seas of blue and green, white plateaus cut by canyons, olive marshland full of channels, islands and thin cloud.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 1.9, 6), fbm(p * 1.9 + 11., 6), fbm(p * 1.9 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 7. + w * 3., 5), fbm(p * 7. + 31. + w * 3., 5), fbm(p * 7. + 47. + w * 3., 5)) - .48;
  vec3 w3 = vec3(fbm(p * 34. + w2 * 6., 5), fbm(p * 34. + 13. + w2 * 6., 5), fbm(p * 34. + 29. + w2 * 6., 5)) - .48;
  float grain = fbm(p * 150. + w3 * 7., 5) - .48, knots = fbm(p * 26. + w2 * 3., 7) - .5;
  float sand = fbm(p * 420. + w3 * 9., 4) - .47, spurs = ridge(p * 105. + w3 * 9. + w2 * 9., 6);
  float rise = fbm(p * 1.55 + w * 1.5 + w2 * .10, 9);         // the white plateaus stand above .54
  float marsh = fbm(p * 1.8 + 63. + w * 1.9 + w2 * .12, 8);
  // the coast: bays and headlands, then coves
  float land = rise + .050 * knots + .022 * (fbm(p * 90. + w3 * 5., 6) - .48);
  float table = smoothstep(.537, .546, land), rim = smoothstep(.537, .552, land) * (1. - smoothstep(.552, .585, land));
  // islands, in strings through the shallows
  float isle = ridge(p * 13. + w2 * 5., 7) + .30 * (fbm(p * 60. + w3 * 4., 6) - .5) + .9 * (rise - .50) + .5 * (marsh - .50);
  float islet = smoothstep(.62, .66, isle) * (1. - table);
  float wet = marsh + .10 * knots + .05 * (fbm(p * 75. + w3 * 5., 6) - .48);
  float green = smoothstep(.500, .530, wet) * (1. - table);
  // the marsh: winding channels, side arms and pools
  float a = fbm(p * 11. + w2 * 4.5, 7), b = fbm(p * 38. + w3 * 5., 7);
  float channel = 1. - smoothstep(.004, .018, abs(a - .48)), arm = 1. - smoothstep(.006, .030, abs(b - .48));
  float pool = smoothstep(.575, .605, fbm(p * 85. + w3 * 6., 6) + .5 * (.56 - wet));
  float water = max(channel, max(arm * .75 * smoothstep(.62, .52, wet), pool)) * green;
  float deep = smoothstep(.42, .62, fbm(p * 2.7 + 90. + w * 1.2, 7));
  float silt = fbm(p * vec3(12., 17., 12.) + w2 * 9., 8), stream = fbm(p * vec3(46., 60., 46.) + w3 * 9. + w2 * 5., 7);
  vec3 sea = mix(vec3(.270, .440, .455), vec3(.075, .215, .225), deep);
  float shoal = smoothstep(.44, .537, land) + .8 * smoothstep(.40, .62, isle) * (1. - deep * .6);
  sea = mix(sea, vec3(.420, .570, .550), clamp(.60 * shoal, 0., .85));                              // shallows
  sea = mix(sea, vec3(.400, .470, .390), .55 * smoothstep(.50, .66, silt) * smoothstep(.30, 1., shoal + .5 * green));  // silt
  sea *= .74 + .30 * silt + .26 * stream;
  sea = mix(sea, vec3(.560, .640, .610), .50 * smoothstep(.518, .537, land) * (1. - table));       // surf on the shelf
  vec3 moss = mix(vec3(.060, .135, .080), vec3(.175, .170, .070), smoothstep(.40, .62, fbm(p * 19. + w2 * 4., 7)));
  moss = mix(moss, vec3(.260, .235, .130), .7 * smoothstep(.52, .66, fbm(p * 52. + w3 * 5., 6)));
  moss *= .72 + .75 * (b * .6 + (grain + .48) * .4) + .5 * sand;
  moss = mix(moss, vec3(.095, .210, .205), water);
  float crumple = ridge(p * 15. + w2 * 6. + w3 * 1.2, 8), cut = ridge(Q * p * 21. + w2 * 11. + w3 * 2.6 + 7., 7);
  float gully = ridge(Q * p * 58. + w3 * 7. + w2 * 6., 6) * smoothstep(.30, .55, crumple);
  float canyon = smoothstep(.62, .80, cut) * smoothstep(.545, .575, land);
  vec3 white = mix(vec3(.510, .490, .465), vec3(.700, .710, .710), smoothstep(.35, .62, fbm(p * 9. + w * 3., 7)));
  white = mix(white, vec3(.570, .430, .370), .42 * smoothstep(.53, .70, fbm(p * vec3(5., 11., 5.) + 17. + w * 3., 6)));  // rosy streaks
  white *= .88 + .10 * sin(land * 900. + knots * 8.) * smoothstep(.2, .6, crumple) + .60 * grain + .55 * sand;   // beds of rock
  white *= (.66 + .40 * crumple + .26 * spurs) * (1. - .34 * smoothstep(.52, .80, gully));
  white = mix(white, vec3(.440, .420, .330), .45 * smoothstep(.54, .66, fbm(p * 31. + w2 * 6. + 71., 7)));  // dusty basins
  white = mix(white, vec3(.330, .270, .220), .55 * canyon);
  white = mix(white, vec3(.330, .290, .245), .55 * rim);                                            // the cliffs
  colour = mix(sea, moss, green * .95);
  colour = mix(colour, mix(vec3(.150, .185, .095), vec3(.420, .400, .330), smoothstep(.66, .74, isle)) * (.8 + .9 * (grain + .3)), islet * (1. - .6 * green));
  colour = mix(colour, white, table);
  height = .0020 * table + .0044 * crumple * table * smoothstep(.53, .60, rise) - .0011 * canyon * table + table * (.0005 * grain + .00060 * spurs - .00055 * gully + .00012 * sand)
         + .0014 * islet * smoothstep(.62, .80, isle) + green * (.0012 * b + .0004 * grain - .0005 * water) + .00010 * stream * (1. - table) * (1. - green);
  // thin cloud, drawn out along the parallels and curling, broken into small heaps
  vec3 c = p * vec3(2.1, 4.6, 2.1) + w * 3.2 + 5.;
  float veil = fbm(c + 1.4 * (vec3(fbm(c * 1.7, 5), fbm(c * 1.7 + 9., 5), fbm(c * 1.7 + 19., 5)) - .48), 9);
  float puffs = fbm(p * vec3(48., 62., 48.) + w2 * 8., 7), field = smoothstep(.47, .62, fbm(p * vec3(5., 8., 5.) + w * 3. + 40., 6));
  cloud = .80 * smoothstep(.52, .74, veil) * smoothstep(.30, .62, puffs + .35 * (veil - .55)) * (.55 + .9 * puffs);
  cloud = max(cloud, .85 * field * smoothstep(.530, .690, puffs + .10 * (fbm(p * 170. + w3 * 8., 5) - .48)));
}
