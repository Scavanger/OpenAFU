// SPDX-License-Identifier: GPL-3.0-or-later
// Allanor: a green, windless world of soft, lumpy ground under a dust of the same colour, with worn craters.
float dish(vec3 n, float g, float most) {  // worn craters, one at most in a cell of 1/g
  vec3 q = n * g, i = floor(q);
  float s = 0.;
  for (int k = 0; k < 27; k++) {
    vec3 j = i + vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), h = h3(j + 17. + u_seed);
    if (h1(j + 5.) > most) continue;
    float r = .16 + .30 * h.x * h.y, m = length(q - j - h) / r;
    s += r * (m < 1. ? (m * m - 1.) * .55 : 0.) + r * .22 * exp(-pow((m - 1.) * 4., 2.));
  }
  return s / g;
}
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 2.3, 5), fbm(p * 2.3 + 11., 5), fbm(p * 2.3 + 23., 5)) - .48;
  float broad = fbm(p * 1.7 + w * .9, 6), lumps = fbm(p * 7. + w * 2.2, 8), fine = fbm(p * 34. + w * 5., 7);
  float rugged = smoothstep(.40, .62, fbm(p * 2.9 + 40. + w, 5));  // where the ground is broken
  float worn = ridge(p * 9. + w * 2.5, 6);
  height = .013 * lumps + .0085 * rugged * worn + .0030 * fine * (.4 + rugged) + .22 * dish(n, 5., .16) + .26 * dish(n + 3., 13., .22) +
           .30 * dish(n + 7., 31., .30);
  vec3 green = mix(vec3(.090, .235, .088), vec3(.170, .375, .150), smoothstep(.34, .62, broad));
  vec3 dark = vec3(.050, .120, .055), dry = vec3(.215, .340, .140);
  colour = mix(green, dry, .65 * smoothstep(.50, .66, fbm(p * 3.1 + 60. + w * 1.4, 6)));
  colour = mix(colour, dark, .80 * smoothstep(.53, .68, fbm(p * 4.2 + 80. + w * 1.8, 7)));
  colour *= .72 + .56 * lumps;
  colour *= .86 + .28 * fine;
}
