// SPDX-License-Identifier: GPL-3.0-or-later
// Morassia: pale, shallow seas of blue and green, white plateaus with crumpled edges, olive marshland and thin cloud.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 1.9, 6), fbm(p * 1.9 + 11., 6), fbm(p * 1.9 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 7. + w * 3., 5), fbm(p * 7. + 31. + w * 3., 5), fbm(p * 7. + 47. + w * 3., 5)) - .48;
  float rise = fbm(p * 1.55 + w * 1.5 + w2 * .10, 9);         // the white plateaus stand above .54
  float marsh = fbm(p * 1.8 + 63. + w * 1.9 + w2 * .12, 8);
  float shore = smoothstep(.515, .555, rise), table = smoothstep(.535, .550, rise + .030 * (fbm(p * 26. + w2 * 3., 6) - .5));
  float green = smoothstep(.47, .60, marsh) * (1. - table);
  float deep = smoothstep(.42, .62, fbm(p * 2.7 + 90. + w * 1.2, 7));
  vec3 sea = mix(vec3(.300, .470, .480), vec3(.120, .290, .290), deep);
  sea = mix(sea, vec3(.420, .560, .560), .55 * smoothstep(.46, .54, rise));  // shallows
  vec3 land = mix(vec3(.105, .235, .195), vec3(.160, .175, .075), smoothstep(.54, .68, marsh));
  float crumple = ridge(p * 15. + w2 * 4., 7);
  vec3 white = mix(vec3(.560, .545, .530), vec3(.690, .700, .705), smoothstep(.35, .62, fbm(p * 9. + w * 3., 7)));
  white = mix(white, vec3(.600, .470, .420), .38 * smoothstep(.55, .70, fbm(p * vec3(5., 11., 5.) + 17. + w * 3., 6)));  // rosy streaks
  colour = mix(sea, land, green * .92);
  colour *= .90 + .20 * fbm(p * 22. + w2 * 3., 7);
  colour = mix(colour, white * (.80 + .32 * crumple), table);
  height = .0046 * table + .0050 * crumple * table * smoothstep(.53, .60, rise) + .0026 * green * fbm(p * 21. + w2 * 2., 7) + .0007 * fbm(p * 40., 6);
  // thin cloud, drawn out along the parallels and curling
  vec3 c = p * vec3(2.1, 4.6, 2.1) + w * 3.2 + 5.;
  float veil = fbm(c + 1.4 * (vec3(fbm(c * 1.7, 5), fbm(c * 1.7 + 9., 5), fbm(c * 1.7 + 19., 5)) - .48), 9);
  cloud = .80 * smoothstep(.52, .74, veil) * (.45 + 1.1 * fbm(p * vec3(18., 30., 18.) + w2 * 6., 7));
}
