// SPDX-License-Identifier: GPL-3.0-or-later
// A red planet of rock and fire with banded rings (radius 1 at the origin, rings in the xz plane), and its dark moon.
// u_progress: the small sun has set by .35, and the moon, passed by then, is gone after .4.
// The camera is placed in planet radii. The engine's own stars show behind it.
const vec3 P = vec3(0), MO = vec3(1.3141, -1.2184, -3.6839);
const float MR = 1.30;
const vec3 MSUN = vec3(0.8595, -0.2413, 0.4506);  // the light on the moon comes from behind it
// where the small red sun stands in the sky (the light itself comes from u_sun)
const vec3 DISC = vec3(0.4052, -0.9065, -0.1188);
const vec3 RN = vec3(0., 1., 0.);
// <fires>
const int NF = 23;
const vec4 FC[NF] = vec4[](vec4(-0.274, 0.797, -0.538, 1.000), vec4(-0.501, 0.504, -0.704, 0.950), vec4(-0.508, 0.310, -0.804, 0.950), vec4(-0.444, 0.201, -0.873, 0.550), vec4(-0.346, -0.057, -0.936, 0.700), vec4(-0.694, 0.021, -0.719, 0.600), vec4(-0.842, -0.058, -0.537, 0.750), vec4(-0.826, 0.407, -0.390, 0.800), vec4(-0.849, 0.479, -0.224, 0.750), vec4(-0.890, 0.314, -0.332, 0.900), vec4(-0.729, 0.682, -0.051, 1.000), vec4(-0.528, 0.848, -0.047, 0.550), vec4(-0.246, 0.969, 0.006, 0.400), vec4(-0.943, 0.262, 0.207, 0.400), vec4(-0.848, -0.337, -0.410, 0.340), vec4(-0.662, 0.349, -0.663, 0.500), vec4(-0.633, 0.678, -0.372, 0.400), vec4(-0.310, 0.223, -0.924, 0.300), vec4(-0.975, -0.179, -0.134, 0.200), vec4(-0.927, 0.033, -0.374, 0.550), vec4(0.468, 0.056, -0.882, 0.420), vec4(0.210, 0.543, -0.813, 0.340), vec4(0.079, -0.563, -0.823, 0.220));
const vec4 FD[NF] = vec4[](vec4(-2.113, 3.830, 7.077, 7.411), vec4(-1.500, 7.052, 6.382, 19.359), vec4(-6.128, 9.271, 7.792, 20.220), vec4(-10.936, 9.936, 8.274, 30.497), vec4(-5.939, 4.965, 2.139, 18.514), vec4(-2.606, 1.491, 2.671, 11.096), vec4(-4.751, 6.706, 7.133, 29.242), vec4(-3.073, 5.626, 13.154, 17.251), vec4(1.147, 6.191, 10.111, 20.834), vec4(0.855, 5.266, 3.054, 25.534), vec4(1.629, 1.874, 5.686, 14.543), vec4(-4.233, -2.761, 0.301, 21.538), vec4(-9.820, -2.862, -2.021, 15.242), vec4(0.983, 0.514, 3.197, 8.932), vec4(-1.658, 1.533, 2.332, 7.559), vec4(-3.873, 5.564, 7.072, 62.939), vec4(10.833, 14.235, 8.751, 26.762), vec4(-4.957, 1.599, 2.201, 16.727), vec4(-1.179, 2.631, 6.197, 12.065), vec4(-5.159, 7.033, 14.311, 32.201), vec4(-7.826, 3.871, -3.599, 9.300), vec4(-6.489, 3.015, 0.553, 5.558), vec4(-3.630, 2.107, -1.632, 6.556));
// </fires>
// deep red fires in the dark, where the show's planet has them: lakes with torn shores under a broken crust, thin
// glowing cracks round them, and a dark ground whose lumps catch the light of the nearest fires
// x: how near the fires are, y: the same, much wider
vec2 fires(vec3 p) {
  vec2 f = vec2(0);
  for (int i = 0; i < NF; i++) {
    vec3 v = p - FC[i].xyz;
    if (dot(v, v) > .5) continue;
    float a = dot(v, FD[i].xyz), b = dot(v, normalize(cross(FC[i].xyz, FD[i].xyz))) * FD[i].w;
    float k = a * a + b * b;
    f += FC[i].w * vec2(exp(-k * 1.25), exp(-k * .28));
  }
  return f;
}
// lines where two plates of crust meet: 1 in the middle of a crack, w wide (in noise units)
float crack(vec3 p, float w) { return smoothstep(w, w * .25, abs(n3(p) - .5)); }
// px: a pixel on the ground
vec3 lava(vec3 n, float px) {
  vec3 w = vec3(fbm(n * 5. + 3., 4), fbm(n * 5. + 13., 4), fbm(n * 5. + 23., 4)) - .47;
  vec2 fw = fires(n + .16 * w);
  float f = fw.x, wide = fw.y;
  vec3 q = n + .035 * w;
  float fine = fbm(n * 21. + w * 4., 5), mid = fbm(n * 8. + w * 2. + 31., 4);
  float heat = f * (.30 + 1.45 * fine) + .3 * (mid - .47);
  float lake = smoothstep(.40, .56, heat), shore = smoothstep(.20, .46, f * (.25 + 1.6 * mid) * (.25 + 1.6 * fine));
  // plates of crust adrift on the lakes, hot along their edges
  vec3 jag = .030 * (vec3(n3(n * 61.), n3(n * 61. + 7.), n3(n * 61. + 13.)) - .5);
  vec3 u = (q + jag) * vec3(1., 1.25, 1.);
  float soft_ = clamp(px * 90., 0., .12);
  float seams = max(crack(u * 34., .055 + soft_), .75 * crack(u * 71. + 9., .075 + soft_));
  float plate = smoothstep(.47, .60, n3(u * 27. + 4.) * .6 + n3(u * 60. + 2.) * .4) * smoothstep(1.05, .55, heat);
  float melt = lake * (1. - .80 * plate * (1. - seams));
  float hot = smoothstep(.62, 1.10, heat + .20 * (n3(u * 95.) - .5)) * (1. - .7 * plate);
  // cracks through the ground, longer and thinner than the lakes
  float veins = 0., near = smoothstep(.25, .85, wide) * smoothstep(.46, .62, n3(n * 13. + 9.));
  if (near > 0.) {
    vec3 c = n * 15. + 1.1 * w + 40. + 9. * jag;
    veins = near * max(crack(c, .022 + soft_ * .5), .6 * crack(c * 2.3 + 20., .034 + soft_ * .7));
  }
  float sp = smoothstep(.68, .84, n3(n * vec3(118., 136., 118.) + w * 5.)) * smoothstep(.22, .60, wide) * smoothstep(.47, .60, n3(n * 19. + 9.));
  float ash = .35 + 1.3 * fbm(u * 46. + 3., 3) * (.4 + 1.2 * mid);
  return vec3(.42, .006, .010) * shore * (.30 + .75 * ash) * .62 * (1. - .8 * lake) + vec3(1., .022, .024) * melt * 1.05 +
         vec3(.60, .10, .02) * hot * .80 + vec3(1., .030, .018) * max(veins * .85, sp * .60) * (1. - lake) +
         vec3(.16, .003, .004) * wide * ash * (.2 + 1.2 * mid) * .42 +
         vec3(.085, .0025, .002) * smoothstep(.42, .75, fbm(n * vec3(2.2, 4.4, 2.2) + 71., 4)) * ash * .75 +
         vec3(.004, .0003, .0004);
}
float seg(float r, float a, float b) { return smoothstep(a - .006, a + .006, r) * smoothstep(b + .006, b - .006, r); }
// the bands, read off the frame at 28 s, from the inside out
vec4 bands(float r) {
  const vec3 L = vec3(.150, .112, .145), P = vec3(.165, .092, .090), O = vec3(.215, .066, .012),
             B = vec3(.120, .036, .014);
  vec4 c = vec4(0);
  c += vec4(mix(L, vec3(.26, .19, .19), smoothstep(1.47, 1.50, r) * smoothstep(1.56, 1.52, r) * .7), 1.) *
       seg(r, 1.42, 1.574);
  c += vec4(mix(P, O, smoothstep(1.67, 1.69, r)), 1.) * seg(r, 1.63, 1.72);
  c += vec4(mix(O, B, smoothstep(.012, .0, abs(r - 1.835)) * .55), 1.) * seg(r, 1.765, 1.91);
  c += vec4(mix(P, L, .35), 1.) * seg(r, 1.91, 2.04);
  c += vec4(B * .35, 1.) * seg(r, 2.04, 2.066);
  c += vec4(mix(B * 1.25, mix(O, B, .35), .5 + .5 * sin((r - 2.066) * 52.)), 1.) * seg(r, 2.066, 2.225);
  c += vec4(P * vec3(.95, .85, .8), 1.) * seg(r, 2.31, 2.438);
  c += vec4(B * .5, 1.) * seg(r, 2.438, 2.462);
  c += vec4(mix(P, L, smoothstep(2.46, 2.52, r)), 1.) * seg(r, 2.462, 2.62);
  float f = n3(vec3(r * 60., 1., 1.)) * .5 + n3(vec3(r * 170., 4., 1.)) * .3 + n3(vec3(r * 420., 9., 1.)) * .2;
  c.rgb *= .66 + .68 * f;
  return c;
}
float band(float r) { return bands(r).a * .8; }
vec4 rings(vec3 o, vec3 d, out float t) {
  t = -dot(o, RN) / dot(d, RN);
  if (t < 0.) return vec4(0);
  vec3 p = o + d * t;
  float r = length(p);
  if (r < 1.4 || r > 2.64) return vec4(0);
  vec4 b = bands(r);
  float sh = 1.;
  float bb = dot(p, u_sun);
  if (bb < 0.) sh = mix(.62, 1., smoothstep(.93, 1.10, length(p - u_sun * bb)));
  float gr = n3(vec3(p * 160.));
  vec3 c = b.rgb * min(1.1, .26 + 1.75 * abs(d.y)) * (.92 + .16 * gr) * sh * (.80 + .35 * smoothstep(-2.6, 2.6, -p.x));
  return vec4(c * b.a, b.a);
}
float dents(vec3 n, float g) {  // a few worn craters
  vec3 q = n * g, i = floor(q);
  float s = 0.;
  for (int k = 0; k < 27; k++) {
    vec3 j = i + vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), h = h3(j + 17.);
    if (h1(j + 5.) > .45) continue;
    float r = .14 + .26 * h.x * h.y, m = length(q - j - h) / r;
    s += r * (m < 1. ? (m * m - 1.) * .6 : 0.) + r * .25 * exp(-pow((m - 1.) * 4.5, 2.));
  }
  return s / g;
}
// <plains>
const int NP = 7;
const vec4 PLAIN[NP] = vec4[](vec4(-0.190, 0.848, -0.495, 0.127), vec4(-0.107, 0.569, -0.816, 0.240), vec4(-0.748, 0.586, -0.312, 0.208), vec4(-0.431, 0.737, -0.521, 0.082), vec4(-0.586, 0.783, -0.207, 0.105), vec4(0.228, 0.757, -0.612, 0.095), vec4(-0.206, 0.978, -0.019, 0.123));
// </plains>
float high(vec3 n) {  // the moon's rough country, 0 on the plains
  float f = .30 + .70 * smoothstep(.28, .62, fbm(n * 5.2 + 4., 5));
  float ed = .62 + .95 * fbm(n * 9. + 9., 5);
  for (int i = 0; i < NP; i++) f *= smoothstep(.45, 1.25, length(n - PLAIN[i].xyz) / (PLAIN[i].w * ed));
  return f;
}
float hills(vec3 n, float g) { return smoothstep(.40, .72, n3(n * g)) / g; }  // crowded lumps, 1/g across
// the moon: smooth plains between crowded, broken hills
float mh(vec3 n) {
  float r = high(n);
  vec3 q = n + .012 * (vec3(n3(n * 23.), n3(n * 23. + 7.), n3(n * 23. + 13.)) - .5);
  return (.03 + .97 * r) * (hills(q, 41.) * .55 + hills(q + 3., 73.) * 1.15 + hills(q + 7., 131.) * 1.0) * (.35 + .95 * smoothstep(.35, .60, n3(n * 15. + 2.))) + .0022 * fbm(n * 9., 4) +
         dents(n, 7.) * .05;
}
// the planet's lit side: the same, finer, with small craters
float rug(vec3 n) {
  vec3 q = n + .010 * (vec3(n3(n * 23.), n3(n * 23. + 7.), n3(n * 23. + 13.)) - .5);
  float r = smoothstep(.36, .60, fbm(n * 3.1 + 5., 4));
  return (.25 + .75 * r) * (hills(q, 33.) * .45 + hills(q + 3., 58.) * .8 + hills(q + 7., 104.) * .9) + .0025 * fbm(n * 9., 5) +
         dents(n, 11.) * .22 + dents(n + 5., 23.) * .28;
}
// the planet's ground, t away along d
vec3 planet(vec3 o, vec3 d, float t, float px) {
  vec3 n = normalize(o + d * t);
  vec3 a = normalize(cross(n, vec3(0, 1, .01))), b = cross(n, a);
  float e = max(.0016, px * t * .7);
  float g0 = dot(n, u_sun);
  vec3 nn = n;
  if (g0 > -.06) {  // (no sunlight shows the relief of the night side)
    float h = rug(n);
    nn = normalize(n - (a * (rug(normalize(n + a * e)) - h) + b * (rug(normalize(n + b * e)) - h)) / e * .8 * smoothstep(-.05, .40, dot(n, -d)));
  }
  float l = max(dot(nn, u_sun), 0.) * smoothstep(-.06, .30, g0);
  float rs = 1.;
  float den = dot(u_sun, RN), k = -dot(n, RN) / den;
  if (k > 0.) rs = 1. - .45 * band(length(n + u_sun * k));
  float fr = 1. - max(dot(n, -d), 0.);
  // the night side's lumps: the red ground is brighter on one side of each, as if the fires lit it
  float glow = 1.;
  if (g0 < .5) {
    vec3 at = n * 30. + 2.2 * n3(n * 11.), to = .22 * normalize(cross(n, vec3(.35, 1., .2)));
    glow = clamp(1. + 1.9 * (fbm(at, 4) - fbm(at + to, 4)) / .22 * .42, .35, 1.8);
  }
  vec3 rock = mix(vec3(.44, .034, .022), vec3(.60, .110, .062), smoothstep(.30, .62, fbm(n * 3.1 + 2., 5)));
  vec3 c = rock * pow(l, 1.35) * .95 * rs * (1. - .6 * fr * fr) +
      lava(n, e) * glow * mix(1., .55, smoothstep(-.1, .6, g0)) * (1. - .55 * fr * fr * fr);
  c += vec3(.5, .006, .006) * pow(fr, 4.) * .04 * smoothstep(-.8, .4, g0);
  return c;
}
// the moon's, px: a pixel at distance 1
vec3 moon(vec3 o, vec3 d, float t, float px) {
  vec3 n = normalize(o + d * t - MO);
  vec3 a = normalize(cross(n, vec3(0, 1, .01))), b = cross(n, a);
  float e = max(.0012, px * t * .6);
  float h = mh(n);
  vec3 nn = normalize(n - (a * (mh(normalize(n + a * e)) - h) + b * (mh(normalize(n + b * e)) - h)) / e * .62 * smoothstep(-.05, .40, dot(n, -d)));
  // dim, bluish light from the camera's side shows its relief; the sun only catches its far edge
  vec3 L = normalize(MSUN - d * 1.5 * dot(MSUN, d));
  float r = high(n), l = max(dot(nn, L), 0.), flat_ = max(dot(n, L), 0.);
  float sun = smoothstep(.0, .30, dot(normalize(n + .35 * nn), MSUN)) * smoothstep(-.02, .12, dot(n, MSUN));
  vec3 al = mix(vec3(.046, .046, .076), vec3(.040, .033, .046), r * .75);
  al = mix(al, vec3(.050, .036, .040), .6 * smoothstep(.50, .66, fbm(n * 3.4 + 40., 4))) * mix(1., .70 + .6 * n3(n * 41. + 3.), r) * mix(1., .80, r * smoothstep(.40, .64, fbm(n * 8. + 61., 4)));
  vec3 c = al * (.52 + .22 * flat_) * clamp(1. + 1.35 * (l - flat_), .34, 1.8) * (1. - .35 * pow(1. - max(dot(n, -d), 0.), 3.)) +
      vec3(1.1, 1.15, 1.4) * sun;
  return c;
}
// The moon fills half the picture and is slow to paint: it goes into a layer, a little beyond its round edge (there with
// what is seen right at it), and the edge is cut sharp afterwards.
vec4 soft(vec2 u, vec3 d) {
  vec3 o = u_eye - MO;
  float b = dot(o, d), m = length(o - d * b);
  if (u_progress >= .4 || b > 0. || m > MR - 12. * b / (u_size.y * u_zoom)) return vec4(0);
  return vec4(moon(u_eye, d, m < MR ? sph(o, d, MR).x : -b, 2. / (u_whole.y * u_zoom)), 1.);
}
vec3 backdrop(vec2 u, vec3 d) {
  vec3 o = u_eye;
  float px = 2. / (u_size.y * u_zoom);
  vec3 c = vec3(0.);
  cover = 0.;
  float ds = acos(clamp(dot(d, DISC), -1., 1.));
  c += (1. - smoothstep(.22, .35, u_progress)) * (vec3(1., .075, .045) * (1.25 * smoothstep(.057, .044, ds) + .35 * exp(-ds * 26.)) + vec3(.8, .32, .12) * smoothstep(.040, .0, ds));
  vec2 hp = sph(o, d, 1.), hm = sph(o - MO, d, MR);
  bool behind = hm.x > 0. && u_progress < .4;  // the moon
  float tr;
  vec4 rg = rings(o, d, tr);
  if (rg.a > 0. && (hp.x < 0. || tr > hp.x)) {
    c = mix(c, rg.rgb, rg.a);
    cover = rg.a;
  }
  if (hp.x > 0.) {
    cover = 1.;
    if (!behind) c = planet(o, d, hp.x, px);
  } else {
    float b = dot(o, d);
    float m = length(o - d * b);
    c += vec3(1., .03, .02) * (exp(-(m - 1.) * 45.) * .006);
  }
  if (rg.a > 0. && hp.x > 0. && tr < hp.x) c = c * (1. - .42 * rg.a) + rg.rgb * .75;
  if (behind) {
    cover = 1.;
    float day = smoothstep(-.08, -.03, dot(normalize(o + d * hm.x - MO), MSUN));  // (the sunlit edge has the finest lines)
    c = day < 1. ? soft_layer().rgb : vec3(0);
    if (day > 0.) c = mix(c, moon(o, d, hm.x, px), day);
  }
  // out of the comet's flash: a violet veil, whose heart shrinks into the small sun; begins as galaxy.glsl ends
  float v = smoothstep(.082, .004, u_progress);
  if (v > 0.) {
    vec3 s = DISC * u_view;
    float r = length(u - s.xy / max(s.z, .1) * u_zoom), g = r / mix(.12, .3062, v);
    c = mix(c, vec3(.26, .13, .60) * (.45 + .75 * exp(-r * r * .87)), mix(.92, 1., smoothstep(.6, 1., v)) * smoothstep(0., .75, v)) + (vec3(1., .80, 1.) * 2.5 * exp(-g * g * 1.5) + vec3(.7, .22, .75) * .5 * exp(-g * .9186)) * smoothstep(0., .35, v);
    cover = max(cover, smoothstep(0., .75, v));
  }
  return c;
}
