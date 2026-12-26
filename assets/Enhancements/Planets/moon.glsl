// SPDX-License-Identifier: GPL-3.0-or-later
// A grey, airless moon: bright, crowded highlands, dark plains and craters of every size, some with rays.
float crater(vec3 n, float g, float most, inout float rays) {
  vec3 q = n * g, i = floor(q);
  float s = 0.;
  for (int k = 0; k < 27; k++) {
    vec3 j = i + vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), h = h3(j + 17. + u_seed);
    float pick = h1(j + 5.);
    if (pick > most) continue;
    vec3 at = q - j - h;
    float r = .13 + .30 * h.x * h.y, m = length(at) / r;
    if (m > 5.) continue;
    float wall = m < 1. ? max((m * m - 1.) * .95, -.62) : 0.;
    s += r * (wall + .30 * exp(-pow((m - 1.) * 4.5, 2.)) + .10 * exp(-(m - 1.) * 1.6) * step(1., m) + (r > .27 ? .16 * exp(-m * m * 45.) : 0.));
    if (pick < most * .09) rays += smoothstep(5., 1., m) * smoothstep(.45, .85, n3(normalize(at) * 7. + j)) * .8 + exp(-m * m * 1.2);
  }
  return s / g;
}
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 3., 5), fbm(p * 3. + 11., 5), fbm(p * 3. + 23., 5)) - .48;
  float sea = smoothstep(.50, .57, fbm(p * 1.35 + 7. + w * .8, 6));
  float rays = 0.;
  float big = crater(n, 2.6, .45, rays), mid = crater(n + 3., 6.5, .50, rays), small = crater(n + 7., 15., .55, rays), tiny = crater(n + 13., 37., .60, rays),
        dust = crater(n + 19., 90., .60, rays);
  float land = 1. - .75 * sea;
  height = big * .50 * land + mid * .60 * land + small * .65 * (1. - .5 * sea) + tiny * .7 * (1. - .3 * sea) + dust * .7 + .010 * fbm(p * 5. + w, 7) * land +
           .004 * fbm(p * 30., 6);
  float tone = .19 + .13 * fbm(p * 6. + w * 2., 7);
  colour = mix(vec3(1.02, .99, .93), vec3(.97, .98, 1.02), fbm(p * 2. + 31., 4)) * tone * mix(1., .52, sea);
  colour *= .84 + .32 * fbm(p * 45., 6);
  colour += .09 * min(rays, 1.4);
}
