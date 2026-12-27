// SPDX-License-Identifier: GPL-3.0-or-later
// A galaxy seen low over its disc: banks of cloud round a blazing heart (the origin, disc in the xz plane),
// and a comet that flies past from the upper right and away to the heart as u_progress runs from 0 to 1.
// The comet is one solid thing: its head at the point of one straight cone of gas, moving at one steady velocity (its tail
// does not point back along its way, as with real comets). The camera drifts into the cone: a beam at first, the tail opens
// to a wide see-through fan, its edges sweep past, and then its gas is all around. All of that is perspective.
vec3 sparkle(vec3 d, float px) {
  vec3 c = vec3(0);
  for (int l = 0; l < 2; l++) {
    float g = 38. * pow(1.8, float(l));
    vec3 q = d * g;
    for (int k = 0; k < 8; k++) {
      vec3 o = vec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
      vec3 j = floor(q - .5) + o;
      if (h1(j + 9. + float(l) * 31.) > .066) continue;
      vec3 s = normalize(j + h3(j + float(l) * 71.));
      float b = .10 + 1.3 * pow(h1(j + 3.), 5.);
      vec3 e = (d - s) * u_view;
      float r = length(e);
      float x = abs(e.x), y = abs(e.y);
      float w = px * (.8 + .6 * sqrt(b));
      c += vec3(1., .96, .93) * b *
           (exp(-r * r / (w * w)) + .55 * exp(-(x * x + y * y * .03) / (w * w * .35)) * exp(-y / (px * 3.2)) +
            .40 * exp(-(y * y + x * x * .03) / (w * w * .35)) * exp(-x / (px * 2.4)));
    }
  }
  return c;
}
vec3 heart_at() { return (vec3(.09, .15, 0) - u_eye) * u_view; }  // from the camera
const vec3 AXIS = vec3(-0.13016, 0.32094, -0.93812);  // from the head along the tail
const float OPEN = 0.1429;  // the tail's radius at distance 1 from the head
vec3 head_at() { return (vec3(-0.58160, 1.09280, -2.19420) + vec3(0.34687, -0.73083, 1.55987) * u_progress - u_eye) * u_view; }  // from the camera
mat2 turn(float a) { return mat2(cos(a), sin(a), -sin(a), cos(a)); }
// the disc: banks of cloud in a thin slab, wound only loosely round the heart, which lights them from the middle
const float THICK = 0.108, GRAIN = .045;
// a place in the noise: drawn out along the ring by the last measure, a little askew, so that the rings are open spirals
vec3 ring(vec3 p, float r, float draw) {
  vec2 q = turn(.45 * log(r + .16) - u_progress * .05) * p.xz;
  return vec3(q * .8, r * draw + p.y * 2.4);
}
// soft streaks: octaves finer than the picture fade out (fw: noise cells to a pixel)
float strands(vec3 p, float fw, int o) {
  float a = .52, s = 0.;
  for (int i = 0; i < o; i++) {
    float k = smoothstep(.62, .22, fw);
    s += a * (k > 0. ? mix(.5, n3(p), k) : .5);
    p = Q * p * 2.05; fw *= 2.05; a *= .5;
  }
  return s;
}
// puffs: the folds of the noise make round heads with creases between them; octaves finer than the picture fade out (px: a pixel here)
float puffs(vec3 p, float px, int o) {
  float a = .56, s = 0., f = 1.;
  for (int i = 0; i < o; i++) {
    float k = smoothstep(.55, .18, px * f), n = k > 0. ? n3(p) : .5;
    s += a * mix(.42, abs(2. * n - 1.) * 1.35, k);
    p = Q * p * 2.13; f *= 2.13; a *= .50;
  }
  return s;
}
// the colours, muted: a brownish rose round the heart, then grey mauve, then slate
vec3 tint(float R, float bank) {
  vec3 c = mix(vec3(.160, .108, .125), mix(vec3(.120, .140, .185), vec3(.125, .148, .250), bank), smoothstep(1.35, 2.2, R));
  c = mix(vec3(.215, .095, .084), c, smoothstep(.95, 1.75, R));
  return mix(vec3(.50, .215, .135), c, smoothstep(.35, .95, R));
}
// the calm disc: close, soft bands round the heart, a little broken; coarser and rougher farther out
vec3 bands(vec3 p, float r, float loose) {
  float a = .30 * log(r + .2) - u_progress * .05;
  vec2 q = normalize(turn(a) * p.xz + 1e-5) * (.55 + .5 * r);
  float rr = r + .05 * (n3(vec3(p.xz * 1.6, 5.)) - .5) + .016 * loose * (n3(vec3(p.xz * 7., 9.)) - .5), z = rr * mix(23., 15., loose), fw = min(fwidth(z), .5);
  float f = strands(vec3(q * 2.2, z), fw, 4), g = strands(vec3(q * 6. + 4., z * 2.6), fw * 2.6, 3);
  float m = mix(.95 + 1.5 * (f - .47) + 1.1 * (g - .44), .72 + 2.6 * (f - .47) + 3.4 * (g - .44), loose);
  float knot = exp(-dot(p.xz - vec2(.76, -1.20), p.xz - vec2(.76, -1.20)) * 55.);
  return tint(r + .12 * (f - .5), .5) * max(m + knot * 1.3, .20);
}
// the banks grow taller outward
float rise(vec3 p) { return mix(0.54, 1., smoothstep(.9, 2.1, length(p.xz))); }
// the same noise makes rings and puffs: near the heart it is drawn out along the circle and close across it, farther out it is round
vec3 heap(vec3 p, float r) {
  float o = smoothstep(.75, 1.9, r);
  vec2 q = turn(mix(.12, .45, o) * log(r + .16) - u_progress * .05) * p.xz;
  float across = 2.25 * r - 1.7 * .16 * log(1. + exp(-(r - 1.35) / .16));
  return vec3(q * mix(.30, .85, o), across + p.y * 1.6);
}
// the large shapes at p (0 a gap, 1 a thick bank)
float banks(inout vec3 p, out float r) {
  for (int i = 0; i < 2; i++) {   // two slow eddies
    vec2 c = i == 0 ? vec2(.76, -1.20) : vec2(-1.15, -1.25), v = p.xz - c;
    p.xz = c + turn((i == 0 ? .85 : .5) * exp(-dot(v, v) * (i == 0 ? 17. : 40.))) * v;
  }
  r = length(p.xz);
  float b = smoothstep(.30, .72, n3(ring(p, r, 4.6) * 1.35 + 3.) * .55 + n3(ring(p, r, 2.6) * 4.1 + 8.) * .45);
  return mix(.56, .22 + .78 * b, smoothstep(.8, 1.7, r));   // (no gaps among the rings)
}
// how much cloud there is at p, in a bank as thick as this
float cloud(vec3 p, float r, float bank, float px, int o) {
  float h = p.y / (THICK * mix(.30, 1., bank) * rise(p)), base = bank * .62 - .40 - .70 * h * h;
  if (base < -.95) return 0.;
  return clamp((puffs(heap(p, r) * 7.2 + 7., px * 18.7, o) + base) * 1.6, 0., 1.);
}
vec4 soft(vec2 u, vec3 d) {
  float ta = (THICK - u_eye.y) / d.y, tb = (-THICK - u_eye.y) / d.y;
  if (d.y >= -.004 || tb <= 0.) return vec4(0, 0, 0, 1);
  const int M = 18;
  // four neighbours take their steps a quarter apart, and clouds() averages them: smooth, at four times the steps
  ivec2 n4 = ivec2(gl_FragCoord.xy) & 1;
  float jit = float((n4.x ^ n4.y) * 2 + n4.y) * .25 + .125;
  // no higher than the clouds get along this way (they are tallest at one of its ends)
  float tall = max(rise(u_eye + d * ta), rise(u_eye + d * tb)), mid = -u_eye.y / d.y;
  ta = max(mix(mid, ta, tall), 0.); tb = min(mix(mid, tb, tall), ta + 1.5);
  float dt = (tb - ta) / float(M), see = 1., pix = 1. / (u_zoom * min(u_size.y, 1080.) * .5);
  vec3 c = vec3(0);
  for (int i = 0; i < M && see > .04; i++) {
    float t = ta + (float(i) + jit) * dt, px = max(t * pix, dt * GRAIN), r;
    vec3 p = u_eye + d * t;
    float edge = smoothstep(3.6, 1.9, length(p.xz * vec2(1., .92) + vec2(-.05, .1)));
    if (edge <= .01) continue;
    float bank = banks(p, r), den = cloud(p, r, bank, px, 4) * edge;
    if (den < .01) continue;
    // light: from the heart, over the banks between, and a faint one from the sky above
    vec3 to = normalize(vec3(0, .55, 0) - p), pa = p + to * .028, pb = p + to * .075;
    float block = cloud(pa, length(pa.xz), bank, px, 2) + .7 * cloud(pb, length(pb.xz), bank, px, 1);
    float lit = exp(-block * 2.5), top = smoothstep(-.8, .9, p.y / (THICK * mix(.30, 1., bank) * rise(p)));
    float R = r + .35 * (bank - .5);
    vec3 e = tint(R, bank) * (lit * mix(1.20, 1.12, smoothstep(1.2, 2.6, r)) + .03 + .06 * top);
    float a = 1. - exp(-den * dt * 20.);
    c += see * a * e;
    see *= 1. - a;
  }
  // under and within them, the calm disc
  vec3 p = u_eye - d * u_eye.y / d.y;
  float r, loose, edge = smoothstep(3.5, 1.7, length(p.xz * vec2(1., .92) + vec2(-.05, .1)));
  banks(p, r);
  loose = smoothstep(.95, 1.9, r);
  c += see * bands(p, r, loose) * edge * mix(.40, 0.3, loose);
  return vec4(c * mix(1., .30, smoothstep(.1, 1.9, p.z)) * mix(1., .55, smoothstep(1.0, 2.6, p.x)) * .92, 1.);
}
// the comet's tail: a cone of clear gas, pink within and blue at its skin
vec4 wide(vec2 u, vec3 d) {
  vec3 H = head_at(), ax = AXIS * u_view, ex = normalize(cross(ax, vec3(.1, 1., .2) * u_view)), ey = cross(ax, ex), rd = normalize(vec3(u / u_zoom, 1.));
  float k2 = 1. + OPEN * OPEN;
  // where the ray is inside the cone
  vec3 co = -H + ax * .020;
  float da = dot(rd, ax), ca = dot(co, ax), A = 1. - k2 * da * da, B = dot(rd, co) - k2 * da * ca,
        C = dot(co, co) - k2 * ca * ca, D = B * B - A * C, t0 = 0., t1 = 0.;
  if (D > 0.) {
    float s = sqrt(D), r0 = (-B - s) / A, r1 = (-B + s) / A;
    if (A > 0.) { t0 = r0; t1 = r1; if (ca + da * .5 * (r0 + r1) < 0.) t1 = t0; }
    else if (da > 0.) { t0 = max(r0, r1); t1 = 6.; }
    else { t0 = 0.; t1 = min(r0, r1); }
  }
  t0 = max(t0, .004); t1 = min(t1, 6.);
  vec3 gas = vec3(0);
  float thick = 0.;
  if (t1 > t0) {
    const int M = 28;
    float dt = (t1 - t0) / float(M);
    for (int i = 0; i < M; i++) {
      vec3 v = co + rd * (t0 + (float(i) + .5) * dt);
      float x = dot(v, ax), R = OPEN * x + .004;
      vec2 q = vec2(dot(v, ex), dot(v, ey)) / R;
      float k = length(q);
      if (k > 1. || x < 0.) continue;
      // faint streaks drawn out along the tail, streaming slowly away from the head
      vec3 g = vec3(q * 2.2, x * .7 - u_progress * .6);
      float n = fbm(g, 3);
      float den = mix(1., .35 + 1.45 * smoothstep(.25, .65, n), smoothstep(.05, .8, x) * .75) * smoothstep(1., .84, k) * (1. + .9 * smoothstep(.45, .85, k)) * exp(-x * .30) / (R + .03);
      vec3 tint = mix(vec3(.56, .29, .43), vec3(.12, .19, .60), smoothstep(.30, .84, k + .25 * (n - .45)));
      tint = mix(vec3(1., .70, .80), tint, smoothstep(0., .30, x));
      gas += tint * den * dt;
      thick += den * dt;
    }
  }
  return vec4(gas, thick);
}
// how far the camera is inside the tail: 0 at its skin
float inside() {
  vec3 co = -head_at(), ax = AXIS * u_view;
  float x = dot(co, ax);
  return 1. - length(co - ax * x) / (OPEN * .80 * x);
}
vec3 clouds() {
  vec2 e = .5 / vec2(textureSize(u_soft_tex, 0)), at = gl_FragCoord.xy / u_size;
  return (texture(u_soft_tex, at + e).rgb + texture(u_soft_tex, at - e).rgb + texture(u_soft_tex, at + vec2(e.x, -e.y)).rgb + texture(u_soft_tex, at + vec2(-e.x, e.y)).rgb) * .25;
}
vec3 backdrop(vec2 u, vec3 d) {
  float pr = u_progress;
  vec3 st = sparkle(d, .68 / min(u_size.y, 1080.));
  vec3 c = clouds();
  vec3 heart = heart_at(), H = head_at();
  vec2 h = u - heart.xy / heart.z * u_zoom, at = H.xy / H.z * u_zoom;
  vec2 hs = turn(.10) * h * length(heart) / 3.4;  // (it grows as the camera comes nearer; it leans as the disc does)
  // the heart's light on the dust before it, and in the haze above it
  float down = max(-hs.y, 0.), up = max(hs.y, 0.);
  c += (vec3(.52, .25, .085) * .20 + c * vec3(1.45, 1.05, .72)) * exp(-hs.x * hs.x / (.045 + .05 * down)) * exp(-down * 2.0) * smoothstep(.10, -.14, hs.y) * 1.15;
  float a1 = length(hs * vec2(1., hs.y > 0. ? .74 : 1.5));
  c += vec3(1., .47, .055) * (.40 * exp(-a1 * a1 * 19.) + .035 * exp(-a1 * a1 * 6.)) + vec3(.42, .115, .006) * .14 * exp(-dot(hs * vec2(1.25, .62), hs * vec2(1.25, .62)) * 5.5) * smoothstep(-.1, .2, hs.y);
  // the comet's tail lies over the disc, and the disc shows through it
  vec4 tail = wide_layer();
  c = c * (1. - min(.30, tail.w * .10)) + tail.rgb * .108;
  // the heart: a flat bright lens with a dome on it
  float lens = length(hs * vec2(1., hs.y > 0. ? 3.0 : 2.7) / .315), dome = length((hs - vec2(-.005, .045)) / vec2(.170, .118));
  float core = exp(-pow(lens, 4.5)) + exp(-pow(dome, 4.)), skirt = exp(-lens * lens * 1.15) + .8 * exp(-dome * dome * 1.0);
  c += vec3(1., .93, .20) * 1.7 * core + vec3(1., .74, .10) * .62 * skirt;
  // the comet's head: white hot, a little drawn out along the tail, in a rosy glow; it shrinks as it flies off
  float in_ = inside(), burst = smoothstep(-.32, .42, in_);
  vec2 v = (u - at) * length(H) / 1.72, along = normalize((H + AXIS * u_view * .05).xy / (H + AXIS * u_view * .05).z * u_zoom - at);
  v = vec2(dot(v, along), dot(v, vec2(-along.y, along.x)));
  v.x *= v.x > 0. ? .80 : 1.;
  float l = dot(v, v);
  c += vec3(1., .88, .93) * 2.4 * exp(-pow(l / .0040, 1.3)) + vec3(1., .42, .45) * .42 * exp(-l * 62.) + vec3(.8, .20, .18) * .07 * exp(-l * 13.);
  // among its gas everything is lit lavender, and the head and the heart burn as one
  float haze = smoothstep(.0, .42, in_);
  c = mix(c, c * .95 + vec3(.128, .105, .215), haze);
  vec2 b = h - vec2(-.01, -.10);
  c += burst * (vec3(1., .92, .98) * 3. * exp(-pow(dot(b, b) / mix(.006, .044, burst), 1.6)) + vec3(.8, .9, 1.) * 1.6 * core + vec3(.95, .40, .80) * .60 * exp(-dot(h, h) * 6.) + vec3(.28, .20, .80) * .30 * exp(-dot(b + vec2(0, .35), b + vec2(0, .35)) * 5.)) * burst;
  c += st * .62 * (1. - smoothstep(.25, 1.2, c.r)) * (1. - .5 * haze);
  // the flash the shot ends in
  float hit = smoothstep(.985, 1., pr);
  c = mix(c, vec3(.44, .28, .90) + vec3(1., .80, 1.) * 2.6 * exp(-dot(b, b) * 9.) + vec3(.95, .35, .85) * .4 * exp(-length(b) * 2.5), hit * .9);
  return c;
}
