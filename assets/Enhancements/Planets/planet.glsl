// SPDX-License-Identifier: GPL-3.0-or-later
// Any other planet: rock and dust in shades of grey, for a scene to colour ("colour" tints it, "seed" makes another one).
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 1.9, 6), fbm(p * 1.9 + 11., 6), fbm(p * 1.9 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 8. + w * 2., 5), fbm(p * 8. + 31. + w * 2., 5), fbm(p * 8. + 47. + w * 2., 5)) - .48;
  float lay = fbm(p * 1.6 + w * 1.4 + w2 * .1, 9), rough = ridge(p * 6.5 + w2 * 2.4, 8), grain = fbm(p * 34. + w2 * 4., 7);
  float up = smoothstep(.45, .58, lay);
  colour = vec3(mix(.20, .46, up)) * (.62 + .62 * fbm(p * 4. + 20. + w * 2., 8) + .30 * rough * up) * (.76 + .48 * grain);
  colour *= mix(vec3(1.), vec3(1.12, .97, .84), smoothstep(.40, .62, fbm(p * 2.3 + 60. + w, 6)));
  height = .0062 * up * (.5 + rough) + .0022 * rough + .0018 * grain;
  vec3 c = p * vec3(2.2, 4.2, 2.2) + w * 2.8 + 5.;
  cloud = .45 * smoothstep(.54, .76, fbm(c + 1.5 * (vec3(fbm(c * 1.6, 5), fbm(c * 1.6 + 9., 5), fbm(c * 1.6 + 19., 5)) - .48), 9));
}
