// SPDX-License-Identifier: GPL-3.0-or-later
// The Unity Device: a built world. Strands as thick as towers run over it like roots, knot together in places, and between
// them the builders' signs burn orange. `cloud` holds the signs' shapes (a scene gives the planet "lights").
// Places are in metres on the face of a cube around it: +Y is where the Enterprise first comes down over it, +X where she stops.
const float R = 1045000.;
#define TAU 6.2831853
float n2(vec2 u, float k) { return n3(vec3(u, k + .5)); }
float f2(vec2 u, float k, int o) { return fbm(vec3(u, k + .5), o); }
int side;                           // the face: 0 +Y, 1 +X, 2 and up the others
const int NODES = 9;
const vec4 NODE[NODES] = vec4[](    // where strands run together: place, reach, face
  vec4(-2570., 10900., 2900., 0.), vec4(-1150., 8000., 1100., 0.), vec4(4300., 12300., 2100., 0.), vec4(-6900., 21500., 4200., 0.),
  vec4(5650., 32500., 2000., 1.), vec4(8300., 31200., 1300., 1.), vec4(2300., 34600., 1900., 1.), vec4(7600., 20100., 1800., 1.), vec4(3300., 25200., 1700., 1.));
vec2 twice(vec2 d) { return vec2(d.x * d.x - d.y * d.y, 2. * d.x * d.y); }  // a way and its opposite are the same: twice the angle
vec4 flow(vec2 u) {                 // the way a strand runs here, how far from a knot (0: in its middle), how sure the way is
  float a = 15. * n2(u / 7600., 3. + float(side)) + 7. * n2(u / 2300., 13.) + 2.4 * n2(u / 700., 17.), slow = 1.;
  vec2 v = vec2(cos(a), sin(a));
  for (int i = 0; i < NODES; i++) {
    if (int(NODE[i].w) != side) continue;
    vec2 d = u - NODE[i].xy;
    float m = dot(d, d) / (NODE[i].z * NODE[i].z);
    if (m > 6.) continue;
    slow = min(slow, length(d) / 420.);
    d = normalize(d + .01);
    d = normalize(d + .9 * vec2(-d.y, d.x) * (n2(u / 900., 23.) - .5));
    v = mix(v, twice(d), exp(-m * 1.1));
  }
  // elsewhere they knot too, one place in a 9 km square
  vec2 g = u / 9000., j = floor(g);
  vec3 h = h3(vec3(j, 41. + float(side)));
  vec2 d = (g - j - .3 - .4 * h.xy) * 9000.;
  float r = 700. + 550. * h.z, m = dot(d, d) / (r * r);
  if (h.z > .45 && m < 6. && (side > 1 || length(u - vec2(1000., 12000.)) > 26000.)) {
    slow = min(slow, length(d) / 300.);
    v = mix(v, twice(normalize(d + .01)), exp(-m * 1.1));
  }
  float t = atan(v.y, v.x) * .5;
  return vec4(cos(t), sin(t), slow, length(v));
}
// strands w wide and about l long: noise smeared along the way they run. 0 to 1, .5 where they are too fine to see
float strands(vec2 u, float w, float l, float k) {
  if (w < 2.2 * u_texel * R) return .5;
  const int N = 12;
  float s = n2(u / w, k), t = 1., st = l / float(2 * N);
  vec4 at = flow(u);
  for (int e = -1; e < 2; e += 2) {
    vec2 q = u, was = at.xy * float(e);
    float slow = at.z;
    for (int i = 1; i <= N; i++) {
      q += was * st * slow;
      vec4 v = flow(q);
      was = v.xy * (dot(v.xy, was) < 0. ? -1. : 1.);
      slow = v.z;
      float g = 1. - .9 * float(i) / float(N);
      s += g * n2(q / w, k);
      t += g;
    }
  }
  return clamp(.5 + (s / t - .5) * 2.8 * smoothstep(.02, .30, at.w), 0., 1.);
}
// ---- the signs: distances to their lines in metres; r: a sign's size
float line(vec2 p, vec2 a, vec2 b) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0., 1.)); }
vec2 turn(vec2 p, float a) { float c = cos(a), s = sin(a); return vec2(c * p.x - s * p.y, s * p.x + c * p.y); }
vec2 fan(vec2 p, float n) { float a = atan(p.y, p.x), k = TAU / n; a = mod(a + k * .5, k) - k * .5; return length(p) * vec2(cos(a), sin(a)); }
float dots(vec2 p, vec2 a, vec2 b, float gap) {  // a row of short dashes
  vec2 d = normalize(b - a);
  float x = dot(p - a, d), l = length(b - a), i = clamp(floor(x / gap), 0., floor(l / gap) - 1.) + .5;
  return line(p, a + d * (i * gap - gap * .24), a + d * (i * gap + gap * .24));
}
float arc(vec2 p, float r, float open, float a) {  // a ring with a gap `open` wide at the angle a
  float t = abs(mod(atan(p.y, p.x) - a + TAU * 1.5, TAU) - TAU * .5);
  if (t > open) return abs(length(p) - r);
  return length(p - r * vec2(cos(a + (t < 0. ? -open : open)), sin(a + open)));
}
float sign_(vec2 p, float r, int kind) {
  float d = 1e9, m = length(p);
  if (m > r * 1.75) return max(m - r * 1.6, 70.);
  if (kind == 0) {                  // two rings, a tail
    d = min(abs(m - r), abs(m - r * .52) - r * .035);
    d = min(d, line(fan(p, 8.), vec2(r * 1., 0), vec2(r * 1.14, 0)));
    d = min(d, line(p, vec2(r * .75, r * .66), vec2(r * 1.02, r * 1.3)));
    d = min(d, min(abs(length(p - vec2(-.5, -.34) * r) - r * .1), line(p, vec2(-.42, .32) * r, vec2(-.64, .56) * r)));
  } else if (kind == 1) {           // an open ring with legs
    d = arc(p, r, .42, -.9);
    vec2 e = p - vec2(-.66, -.75) * r;
    d = min(d, min(line(e, vec2(0), vec2(-.52, -.13) * r), line(e, vec2(0), vec2(.34, .12) * r)));
    d = min(d, line(p, vec2(-1., .05) * r, vec2(-1.22, .28) * r));
    d = min(d, line(p, vec2(.86, .5) * r, vec2(1.16, .38) * r));
    d = min(d, line(p, vec2(.86, .5) * r, vec2(.93, .16) * r));
    d = min(d, line(p, vec2(-.1, 1.) * r, vec2(-.07, .8) * r));
  } else if (kind == 2) {           // a cog
    d = min(abs(m - r * .62), line(fan(p, 6.), vec2(r * .62, 0), vec2(r, 0)));
  } else if (kind == 3) {           // a broken ring with a post and a star in it
    float a = atan(p.y, p.x);
    d = abs(m - r);
    float g = abs(fract(a / TAU * 13. + .5) - .5) * TAU / 13. * r;
    d = max(d, 10. + r * .02 - g);
    d = min(d, min(line(p, vec2(-.12, .98) * r, vec2(-.02, .38) * r), line(p, vec2(-.02, .38) * r, vec2(.2, .37) * r)));
    d = min(d, line(fan(p - vec2(.52, -.44) * r, 6.), vec2(0), vec2(r * .3, 0)));
  } else if (kind == 4) {           // a flower
    vec2 q = fan(p, 6.);
    d = min(abs(length(q - vec2(r * .62, 0)) - r * .2), abs(m - r * .3));
    d = min(d, line(q, vec2(r * .82, 0), vec2(r, 0)));
  } else if (kind == 5) {           // an angle, dotted along one arm
    d = min(line(p, vec2(-.55, .9) * r, vec2(.35, -.2) * r), dots(p, vec2(.35, -.2) * r, vec2(-.6, -.55) * r, 46.));
    d = min(d, dots(p, vec2(.35, -.38) * r, vec2(-.6, -.73) * r, 46.));
  } else if (kind == 6) {           // two dotted lines
    d = min(dots(p, vec2(-1., -.1) * r, vec2(1., -.1) * r, 52.), dots(p, vec2(-.8, .1) * r, vec2(1., .1) * r, 52.));
    d = min(d, line(p, vec2(-1., -.1) * r, vec2(-1.1, .25) * r));
  } else if (kind == 7) {           // a comb on an arc
    vec2 q = p + vec2(0, r * 1.1);
    float a = atan(q.x, q.y), l = length(q), k = .085;
    d = max(abs(l - r * 1.45), (abs(a) - .62) * l);
    float c = clamp(floor(a / k + .5), -7., 7.) * k;
    d = min(d, line(q, r * 1.45 * vec2(sin(c), cos(c)), r * 1.62 * vec2(sin(c), cos(c))));
  } else if (kind == 8) {           // a bracket with a hand
    vec2 q = abs(p) / r;
    d = min(line(p, vec2(-.7, .7) * r, vec2(-.7, -.7) * r), min(line(p, vec2(-.7, .7) * r, vec2(.5, .7) * r), line(p, vec2(-.7, -.7) * r, vec2(.6, -.7) * r)));
    d = min(d, min(line(p, vec2(-.2, .2) * r, vec2(.3, .2) * r), abs(length(p - vec2(-.2, -.15) * r) - r * .13)));
  } else if (kind == 9) {           // a bent line with a foot
    d = min(line(p, vec2(-1., -.35) * r, vec2(.5, .3) * r), min(line(p, vec2(.5, .3) * r, vec2(.72, -.02) * r), line(p, vec2(-1., -.35) * r, vec2(-1.1, -.8) * r)));
    d = min(d, dots(p, vec2(-.9, -.5) * r, vec2(.4, .06) * r, 60.));
  } else if (kind == 10) {          // a ring with cells
    d = min(abs(m - r * .8), abs(length(fan(p, 3.) - vec2(r * .4, 0)) - r * .16));
    d = min(d, line(p, vec2(0, r * .8), vec2(0, r * 1.2)));
  } else {                          // a lamp
    d = max(abs(p.x), abs(p.y)) - r * .5;
  }
  return d;
}
const int SIGNS = 31;
const vec4 SIGN[SIGNS] = vec4[](    // place, size, turn: as she passes them
  vec4(-1527., 13634., 640., 0.), vec4(550., 8305., 860., 0.), vec4(-2041., 5942., 170., 0.4), vec4(895., 11139., 250., 0.2),
  vec4(2750., 7750., 950., 0.), vec4(-700., 6850., 650., 0.), vec4(1121., 5808., 60., 0.), vec4(-2066., 9506., 60., 0.3),
  vec4(3588., 16267., 800., 0.), vec4(1967., 10529., 420., -1.1), vec4(-3204., 9291., 600., -0.8), vec4(4911., 26624., 660., 0.7),
  vec4(6339., 29991., 500., 1.57), vec4(4498., 33175., 220., 0.), vec4(7041., 31721., 330., 1.57), vec4(7384., 24166., 170., 0.),
  vec4(6732., 21957., 600., 1.8), vec4(3969., 20302., 520., 1.57), vec4(6600., 13220., 230., 1.57), vec4(6490., 4867., 430., 1.2),
  vec4(4440., 14429., 480., 1.57), vec4(2600., 10800., 650., 1.57), vec4(4134., -9140., 560., 1.57), vec4(4619., -5051., 380., 1.57),
  vec4(9340., -5742., 330., 0.), vec4(6350., 17000., 330., 1.57), vec4(3196., 35115., 720., 2.4), vec4(6494., 35589., 150., 0.),
  vec4(4330., 32500., 420., 1.9), vec4(6200., 34300., 420., 1.5), vec4(5300., 34000., 330., 2.4));
const ivec2 WHAT[SIGNS] = ivec2[](  // face, kind
  ivec2(0, 0), ivec2(0, 1), ivec2(0, 2), ivec2(0, 2), ivec2(0, 5), ivec2(0, 9), ivec2(0, 11), ivec2(0, 11), ivec2(0, 3),
  ivec2(0, 6), ivec2(0, 6), ivec2(1, 0), ivec2(1, 3), ivec2(1, 4), ivec2(1, 8), ivec2(1, 2), ivec2(1, 1), ivec2(1, 3),
  ivec2(1, 10), ivec2(1, 1), ivec2(1, 3), ivec2(1, 7), ivec2(1, 0), ivec2(1, 0), ivec2(1, 10), ivec2(1, 10), ivec2(1, 1),
  ivec2(1, 2), ivec2(1, 6), ivec2(1, 6), ivec2(1, 6));
// the lines are rows of lit plates
float tiles(float d, vec2 p) {
  if (u_texel * R > 6.) return d;
  vec2 e = abs(fract(p / 21. + .5) - .5) * 21.;
  return max(d, 2.2 - min(e.x, e.y));
}
float signs(vec2 u) {
  float half_ = 6.5, d = 1e9;
  for (int i = 0; i < SIGNS; i++) {
    if (WHAT[i].x != side) continue;
    vec2 p = u - SIGN[i].xy;
    if (dot(p, p) > SIGN[i].z * SIGN[i].z * 4.4) continue;
    p = turn(vec2(-p.x, p.y), -SIGN[i].w);  // (port is to the left)
    d = min(d, tiles(sign_(p, SIGN[i].z, WHAT[i].y) - half_ * (.85 + .15 * SIGN[i].z / 500.), p));
    if (dot(p, p) < SIGN[i].z * SIGN[i].z * 1.7) return d;
  }
  for (int l = 0; l < 3; l++) {
    float g = l == 0 ? 3700. : l == 1 ? 1650. : 760.;
    vec2 q = turn(u, .6 + 1.1 * float(l)) / g, i = floor(q);
    vec3 h = h3(vec3(i, 7. + float(l * 9 + side))), k = h3(vec3(i, 91. + float(l * 9 + side)));
    if (h.z > (l == 0 ? .30 : l == 1 ? .42 : .26)) continue;
    float r = (l == 0 ? 330. + 380. * k.x : l == 1 ? 90. + 190. * k.x * k.x + 40. : 24. + 90. * k.x * k.x), room = max(.5 - r * 1.35 / g, 0.);
    vec2 p = (q - i - .5 - (h.xy - .5) * 2. * room) * g;
    bool taken = false;             // the ones above come first
    vec2 at = turn((i + .5 + (h.xy - .5) * 2. * room) * g, -.6 - 1.1 * float(l));
    for (int j = 0; j < SIGNS; j++)
      if (WHAT[j].x == side && length(at - SIGN[j].xy) < 1.35 * (SIGN[j].z + r)) { taken = true; break; }
    if (taken) continue;
    int kind = l == 0 ? int(k.y * 10.99) : l == 1 ? int[](2, 4, 10, 6, 9, 7, 1, 8, 5, 3, 0, 6)[int(k.y * 11.99)] : (k.y < .45 ? 11 : k.y < .7 ? 2 : k.y < .85 ? 6 : 9);
    p = turn(p, k.z * TAU);
    d = min(d, tiles(sign_(p, kind == 11 ? 22. : r, kind) - half_ * (l == 0 ? 1. : l == 1 ? .8 : .6), p));
  }
  return d;
}
// what it is made of here: colour, and how rough
vec3 tint(vec2 u, float s, float fine, out float rough) {
  vec3 dark = vec3(.020, .034, .028), blue = vec3(.026, .036, .175), violet = vec3(.100, .045, .360), green = vec3(.030, .085, .046),
       teal = vec3(.020, .105, .115), tan_ = vec3(.200, .120, .074), pale = vec3(.150, .235, .190);
  float w = f2(u / 21000., 61. + float(side), 5), x = f2(u / 5200., 67., 5), y = f2(u / 1700., 71., 4);
  float b = 0., t = 0., g = 0., v = 0., f = 0.;         // how blue, teal, tan, violet, rust red
  if (side == 0) {
    vec2 k = u + 9000. * (vec2(f2(u / 14000., 31., 4), f2(u / 14000., 37., 4)) - .5);
    b = smoothstep(5200., 1200., length((k - vec2(-3900., 10500.)) * vec2(1., .8))) + .55 * smoothstep(.50, .62, w) * smoothstep(12000., 20000., u.y);
    v = .55 * b * smoothstep(.4, .6, x) + 1.2 * smoothstep(1500., 9000., k.x) * smoothstep(19000., 29000., k.y);
    g = smoothstep(-6000., -20000., k.x) * smoothstep(33000., 60000., k.y);
  } else if (side == 1) {
    vec2 k = u + 5000. * (vec2(f2(u / 9000., 31., 4), f2(u / 9000., 37., 4)) - .5);
    b = smoothstep(-19000., -12000., k.y) * smoothstep(5000., 0., k.y);
    t = smoothstep(23500., 28500., k.y);
    f = smoothstep(38000., 43000., k.y) * smoothstep(2500., -7000., k.x - 3900. - .2 * (k.y - 33300.));
    b += smoothstep(39000., 47000., k.y) * (1. - f);
    t *= 1. - .75 * f - .22 * smoothstep(39000., 47000., k.y);
    g = .9 * smoothstep(7000., 13000., k.y) * (1. - t) * smoothstep(.42, .58, x);
  } else {
    b = smoothstep(.50, .60, w);
    v = b * smoothstep(.45, .6, x);
    t = smoothstep(.48, .38, w);
    g = smoothstep(.52, .62, f2(u / 30000., 79., 4)) * (1. - b);
  }
  vec3 c = mix(dark, green, smoothstep(.40, .66, x) * .55);
  c = mix(c, blue, clamp(b, 0., 1.));
  c = mix(c, violet, clamp(v, 0., 1.));
  c = mix(c, mix(green, teal, smoothstep(.36, .56, x * .5 + y * .5)) * 1.7, t);
  float ridge_ = smoothstep(.52, .86, s * .62 + fine * .38);
  c *= .42 + 1.05 * ridge_ + .35 * fine;
  c = mix(c, tan_ * (.6 + .7 * fine), clamp(g, 0., 1.) * ridge_ * .85);
  c = mix(c, pale * (.5 + .6 * fine), t * ridge_ * smoothstep(.45, .62, y) * .8);
  c *= 1. - .35 * f;
  c = mix(c, vec3(.34, .070, .032) * (.35 + .9 * fine), f * smoothstep(.50, .74, s * .45 + fine * .55) * .9);
  c *= .80 + .4 * f2(u / 260., 83., 4);
  rough = .55 + .75 * t + .15 * g;
  return c;
}
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 a = abs(n);
  vec2 u;
  if (a.y >= a.x && a.y >= a.z) { u = n.xz; side = n.y > 0. ? 0 : 2; }
  else if (a.x >= a.z) { u = vec2(-n.y, n.z); side = n.x > 0. ? 1 : 3; }
  else { u = n.xy; side = n.z > 0. ? 4 : 5; }
  u *= R;
  float big = strands(u, 420., 4200., 5.), mid = strands(u, 140., 1500., 7.), small = strands(u, 52., 520., 11.), fine = strands(u, 18., 170., 19.);
  float rough, s = clamp(.30 * big + .42 * mid + .28 * small, 0., 1.);
  s = clamp(.5 + (s - .5) * 1.7, 0., 1.);
  colour = tint(u, s, clamp(.5 + (small + fine - 1.) * .9, 0., 1.), rough);
  float knots = smoothstep(9., 3., u_texel * R) * (.35 + mid);  // the strands are lumpy
  float lay = 150. * big + 105. * smoothstep(.12, .9, mid) + 40. * smoothstep(.1, .9, small) + 11. * fine + knots * (22. * n2(u / 47., 53.) + 9. * n2(u / 17., 59.)) + 60. * (f2(u / 2600., 47., 5) - .5);
  float d = signs(u);
  colour *= mix(.45, 1., smoothstep(0., 45., d));  // the signs lie in dark ground
  height = lay * rough / R;
  cloud = lamp(d / R);
}
