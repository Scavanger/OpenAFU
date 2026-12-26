// SPDX-License-Identifier: GPL-3.0-or-later
// Horst III: dark brown volcanic plains, long chains of golden broken mountains and pale, branching valleys.
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 2.1, 6), fbm(p * 2.1 + 11., 6), fbm(p * 2.1 + 23., 6)) - .48;
  vec3 w2 = vec3(fbm(p * 9. + w * 2., 5), fbm(p * 9. + 31. + w * 2., 5), fbm(p * 9. + 47. + w * 2., 5)) - .48;
  // the chains follow the lines where a slow noise crosses its middle
  float line = abs(fbm(p * 1.15 + w * .75, 7) - .47), line2 = abs(fbm(p * 1.9 + 50. + w * .8, 7) - .49);
  float here = smoothstep(.36, .56, fbm(p * 1.4 + 90., 4));
  float chain = max(smoothstep(.060, .004, line) * (.35 + .65 * here), .8 * smoothstep(.034, .003, line2) * here);
  float peaks = ridge(p * 13. + w2 * 3.2, 8), rough = ridge(p * 5.5 + w * 2.5, 7), grain = fbm(p * 40. + w2 * 4., 7);
  float veins = ridge(p * 31. + w2 * 5., 7);
  float hot = chain * smoothstep(.20, .46, peaks * (.30 + .55 * fbm(p * 6. + 3., 5) + .75 * veins));
  vec3 plain = mix(vec3(.078, .058, .034), vec3(.155, .112, .062), smoothstep(.33, .64, fbm(p * 3.4 + w * 1.6, 8)));
  plain = mix(plain, vec3(.052, .046, .036), .7 * smoothstep(.52, .66, fbm(p * 4.6 + 70. + w * 2., 7)));
  plain = mix(plain, vec3(.230, .135, .055), .55 * smoothstep(.36, .60, rough) * smoothstep(.45, .62, fbm(p * 2.2 + 15. + w, 5)));
  vec3 gold = mix(vec3(.235, .150, .062), vec3(.500, .370, .190), smoothstep(.30, .62, peaks));
  colour = mix(plain * (.72 + .56 * grain), gold * (.65 + .7 * grain), hot);
  // the pale valleys: where a warped ridge noise peaks
  float v = 1. - abs(2. * fbm(p * 2.4 + 130. + w * 1.7 + w2 * .16, 7) - .96), v2 = 1. - abs(2. * fbm(p * 7. + 150. + w * 3. + w2 * .3, 6) - .96);
  float wet = smoothstep(.44, .60, fbm(p * 1.7 + 160., 5));
  float valley = max(smoothstep(.965, .995, v), .75 * smoothstep(.955, .995, v2) * smoothstep(.80, .95, v)) * wet;
  colour = mix(colour, vec3(.335, .300, .225) * (.75 + .5 * grain), .8 * valley);
  // scattered yellow cones
  vec3 q = n * 16., i = floor(q);
  float cones = 0.;
  for (int k = 0; k < 27; k++) {
    vec3 j = i + vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), h = h3(j + 29. + u_seed);
    if (h1(j + 2.) > .10) continue;
    cones += exp(-pow(length(q - j - h + w2 * .35) / (.05 + .12 * h.x * h.y), 2.));
  }
  colour = mix(colour, vec3(.520, .370, .150), .75 * min(cones, 1.));
  height = .0075 * chain * peaks + .0045 * rough * (.35 + .65 * smoothstep(.4, .6, fbm(p * 2.2 + 15. + w, 5))) + .0016 * grain - .0024 * valley + .0022 * min(cones, 1.);
}
