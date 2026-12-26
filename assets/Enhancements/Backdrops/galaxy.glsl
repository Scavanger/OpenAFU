// SPDX-License-Identifier: GPL-3.0-or-later
// A galaxy seen low over its disc: fine strands of dust wound round a blazing heart (the origin, disc in the xz plane),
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
// strands: noise whose finer octaves fade out before they get finer than the picture (fw: noise cells to a pixel)
float strands(vec3 p, float fw, int o, float sharp) {
  float a = .5, s = 0.;
  for (int i = 0; i < o; i++) {
    float k = smoothstep(.62, .22, fw), n = k > 0. ? n3(p) : .5, m = 1. - abs(2. * n - 1.);
    s += a * mix(mix(.5, n, k), mix(.42, m * m, k), sharp);
    p = Q * p * 2.05; fw *= 2.05; a *= .5;
  }
  return s;
}
// the disc
const int NS = 4;
const vec4 SW[NS] = vec4[](vec4(.76, -1.20, .20, 1.5), vec4(-.93, -2.02, .20, 1.45), vec4(-1.15, -1.25, .17, 1.2), vec4(1.95, -.9, .24, 1.2));  // small whirls: place, size, strength
vec4 soft(vec2 u, vec3 d) {
  float t = -u_eye.y / d.y;
  if (t <= 0.) return vec4(0, 0, 0, 1);
  vec2 p = (u_eye + d * t).xz, p0 = p;
  float whirl = 0., eyes = 0.;   // (each whirl is a hump in the measure the strands follow: they close round it)
  for (int i = 0; i < NS; i++) {
    vec2 v = p - SW[i].xy;
    float g = exp(-dot(v, v) / (SW[i].z * SW[i].z));
    whirl += SW[i].w * SW[i].z * g; eyes += exp(-dot(v, v) / (SW[i].z * SW[i].z) * 9.);
  }
  float r = length(p), a = atan(p.y, p.x) + u_progress * .05 + .55 * log(r + .1);
  vec3 w = vec3(fbm(vec3(p0 * 1.3, 1.), 3), fbm(vec3(p0 * 1.3, 7.), 3), fbm(vec3(p0 * 4.6, 4.), 4)) - .45;
  float rr = r + .10 * w.x + .020 * w.z + whirl;
  vec3 q = vec3(cos(a), sin(a), 0.) * (.6 + .7 * min(r, 2.4));
  float g1 = 1.15 / (1. + .30 * r);  // (the strands are wider farther out)
  float z = rr * g1 * 1.6, fw = min(fwidth(z), .2);
  float f1 = strands(vec3(q.xy * 1.5, z * 8.5), fw * 8.5, 5, 0.);
  float f2 = strands(vec3(q.xy * 3.0 + 3., z * 24.), fw * 24., 4, 0.);
  float f3 = strands(vec3(q.xy * 5.0 + 9., z * 46. + .8 * w.z), fw * 46., 4, 1.);
  float f4 = mix(.5, n3(vec3(q.xy * 15. + 5., z * 110.)), smoothstep(.62, .22, fw * 110.));
  float body = smoothstep(.30, .66, f1), strand = smoothstep(.30, .70, f2);
  float den = (.36 + .66 * body) * (.34 + .76 * strand) * (.52 + .80 * smoothstep(.25, .80, f3)) * (.80 + .40 * f4);
  den += .20 * pow(smoothstep(.45, .85, f3), 2.) * (.3 + strand);   // bright threads
  den += .45 * eyes * (.5 + .8 * f2);
  // inside the rust the strands are finer and the ground between them glows
  float edge = smoothstep(3.5, 1.7, length(p0 * vec2(1., .92) + vec2(-.05, .1)) + .55 * w.x + .2 * w.z);
  vec3 blue = mix(vec3(.064, .078, .104), vec3(.066, .080, .138), smoothstep(.35, .62, fbm(vec3(p0 * 1.7, 11.), 4)));
  vec3 mauve = vec3(.112, .084, .098), rust = vec3(.165, .054, .046), amber = vec3(.36, .125, .055);
  float R = length(p0) + .16 * w.y;
  vec3 dust = mix(mauve, blue, smoothstep(1.35, 1.95, R + .25 * w.x));
  dust = mix(rust, dust, smoothstep(.92, 1.45, R));
  dust = mix(amber, dust, smoothstep(.30, .72, R));
  vec3 c = dust * den * edge * 1.10;
  c += dust * edge * .10 + vec3(.20, .045, .012) * smoothstep(1.4, .4, R) * .20;
  return vec4(c, 1.);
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
vec3 backdrop(vec2 u, vec3 d) {
  float pr = u_progress;
  vec3 st = sparkle(d, .68 / min(u_size.y, 1080.));
  vec3 c = soft_layer().rgb;
  vec3 heart = heart_at(), H = head_at();
  vec2 h = u - heart.xy / heart.z * u_zoom, at = H.xy / H.z * u_zoom;
  vec2 hs = turn(.10) * h * length(heart) / 3.4;  // (it grows as the camera comes nearer; it leans as the disc does)
  // the heart's light on the dust before it, and in the haze above it
  float down = max(-hs.y, 0.), up = max(hs.y, 0.);
  c += (vec3(.55, .22, .045) * .20 + c * vec3(1.7, 1.0, .5)) * exp(-hs.x * hs.x / (.045 + .05 * down)) * exp(-down * 2.6) * smoothstep(.10, -.14, hs.y);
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
