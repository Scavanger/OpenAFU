// SPDX-License-Identifier: GPL-3.0-or-later
// Cymkoe: grey-brown highlands with pale veins, cold blue-grey lowlands and patchy, dirty cloud.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 1.8, 6), fbm(p * 1.8 + 11., 6), fbm(p * 1.8 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 8. + w * 2., 5), fbm(p * 8. + 31. + w * 2., 5), fbm(p * 8. + 47. + w * 2., 5)) - .48;
  float lay = fbm(p * 1.5 + w * 1.3 + w2 * .10, 9), up = smoothstep(.455, .535, lay);
  float rough = ridge(p * 7. + w2 * 2.4, 8), grain = fbm(p * 34. + w2 * 4., 7);
  vec3 low = mix(vec3(.040, .048, .062), vec3(.088, .102, .118), smoothstep(.34, .62, fbm(p * 4. + 20. + w * 2., 8)));
  vec3 high = mix(vec3(.150, .132, .092), vec3(.300, .262, .180), smoothstep(.34, .64, fbm(p * 3.3 + 40. + w * 1.8, 8)));
  high = mix(high, vec3(.205, .205, .180), .6 * smoothstep(.48, .62, fbm(p * 2.6 + 55. + w, 6)));
  colour = mix(low, high * (.70 + .7 * rough), up) * (.74 + .52 * grain);
  float v = 1. - abs(2. * fbm(p * 3.1 + 130. + w * 1.9 + w2 * .22, 8) - .96);
  colour = mix(colour, vec3(.370, .340, .255), .42 * smoothstep(.95, .998, v) * up);
  height = .0060 * smoothstep(.44, .60, lay) + .0052 * rough * up + .0016 * grain + .0010 * rough;
  vec3 c = p * vec3(2.6, 3.6, 2.6) + w * 2.6 + 5.;
  float veil = fbm(c + 1.6 * (vec3(fbm(c * 1.6, 5), fbm(c * 1.6 + 9., 5), fbm(c * 1.6 + 19., 5)) - .48), 9);
  cloud = .62 * smoothstep(.49, .72, veil) * (.35 + 1.2 * fbm(p * 21. + w2 * 6., 7));
}
