// SPDX-License-Identifier: GPL-3.0-or-later
// The planet under Mertens Station: grey brown under a thick haze, with pale wisps drawn out into long streaks and dark, clear basins.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 1.7, 6), fbm(p * 1.7 + 11., 6), fbm(p * 1.7 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 7. + w * 2., 5), fbm(p * 7. + 31. + w * 2., 5), fbm(p * 7. + 47. + w * 2., 5)) - .48;
  // the streaks: noise drawn out along one direction
  vec3 along = normalize(vec3(-.36, .90, .10));
  vec3 s = p + w * .30 + w2 * .05;
  s -= along * dot(s, along) * .74;
  float bands = fbm(s * 4.2, 8), fine = ridge(s * 7.5 + w2 * 1.1, 7), thread = ridge(s * 21. + w2 * 2.2, 6);
  float broad = fbm(p * 1.8 + 40. + w * .9, 7), basin = smoothstep(.49, .57, fbm(p * 2.3 + 70. + w * 1.5 + w2 * .16, 8));
  float grain = fbm(p * 34. + w2 * 4., 7);
  colour = mix(vec3(.085, .080, .064), vec3(.250, .238, .192), smoothstep(.38, .60, bands * .62 + broad * .38));
  colour = mix(colour, vec3(.060, .062, .070), .66 * basin);
  colour = mix(colour, vec3(.165, .130, .105), .5 * smoothstep(.46, .58, fbm(p * 2.6 + 90. + w, 6)));
  colour *= .72 + .58 * grain;
  float wisp = smoothstep(.40, .64, fine) * (1. - .7 * basin);
  colour = mix(colour, vec3(.380, .368, .300), .40 * wisp + .26 * wisp * smoothstep(.42, .62, thread));
  height = .0018 * broad + .0012 * fine * (1. - basin) + .0006 * grain;
  cloud = .22 * smoothstep(.50, .70, fbm(s * 2.6 + 5. + w * .8, 9));
}
