// SPDX-License-Identifier: GPL-3.0-or-later
// Shonoisho Epsilon VI: a dark, stormy giant. Smoky brown cloud is combed into long streaks around black gulfs and
// rust-red deeps, with bright threads along their edges.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 slow = vec3(fbm(p * 1.1, 5), fbm(p * 1.1 + 11., 5), fbm(p * 1.1 + 23., 5)) - .48;
  vec3 a = p * vec3(1.5, 3.4, 1.5) + slow * 4.2;             // drawn out along the winds
  vec3 w = vec3(fbm(a, 7), fbm(a + 31., 7), fbm(a + 47., 7)) - .48;
  vec3 b = a * vec3(1.1, 1.7, 1.1) + w * 3.1;
  float smoke = fbm(b, 9), comb = fbm(b * vec3(2., 5.5, 2.) + w * 3., 9);
  float gulf = smoothstep(.50, .64, fbm(a * .8 + 70. + w * 1.3, 7));
  float ember = smoothstep(.47, .62, fbm(a * .9 + 120. + w * 1.7, 7)) * (.30 + .70 * smoothstep(.36, .60, comb));
  vec3 brown = mix(vec3(.060, .046, .032), vec3(.235, .190, .135), smoothstep(.30, .66, smoke));
  brown = mix(brown, vec3(.215, .205, .185), .55 * smoothstep(.46, .64, fbm(a * 1.3 + 160. + w * 2., 7)));
  colour = brown * (.52 + .98 * comb);
  colour = mix(colour, vec3(.200, .072, .020) * (.45 + 1.1 * comb), .60 * ember);
  colour = mix(colour, vec3(.016, .012, .011), .82 * gulf * (1. - .5 * comb));
  float t = 1. - abs(2. * fbm(b * .85 + 200. + w * .9, 7) - .96), t2 = 1. - abs(2. * fbm(b * 1.9 + 230. + w * 1.8, 6) - .96);
  float thread = max(smoothstep(.955, 1., t), .6 * smoothstep(.955, 1., t2)) * smoothstep(.40, .62, fbm(a + 260., 5));
  colour += vec3(.185, .115, .055) * thread * (.4 + comb);
  height = .0042 * smoke + .0030 * comb - .0030 * gulf + .0010 * thread;
}
