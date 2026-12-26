// SPDX-License-Identifier: GPL-3.0-or-later
// A planet of glowing lava under dark clouds, with banded rings (radius 1 at the origin, rings in the xz plane), and its
// nearly black moon, as in the game's own title film.
// u_progress: the small sun has set by .35, and the moon, passed by then, is gone after .4.
// The camera is placed in planet radii. The engine's own stars show behind it.
const vec3 P = vec3(0), MO = vec3(0.3294, -0.3462, -4.3265);
const float MR = 0.7790;
const vec3 MSUN = vec3(0.7190, 0.4550, 0.5260);  // the light on the moon comes from behind it
// where the small red sun stands in the sky (the light itself comes from u_sun)
const vec3 DISC = vec3(0.5160, -0.5412, 0.6640);
const vec3 RN = vec3(0., 1., 0.);
// The lava: a belt that sags towards the middle of the side seen here (n.z = -1) and climbs to both edges. x: how much of
// it shows, y: how near the point is to it.
vec2 belt(vec3 n, vec3 w) {
  vec3 q = normalize(n + .10 * w);
  float a = atan(q.x, -q.z), s = 1. - exp(-a * a * 1.6), lat = asin(clamp(q.y, -1., 1.));
  float d = (lat - (-.09 + .33 * s)) / (.15 + .19 * s);
  return vec2(exp(-d * d * (d > 0. ? .85 : 1.25)), exp(-d * d * .28));
}
// A net of veins about round, dark islands: 0 in an island's middle, 1 on the veins.
float net(vec3 p) {
  vec3 i = floor(p), f = p - i;
  float a = 9., b = 9.;
  for (int k = 0; k < 27; k++) {
    vec3 c = vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), r = c + h3(i + c + 9.) - f;
    float d = dot(r, r);
    if (d < a) { b = a; a = d; } else b = min(b, d);
  }
  return 1. - smoothstep(.03, .50, sqrt(b) - sqrt(a));
}
vec3 lava(vec3 n) {
  vec3 w = vec3(fbm(n * 4. + 3., 4), fbm(n * 4. + 13., 4), fbm(n * 4. + 23., 4)) - .47;
  vec3 v = vec3(n3(n * 19. + 3.), n3(n * 19. + 31.), n3(n * 19. + 57.)) - .5;
  vec2 m = belt(n, w * 2.2);
  float big = fbm(n * vec3(5., 8., 5.) + w * 2., 4), fine = fbm(n * 34. + 7., 4);
  float veins = m.x > .04 ? max(net(n * 8.5 + w * 2.2 + v * .45), .55 * net(n * 17. + w * 3. + v * .6)) : 0.;
  float hot = m.x * (.10 + 1.05 * veins) + (big - .47) * 1.3 + (fine - .47) * .6 - .14;
  float body = smoothstep(.10, .78, hot);
  // dark clouds with the glow showing through, and a hole in them above the belt's lowest part
  float smoke = fbm(n * vec3(4., 7., 4.) + w * 2. + 41., 5);
  float hole = exp(-dot(n - vec3(.03, .27, -.96), n - vec3(.03, .27, -.96)) * 11.);
  float ember = smoothstep(.44, .70, fbm(n * vec3(6., 8., 6.) + w * 2.5 + 71., 5)) * smoothstep(-.25, .15, n.y) * smoothstep(.95, .35, n.y) * (1. - .9 * hole);
  vec3 c = vec3(.37, .044, .0012) * body + vec3(.08, .016, .0004) * smoothstep(.65, 1.1, hot);
  c += (1. - body) * (vec3(.105, .015, .0012) * m.y * smoothstep(.34, .62, big) * (1. - .8 * hole) + vec3(.085, .0125, .0014) * ember);
  c += (1. - body) * vec3(.0175, .0068, .0042) * smoothstep(.28, .72, smoke) * smoothstep(-.35, .45, n.y) * (1. - .85 * hole);
  return c;
}
float hump(float r, float at, float wide) { float d = (r - at) / wide; return exp(-d * d); }
// the bands by radius, from the inside out: two broad red-brown ones with a tan heart, a thin tan one at each rim
vec4 bands(float r) {
  const vec3 TAN = vec3(.060, .0235, .0036), RED = vec3(.040, .0082, .0009);
  float red = smoothstep(1.86, 1.96, r) * smoothstep(2.33, 2.24, r) + smoothstep(2.38, 2.45, r) * smoothstep(2.61, 2.52, r) + .35 * hump(r, 1.76, .06);
  float light = .85 * hump(r, 1.75, .055) + .95 * hump(r, 2.135, .11) + .10 * hump(r, 2.0, .05) + .80 * hump(r, 2.685, .045);
  float f = n3(vec3(r * 60., 1., 1.)) * .5 + n3(vec3(r * 170., 4., 1.)) * .3 + n3(vec3(r * 420., 9., 1.)) * .2;
  float a = smoothstep(1.66, 1.71, r) * smoothstep(2.785, 2.75, r);
  return vec4((RED * red + TAN * light + vec3(.007, .0014, .0002)) * (.72 + .56 * f), a * (.62 + .36 * min(1., red + light)));
}
float band(float r) { return bands(r).a * .8; }
vec4 rings(vec3 o, vec3 d, out float t) {
  t = -dot(o, RN) / dot(d, RN);
  if (t < 0.) return vec4(0);
  vec3 p = o + d * t;
  float r = length(p);
  if (r < 1.665 || r > 2.786) return vec4(0);
  vec4 b = bands(r);
  float sh = 1.;
  float bb = dot(p, u_sun);
  if (bb < 0.) sh = mix(.30, 1., smoothstep(.62, 1.38, length(p - u_sun * bb)));
  float gr = n3(vec3(p * 160.));
  vec3 c = b.rgb * min(1.1, .55 + 1.3 * abs(d.y)) * (.92 + .16 * gr) * sh;
  return vec4(c * b.a, b.a);
}
// a few worn craters: how their height changes along x, y and z
vec3 dents(vec3 n, float g) {
  vec3 q = n * g, i = floor(q), s = vec3(0.);
  for (int k = 0; k < 27; k++) {
    vec3 c = vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), j = i + c, away = max(max(j - q, q - j - 1.), 0.);
    if (dot(away, away) > .42 || h1(j + 5.) > .45) continue;  // (out of reach, or no crater here)
    vec3 h = h3(j + 17.), v = q - j - h;
    float r = .14 + .26 * h.x * h.y, l = max(length(v), 1e-4), m = l / r, w = (m - 1.) * 4.5;
    s += v / l * ((m < 1. ? 1.2 * m : 0.) - 2.25 * w * exp(-w * w));
  }
  return s;
}
// the moon: broken highlands (1) between smooth plains (0)
float high(vec3 n) {
  float big = fbm(n * 2.3 + 11.3, 5), ragged = fbm(n * 13. + 4., 5);
  float land = exp(-dot(n - vec3(.24, .48, -.84), n - vec3(.24, .48, -.84)) * 8.) + exp(-dot(n - vec3(-.29, .75, -.59), n - vec3(-.29, .75, -.59)) * 13.);
  return smoothstep(.485, .512, big * .55 + (ragged - .47) * .42 + .34 * min(land, 1.) + .075);
}
float hills(vec3 n, float g) { return smoothstep(.40, .72, n3(n * g)) / g; }  // crowded lumps, 1/g across
// The heights of the ground, for its slopes: what changes only slowly (rough) is worked out once for a point,
// and the craters give their slopes themselves.
// the moon: smooth plains between crowded, broken hills
float mh(vec3 n, float rough) {
  vec3 q = n + .012 * (vec3(n3(n * 23.), n3(n * 23. + 7.), n3(n * 23. + 13.)) - .5);
  return rough * (hills(q, 41.) * .55 + hills(q + 3., 73.) * 1.15 + hills(q + 7., 131.) * 1.0) * (.35 + .95 * smoothstep(.35, .60, n3(n * 15. + 2.)));
}
vec3 backdrop(vec2 u, vec3 d) {
  vec3 o = u_eye;
  float px = 2. / (u_size.y * u_zoom);
  vec3 c = vec3(0.);
  cover = 0.;
  float ds = acos(clamp(dot(d, DISC), -1., 1.));
  if (u_progress < .35) cover = smoothstep(.0265, .0235, ds);  // (no star shines through the sun)
  c += (1. - smoothstep(.22, .35, u_progress)) * (vec3(1.6, .25, .012) * smoothstep(.0265, .0235, ds) + vec3(1.2, 1.1, .05) * smoothstep(.0235, .012, ds) + vec3(.50, .075, .01) * .22 * exp(-ds * 34.));
  vec2 hp = sph(o, d, 1.), hm = u_progress < .4 ? sph(o - MO, d, MR) : vec2(-1.);
  if (hm.x > 0.) hp.x = -1.;  // (the moon stands before the planet)
  float tr;
  vec4 rg = rings(o, d, tr);
  if (rg.a > 0. && (hp.x < 0. || tr > hp.x)) {
    c = mix(c, rg.rgb, rg.a);
    cover = rg.a;
  }
  if (hp.x > 0.) {
    cover = 1.;
    vec3 n = normalize(o + d * hp.x);
    float fr = 1. - max(dot(n, -d), 0.);
    c = lava(n) * (1. - .75 * fr * fr * fr);
    c += vec3(.020, .0035, .0008) * fr * fr * (1. - smoothstep(.75, 1., fr));
  } else {
    float b = dot(o, d);
    float m = length(o - d * b);
    c += vec3(1., .12, .01) * (exp(-(m - 1.) * 45.) * .004);
  }
  if (rg.a > 0. && hp.x > 0. && tr < hp.x) c = c * (1. - .42 * rg.a) + rg.rgb * .75;
  if (hm.x > 0.) {
    cover = 1.;
    vec3 n = normalize(o + d * hm.x - MO);
    vec3 a = normalize(cross(n, vec3(0, 1, .01))), b = cross(n, a);
    float e = max(.0012, px * hm.x * .6);
    float r = high(n), rough = .03 + .97 * r, h = mh(n, rough);
    vec3 dd = dents(n, 7.) * .05;
    vec3 nn = normalize(n - (a * ((mh(normalize(n + a * e), rough) - h) / e + dot(dd, a)) + b * ((mh(normalize(n + b * e), rough) - h) / e + dot(dd, b))) *
                                .62 * smoothstep(-.05, .40, dot(n, -d)));
    // smooth, dark ground with a sheen under a light from behind; the highlands are dull and rough
    vec3 v = -d, hv = normalize(MSUN + v);
    float g0 = max(dot(n, hv), 0.);
    float day = smoothstep(.30, 1.02, dot(n, vec3(.20, .93, -.31)));
    vec3 plain = vec3(.034, .034, .0357) * day * day * day * day + vec3(.30, .30, .315) * pow(g0, 60.) + vec3(.045, .045, .048) * pow(g0, 14.);
    vec3 rock = vec3(.016, .0157, .0169) * clamp(1. + 1.7 * (dot(nn, vec3(.20, .93, -.31)) - dot(n, vec3(.20, .93, -.31))), .25, 2.2) * smoothstep(.05, .85, dot(n, vec3(.20, .93, -.31))) * (.55 + .9 * n3(n * 41. + 3.));
    c = mix(plain, rock, r) + vec3(.0012, .0011, .0014);
    // the small sun reddens the edge it stands behind
    float rim = pow(1. - max(dot(n, v), 0.), 14.);
    c += vec3(.75, .15, .015) * rim * smoothstep(.62, .98, dot(n, normalize(DISC - v * dot(DISC, v)))) * (1. - smoothstep(.02, .12, u_progress));
  }
  // out of the comet's flash: a grey veil, whose heart shrinks into the small sun
  float v = smoothstep(.034, .004, u_progress);
  if (v > 0.) {
    float g = ds / mix(.022, .050, v);
    c = mix(c, vec3(.150, .150, .122) * (.85 + .3 * exp(-ds * ds * 5.)), .80 * smoothstep(0., .8, v)) + (vec3(1., .92, .80) * 1.6 * exp(-g * g * 1.5) + vec3(.6, .42, .28) * .35 * exp(-g * 1.1)) * smoothstep(0., .35, v);
    cover = max(cover, smoothstep(0., .75, v));
  }
  return c;
}
